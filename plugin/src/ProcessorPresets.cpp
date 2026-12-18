#include "Processor.h"
#include "ChainSnapshotMigration.h"

#include "LegacyParamIds.h"

#include <set>

#if JUCE_LINUX
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace {

// The stage thread yields to the audio threads. presetStagePool asks JUCE for
// a low-priority thread, which covers macOS and Windows; JUCE's priorities
// don't reach non-realtime threads on Linux, where the thread's own nice
// value does it (nice is per-thread there).
void lowerStageThreadPriority() {
#if JUCE_LINUX
  static thread_local bool done = false;
  if (!done) {
    done = true;
    setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 15);
  }
#endif
}

}  // namespace

// #############################
// INTERNAL PRESETS
// #############################
//
// A preset is a self-contained tone: the full chain snapshot (same tree the
// undo system uses, plus embedded model bytes so it loads offline) and the
// faceplate parameter values. Loading goes through the same reconciling
// restore as undo/redo (engines are reused where possible, everything else
// loads in the background seeded from the embedded bytes) and records one
// undo step, so a preset load is itself undoable.

void TONE3000Processor::queuePresetTransfer(std::function<void()> job) {
  if (!presetTransfers)
    presetTransfers = std::make_unique<juce::ThreadPool>(juce::ThreadPoolOptions{}
        .withThreadName("Preset Transfer")
        .withNumberOfThreads(1)
        .withDesiredThreadPriority(juce::Thread::Priority::low));
  presetTransfers->addJob(std::move(job));
}

const std::vector<juce::String>& TONE3000Processor::presetParameterIds() {
  // chainSolo* stays out on purpose: solo is monitoring state, not tone,
  // and a preset saved mid-audition must not load with a chain muted.
  static const std::vector<juce::String> ids = {
      "inputLevel",     "outputLevel",      "outputBalance",
      "toneBass",       "toneMid",          "toneTreble",
      "gateThreshold",  "gateEnabled",      "gateRelease",
      "gateHold",       "gateRange",        "toneEqEnabled",
      "pitchEnabled",   "pitchSemitones",   "pitchStep",
      "pitchTonality",  "pitchWindow",      "pitchMix",
      "spreadEnabled",  "spreadOffset",     "spreadWobble",
      "spreadWobbleEnabled", "spreadCrossover", "spreadCrossoverEnabled",
      "spreadDiffuseEnabled",
      "alignEnabled",   "alignOffset",      "alignWobble",
      "alignWobbleEnabled", "alignCrossover", "alignCrossoverEnabled",
      "alignDiffuseEnabled",
      "chainPanLeft",   "chainPanRight",    "chainPanLinked",
      "chainInvertLeft", "chainInvertRight",
      "splitFrequency", "splitSlope",
      // The loudness match trim is the tone's own level, so matched presets
      // come up level with each other. The reference they were matched to
      // is the player's, and stays out (see setMatchReference).
      "matchEnabled",   "matchTrim",
  };
  return ids;
}

void TONE3000Processor::setActivePreset(const juce::String& id, const juce::String& name) {
  juce::ScopedLock lock(chainMutex);
  activePresetId = id;
  activePresetName = name;
  bumpChainRevision();
}

juce::var TONE3000Processor::getPresetList() const {
  juce::Array<juce::var> presetArray;
  for (const auto& info : presetManager.list()) {
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("id", info.id);
    obj->setProperty("name", info.name);
    obj->setProperty("factory", info.factory);
    presetArray.add(juce::var(obj.get()));
  }
  juce::DynamicObject::Ptr root = new juce::DynamicObject();
  root->setProperty("presets", presetArray);
  return root.get();
}

std::vector<float> TONE3000Processor::presetParameterValues() const {
  std::vector<float> values;
  values.reserve(presetParameterIds().size());
  for (const auto& paramId : presetParameterIds())
    if (auto* p = parameters.getParameter(paramId))
      values.push_back(p->getValue());
  return values;
}

juce::ValueTree TONE3000Processor::capturePresetTree() const {
  juce::ValueTree preset(PresetManager::kPresetTag);
  preset.setProperty("schemaVersion", 1, nullptr);

  PendingArtwork artwork;
  {
    juce::ScopedLock lock(chainMutex);
    preset.appendChild(captureChainSnapshot(&artwork), nullptr);
  }

  preset.appendChild(capturePresetParameters(), nullptr);
  embedArtwork(artwork);
  return preset;
}


std::unique_ptr<t3k::RetrospectiveRecorder::Take> TONE3000Processor::freezeRecording() {
  // Release the callback boundary before taking chainMutex for the
  // ordinary portable preset snapshot. No library entry or program change.
  auto take = recorder.stop();
  if (take) {
    take->latencySamplesAtSave = getLatencySamples();
    // Keep the audio even if a vendor refuses to serialize. Tell the
    // player that this companion preset may use older plug-in settings.
    const bool captured = capturePluginStates();
    take->preset = capturePresetTree();
    if (!captured) take->preset.setProperty("pluginStateIncomplete", true, nullptr);
    take->preset.setProperty("id", juce::Uuid().toString(), nullptr);
    take->preset.setProperty("name", "Take " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H-%M-%S"), nullptr);
  }
  return take;
}

juce::var TONE3000Processor::savePreset(const juce::String& rawName) {
  if (!capturePluginStates()) return {};
  const juce::String name = rawName.trim();
  if (name.isEmpty())
    return {};

  const auto preset = capturePresetTree();
  const PresetManager::Info info = presetManager.save(name, preset);
  if (info.id.isEmpty())
    return {};

  setActivePreset(info.id, info.name);
  // The list gained/renamed an entry and the active program index may have
  // moved with it: refresh host program names and displays.
  hostProgramInfoCache.clear();
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
  juce::Logger::writeToLog("[Presets] Saved preset: " + info.name);

  juce::DynamicObject::Ptr obj = new juce::DynamicObject();
  obj->setProperty("id", info.id);
  obj->setProperty("name", info.name);
  return obj.get();
}

bool TONE3000Processor::loadPresetAtIndex(int index) {
  const auto presets = presetManager.list();
  if (index < 0 || index >= static_cast<int>(presets.size()))
    return false;  // controller sent a program beyond the list: ignore
  return loadPreset(presets[static_cast<size_t>(index)].id);
}

bool TONE3000Processor::stepPreset(int delta) {
  const auto presets = presetManager.list();
  const int count = static_cast<int>(presets.size());
  if (count == 0 || delta == 0)
    return false;

  // Steps count from the preset being switched to, so two quick presses
  // land two presets on.
  juce::String currentId;
  {
    juce::ScopedLock lock(chainMutex);
    currentId = targetPresetId();
  }
  int index = -1;
  for (int i = 0; i < count; ++i) {
    if (presets[static_cast<size_t>(i)].id == currentId) {
      index = i;
      break;
    }
  }

  // Mirrors the preset bar's ‹ › buttons: wrap at the ends; with nothing
  // active (or a deleted preset), next starts at the first and previous at
  // the last.
  const int next = index < 0 ? (delta > 0 ? 0 : count - 1)
                             : ((index + delta) % count + count) % count;
  return loadPreset(presets[static_cast<size_t>(next)].id);
}

// #############################
// GAPLESS PRESET SWITCHING
// #############################
//
// A preset switch never waits on a model under the mute:
//
//   1. loadPreset plans the engines the new chain needs (planStagedEngines).
//   2. The stage thread builds them while the current rig keeps playing
//      (buildStagedPreset).
//   3. The message thread splices: mute over the switch ramp, restore the
//      chain with the ready engines installed under the lock, set the
//      faceplate parameters, release (applyPreset).
//
// The audible gap is the two switch ramps plus the splice, whatever the
// models cost to build; a slower machine switches later, not longer. Peak
// load during a switch is the playing rig plus one low-priority core.
//
// The restore loads whatever was not staged in the background and holds the
// mute until it lands: bytes that need a network fetch, and engines the
// restore itself outdates (it changes the voice count or oversampling they
// were built for). With no audio running, and in offline renders, the switch
// has nothing to keep playing and applies at once.

bool TONE3000Processor::loadPreset(const juce::String& presetId) {
  return switchToPreset(presetId, presetManager.load(presetId));
}

bool TONE3000Processor::switchToPreset(const juce::String& presetId, const juce::ValueTree& preset,
                                       int compareSlot) {
  const juce::ValueTree snapshot = preset.getChildWithName("ChainSnapshot");
  if (!snapshot.isValid())
    return false;

  auto staged = std::make_shared<StagedPreset>();
  staged->generation = supersedeStagedPreset();
  staged->presetId = presetId;
  staged->preset = preset;
  staged->compareSlot = compareSlot;
  staged->requestedAtMs = juce::Time::getMillisecondCounter();

  const bool rigIsPlaying = isAudioActive() && !isNonRealtime() &&
                            juce::MessageManager::getInstanceWithoutCreating() != nullptr;
  if (rigIsPlaying) {
    // Validate the destination once, before taking the render lock. A
    // preset may open in Post even though a footswitch needs Pre next.
    staged->scenes = readScenes(snapshot);
    juce::ScopedLock lock(chainMutex);
    staged->engines = planStagedEngines(snapshot, staged->scenes.hasMonoPre());
    if (!staged->engines.empty()) {
      pendingPresetId = presetId;
      comparePending = compareSlot;
      // The slot the rig is heading for is state the UI shows (and its way
      // to call the switch off again): a poll by revision has to see it.
      if (compareSlot >= 0)
        bumpChainRevision();
    }
  }

  if (staged->engines.empty())
    applyPreset(presetId, preset, nullptr, compareSlot);  // nothing to build: splice now
  else
    presetStagePool.addJob([this, staged] { buildStagedPreset(staged); });
  return true;
}

std::map<std::string, TONE3000Processor::StagedEngine> TONE3000Processor::planStagedEngines(
    const juce::ValueTree& stored, bool reserveSceneVoice, juce::Result* offlineCheck) const {
  std::map<std::string, StagedEngine> engines;
  std::set<std::string> seen;
  const juce::ValueTree snapshot = chain_snapshot::migrated(stored);

  // The live block the restore keeps for an id, from whichever lane holds
  // it (restoreChainSnapshot pools them the same way).
  const auto liveBlock = [this](const std::string& blockId) -> const ChainBlock* {
    for (const auto& l : lanes)
      for (const auto& b : l)
        if (b && b->id == blockId)
          return b.get();
    return nullptr;
  };

  for (const ChainSide side : kChainSides) {
    for (const auto& blockState : snapshot.getChildWithName(chainSideTreeName(side))) {
      if (!blockState.hasType("ChainBlock"))
        continue;
      StagedEngine engine;
      engine.type = chainBlockTypeFromString(chain_snapshot::blockType(blockState));
      const std::string blockId = blockState.getProperty("id").toString().toStdString();
      if (offlineCheck != nullptr &&
          (blockId.empty() || !seen.insert(blockId).second ||
           chain_snapshot::blockType(blockState) != chainBlockTypeToString(engine.type) ||
           (isModel(engine.type) && !blockState.hasProperty("activeModelId")))) {
        *offlineCheck = juce::Result::fail("Invalid block. Re-save this preset.");
        return {};
      }
      if (engine.type == ChainBlockType::INSERT) {
        // Preset loading allows future effects to degrade to an empty
        // slot. The offline check must never promise the same sound.
        if (offlineCheck && blockState.hasProperty("effectType")) {
          *offlineCheck = juce::Result::fail("Unsupported effect. Update before using this preset live.");
          return {};
        }
        continue;
      }
      const ChainBlock* kept = offlineCheck == nullptr ? liveBlock(blockId) : nullptr;
      if (engine.type == ChainBlockType::VST3) {
        // Live promises that a ready cue needs no further disk access.
        // Loading third-party code here would also bypass local approval.
        if (offlineCheck != nullptr) {
          *offlineCheck = juce::Result::fail(blockState.getProperty("pluginFormat", "VST3").toString() +
                                              " insert. Open this preset outside Live.");
          return {};
        }
        continue;
      }
      if (isEffect(engine.type)) {
        // Allocate large delay lines on the stage thread. Effects never
        // consume embedded model bytes, even if a preset includes them.
        if (kept == nullptr || kept->type != engine.type)
          engines[blockId] = std::move(engine);
        continue;
      }
      engine.toneId = blockState.getProperty("toneId", 0);
      engine.modelId = blockState.getProperty("activeModelId", 0);
      engine.slimSize =
          juce::jlimit(0.0, 1.0, static_cast<double>(blockState.getProperty("slimSize", 0.0)));

      // The live block the restore will keep for this entry, if any. Its
      // engine carries over when it already runs the right model.
      if (kept != nullptr && !kept->holdsTone(engine.type, engine.toneId))
        kept = nullptr;
      if (kept != nullptr && kept->loaded && kept->activeModelId == engine.modelId &&
          !(reserveSceneVoice && kept->namEngine && kept->namEngine->getVoiceCapacity() < 2))
        continue;

      // Bytes in hand: embedded in the preset, else cached on the kept block.
      for (const auto& cached : blockState.getChildWithName("ModelCache"))
        if (static_cast<int>(cached.getProperty("modelId")) == engine.modelId)
          if (const auto* raw = cached.getProperty("data").getBinaryData()) {
            if (raw->getSize() == 0) continue;
            const auto* data = static_cast<const uint8_t*>(raw->getData());
            engine.bytes.assign(data, data + raw->getSize());
          }
      if (engine.bytes.empty() && kept != nullptr)
        if (auto it = kept->modelCache.find(engine.modelId); it != kept->modelCache.end())
          engine.bytes = it->second;

      if (!engine.bytes.empty())
        engines[blockId] = std::move(engine);
      else if (offlineCheck != nullptr) {
        *offlineCheck = juce::Result::fail("Model missing. Load online and re-save this preset.");
        return {};
      }
    }
  }

  return engines;
}

bool TONE3000Processor::prepareStagedEngines(StagedPreset& staged, const std::atomic<int>& generation) {
  for (auto& [blockId, engine] : staged.engines) {
    if (generation.load() != staged.generation)
      return false;
    // Let a program change take the staging worker at the next engine.
    // Deliver the rejection even when the new program has the same id.
    if (staged.liveOwner && *staged.liveOwner != presetStageGeneration.load()) break;
    if (isEffect(engine.type)) {
      engine.effect = std::make_unique<TimeEffects>();
      engine.effect->prepare(chainEffect(engine.type), chainSampleRate());
      continue;
    }
    const juce::String filename = "model " + juce::String(engine.modelId) +
                                  (engine.type == ChainBlockType::NAM ? ".nam" : ".wav");
    engine.prepared = prepareBlockModelOffThread(engine.type, engine.bytes, filename, engine.slimSize,
                                                 staged.scenes.hasMonoPre() ? 2 : 0);
    std::vector<uint8_t>().swap(engine.bytes);
  }
  staged.buildMs = static_cast<int>(juce::Time::getMillisecondCounter() - staged.requestedAtMs);
  return generation.load() == staged.generation;
}

void TONE3000Processor::buildStagedPreset(const std::shared_ptr<StagedPreset>& staged) {
  lowerStageThreadPriority();
  if (!prepareStagedEngines(*staged, presetStageGeneration)) return;

  {
    juce::ScopedLock lock(stagedPresetLock);
    readyStagedPreset = staged;
  }
  triggerAsyncUpdate();
}

void TONE3000Processor::prepareLivePreset(const juce::String& id, std::function<void(juce::Result)> done) {
  const int generation = ++liveGeneration;
  liveDone = std::move(done);
  preparedLive.reset();
  std::shared_ptr<StagedPreset> retired;
  bool schedule = false;
  {
    juce::ScopedLock lock(stagedPresetLock);
    retired = std::move(readyLive);
    if (id.isEmpty()) return;
    schedule = queuedLive == nullptr;
    queuedLive = std::make_shared<StagedPreset>();
    queuedLive->generation = generation;
    queuedLive->liveOwner = presetStageGeneration.load();
    queuedLive->presetId = id;
    queuedLive->requestedAtMs = juce::Time::getMillisecondCounter();
  }
  if (schedule) presetStagePool.addJob([this] { buildLivePreset(); });
}

void TONE3000Processor::buildLivePreset() {
  lowerStageThreadPriority();
  std::shared_ptr<StagedPreset> staged;
  {
    juce::ScopedLock lock(stagedPresetLock);
    staged = std::move(queuedLive);
  }
  if (staged->generation != liveGeneration.load()) return;

  // A ready entry is an in-memory snapshot: neither the playing chain nor
  // the network can mask a missing or undecodable model during preflight.
  staged->preset = presetManager.load(staged->presetId);
  const auto snapshot = staged->preset.getChildWithName("ChainSnapshot");
  auto result = juce::Result::ok();
  if (!snapshot.getChildWithName("ChainBlocks").isValid()) {
    result = juce::Result::fail("Preset unavailable. Check your presets folder.");
  } else {
    staged->scenes = readScenes(snapshot);
    staged->engines = planStagedEngines(snapshot, staged->scenes.hasMonoPre(), &result);
    if (!prepareStagedEngines(*staged, liveGeneration)) return;
    for (const auto& entry : staged->engines)
      if (!entry.second.effect && !entry.second.prepared.success) {
        result = juce::Result::fail("Model failed to load. Re-save this preset.");
        break;
      }
  }
  {
    juce::ScopedLock lock(stagedPresetLock);
    if (staged->generation != liveGeneration.load()) return;
    readyLive = std::move(staged);
    liveResult = result;
  }
  triggerAsyncUpdate();
}

void TONE3000Processor::deliverLivePreset() {
  std::shared_ptr<StagedPreset> staged;
  auto result = juce::Result::ok();
  {
    juce::ScopedLock lock(stagedPresetLock);
    if (!readyLive) return;
    staged = std::move(readyLive);
    result = liveResult;
  }
  if (staged->generation != liveGeneration.load()) return;
  if (staged->liveOwner != presetStageGeneration.load())
    result = juce::Result::fail("Rig changed. Select the preset again.");
  if (result.wasOk()) preparedLive = std::move(staged);
  // Completion can start the next job immediately.
  if (auto done = std::move(liveDone)) done(result);
}

bool TONE3000Processor::playLivePreset(const juce::String& id, int scene) {
  if (!preparedLive || preparedLive->presetId != id || preparedLive->liveOwner != presetStageGeneration.load())
    return false;
  auto staged = std::move(preparedLive);
  supersedeStagedPreset();
  applyPreset(id, staged->preset, staged.get());
  if (scene >= 0) requestMidiScene(scene);
  return true;
}

bool TONE3000Processor::installStagedEngine(ChainBlock& block) {
  if (stagedEngines == nullptr)
    return false;
  const auto it = stagedEngines->find(block.id);
  if (it == stagedEngines->end())
    return false;
  StagedEngine& engine = it->second;
  if (isEffect(block.type)) {
    if (engine.type != block.type || !engine.effect)
      return false;
    block.effect.swap(engine.effect);
    return true;
  }
  if (!engine.prepared.success || !block.holdsTone(engine.type, engine.toneId) ||
      block.activeModelId != engine.modelId)
    return false;

  // A fresh block's IR mix defaults by length on its first apply, exactly
  // as loadTone arms it (see applyPreparedModelToChainBlock).
  if (engine.defaultMix)
    block.applyDefaultMixOnLoad = true;

  // The block's outgoing engines land in `engine.prepared`, and die with the
  // staged preset once chainMutex is released. An engine the restore has
  // outdated is re-queued by the apply itself.
  applyPreparedModelToChainBlock(block, engine.type, engine.prepared);

  // The apply arms the block's own entry fade from dry, the right entry for
  // a block loading into a sounding chain. This chain is muted and comes
  // back up on the finished rig, so the block enters fully wet.
  if (block.loaded)
    block.wetFadeGain.setCurrentAndTargetValue(block.enabled ? 1.0f : 0.0f);
  return true;
}

int TONE3000Processor::supersedeStagedPreset() {
  juce::ScopedLock lock(chainMutex);
  pendingPresetId.clear();
  deferredMidiScene = -1;
  // A compare switch still staging stands down with it: the live rig stays
  // the slot it was.
  if (comparePending >= 0) {
    comparePending = -1;
    bumpChainRevision();
  }
  // A search rig still loading stands down too: the chain has a new owner.
  cancelSearchRigLocked("The rig changed before the search rig was ready.");
  return presetStageGeneration.fetch_add(1) + 1;
}

void TONE3000Processor::applyPreset(const juce::String& presetId, const juce::ValueTree& preset,
                                    StagedPreset* staged, int compareSlot) {
  const bool captured = capturePluginStates();
  if (!captured && (staged ? staged->compareSlot : compareSlot) >= 0) {
    // Keep the current rig if it cannot be saved as the outgoing A/B slot.
    supersedeStagedPreset();
    return;
  }
  // The whole chain is replaced and the faceplate parameters jump with it,
  // so the output is muted across the splice.
  ChainEditFade editFade(*this, kSwitchFadeSeconds);

  // The compare slot this rig is, when it is one (see toggleCompareSlot).
  const int slot = staged != nullptr ? staged->compareSlot : compareSlot;

  // Leaving a compare slot: the rig playing goes back into it first. Here,
  // under the mute, because the capture copies the rig's model bytes under
  // chainMutex and this is the one place the audio thread steps round that
  // lock instead of waiting on it (see processBlock). And only when the rig
  // was touched since its slot last held it, so flipping back and forth
  // between two rigs captures nothing.
  CompareSlot outgoing;
  bool storeOutgoing = false;
  if (slot >= 0) {
    CompareSlot held;
    {
      juce::ScopedLock lock(chainMutex);
      held = compareSlots[static_cast<size_t>(compareLive)];
    }
    if (!compareSlotIsCurrent(held)) {
      outgoing = captureCompareSlot();
      storeOutgoing = true;
    }
  }

  Lane retired;  // destroyed after the lock; see restoreChainSnapshot
  {
    juce::ScopedLock lock(chainMutex);
    // The slot's previous rig ends up in `outgoing` and dies with it, after
    // the lock: megabytes of model bytes are not freed under it.
    if (storeOutgoing)
      std::swap(compareSlots[static_cast<size_t>(compareLive)], outgoing);
    pushChainHistory();
    stagedEngines = staged != nullptr ? &staged->engines : nullptr;
    retired = restoreChainSnapshot(preset.getChildWithName("ChainSnapshot"),
                                   staged ? &staged->scenes : nullptr);
    stagedEngines = nullptr;
    activePresetId = presetId;
    activePresetName = preset.getProperty("name").toString();
    pendingPresetId.clear();
    // A slot's rig is live now. A preset lands in whichever slot is.
    if (slot >= 0)
      compareLive = slot;
    comparePending = -1;
  }
  retired.clear();

  // Under the mute, after the splice: the outgoing rig never plays with the
  // incoming rig's settings.
  applyPresetParameters(preset.getChildWithName("Params"));

  juce::Logger::writeToLog(
      (slot >= 0 ? "[Compare] Switched to rig " + juce::String(slot == 0 ? "A" : "B")
                 : "[Presets] Loaded preset: " + activePresetName) +
      (staged != nullptr ? " (" + juce::String(static_cast<int>(staged->engines.size())) +
                               " engines built ahead in " + juce::String(staged->buildMs) + " ms)"
                         : juce::String()));

  // Tell hosts the current program moved so their program parameter/menus
  // follow (the VST3 wrapper syncs its program parameter off this; its echo
  // is suppressed by applyHostProgram's target guard).
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));

  // Immediate when every engine was staged. Blocks the restore had to queue
  // hold the mute until they land (bounded), so the chain never comes back
  // up on unloaded pass-through blocks.
  editFade.releaseWhenChainLoadsSettle();
}

// #############################
// SEARCH RIG
// #############################
//
// Advanced Search by Audio hands over up to three resolved catalog tones to
// play in series. The switch is all or nothing and reuses the gapless preset
// machinery:
//
//   1. loadSearchRig (message thread) validates the tones, checks the
//      approved revision and writes the new rig as a chain snapshot.
//   2. The processor's loading pool downloads every model. Cancellation
//      stops further reads and teardown waits for the worker to return.
//   3. presetStagePool builds every engine and checks it (engine type, NAM
//      sample rate) while the current rig keeps playing.
//   4. The message thread splices: one undo step, the snapshot restored with
//      the built engines installed (applyPreset's path, minus parameters).
//
// The live rig is not touched before step 4, and step 4 runs only when the
// rig is still the one the user approved. Any failure, cancel or newer owner
// before then leaves it exactly as it was.

namespace {

// Larger than any catalog model or IR; the cap the local-file import uses.
constexpr size_t kMaxSearchRigModelBytes = 50u * 1024u * 1024u;

void deliverSearchRigResult(std::function<void(juce::String)> done, const juce::String& error) {
  if (!done)
    return;
  // Always later, never inside the caller's stack: the UI may be mid-call.
  juce::MessageManager::callAsync([done = std::move(done), error] { done(error); });
}

}  // namespace

bool TONE3000Processor::isSearchRigPending() const {
  juce::ScopedLock lock(chainMutex);
  return pendingSearchRig != nullptr;
}

void TONE3000Processor::cancelSearchRig() {
  juce::ScopedLock lock(chainMutex);
  cancelSearchRigLocked("Cancelled.");
}

void TONE3000Processor::cancelSearchRigLocked(const juce::String& reason) {
  // A host reset or a new chain owner also invalidates an approval still
  // waiting on the catalog, before there is a pending download to cancel.
  searchRigGeneration.fetch_add(1);
  if (pendingSearchRig == nullptr)
    return;
  pendingSearchRig->cancelled.store(true);
  pendingSearchRig.reset();
  juce::Logger::writeToLog("[SearchRig] Dropped: " + reason);
  deliverSearchRigResult(std::move(pendingSearchRigDone), reason);
  pendingSearchRigDone = nullptr;
}

void TONE3000Processor::finishSearchRig(int generation, const juce::String& error) {
  std::function<void(juce::String)> done;
  {
    juce::ScopedLock lock(chainMutex);
    if (pendingSearchRig == nullptr || pendingSearchRig->generation != generation)
      return;  // already answered (cancelled or superseded)
    pendingSearchRig.reset();
    done = std::move(pendingSearchRigDone);
    pendingSearchRigDone = nullptr;
  }
  juce::Logger::writeToLog("[SearchRig] " + (error.isEmpty() ? juce::String("Applied") : error));
  deliverSearchRigResult(std::move(done), error);
}

bool TONE3000Processor::searchRigBaselineHolds(const SearchRigTask& task) const {
  // A knob or EQ gesture updates the block immediately and its revision
  // later. Faceplate edits can conversely move the revision alone.
  // Scenes are immutable and shared separately from the settings snapshot.
  if (scenes.active != task.originalScenes.active || scenes.slots != task.originalScenes.slots ||
      !captureChainSnapshot().isEquivalentTo(task.baseline))
    return false;

  // A staged NAM with stale requirements would be discarded and requeued
  // during install, leaving a partially loaded rig after a reported success.
  const int voices = wantedNamVoices(false);
  const int factor = chainOversampleFactor.load();
  for (const auto& entry : task.engines) {
    const auto& nam = entry.second.prepared.namEngine;
    if (nam && (nam->getVoiceCount() != voices || nam->getOversampleFactor() != factor))
      return false;
  }
  return true;
}

TONE3000Processor::SearchRigApproval TONE3000Processor::approveSearchRig(int expectedRevision) const {
  JUCE_ASSERT_MESSAGE_THREAD
  juce::ScopedLock lock(chainMutex);
  SearchRigApproval approval;
  approval.revision = expectedRevision;
  approval.generation = searchRigGeneration.load();
  if (static_cast<int>(getCurrentChainRevision()) == expectedRevision)
    approval.baseline = captureChainSnapshot();
  return approval;
}

void TONE3000Processor::loadSearchRig(const juce::StringArray& toneJsons, int expectedRevision,
                                      std::function<void(juce::String)> done) {
  loadSearchRig(toneJsons, approveSearchRig(expectedRevision), std::move(done));
}

void TONE3000Processor::loadSearchRig(const juce::StringArray& toneJsons,
                                      const SearchRigApproval& approval,
                                      std::function<void(juce::String)> done) {
  JUCE_ASSERT_MESSAGE_THREAD
  const auto reject = [&done](const juce::String& error) {
    juce::Logger::writeToLog("[SearchRig] Rejected: " + error);
    deliverSearchRigResult(std::move(done), error);
  };

  if (toneJsons.isEmpty() || toneJsons.size() > kMaxSearchRigTones) {
    reject("Choose 1 to " + juce::String(kMaxSearchRigTones) + " tones.");
    return;
  }

  auto task = std::make_shared<SearchRigTask>();
  task->fetcher = searchRigFetcherForTesting;

  juce::String token, apiOrigin;
  {
    juce::ScopedLock lock(accessTokenMutex);
    token = accessToken;
    apiOrigin = accessTokenOrigin;
  }

  // The new rig, as the restore will read it: one mono lane in signal order.
  // Spread's placement is a global control and carries over; stereo mode and
  // routing do not (the restore turns them off).
  juce::ValueTree lane(chainSideTreeName(ChainSide::Left));
  const double slimSize = namSlimSizeDefault.load();
  for (const auto& json : toneJsons) {
    const ParsedTone parsed = parseToneForLoading(json);
    const bool local = parsed.valid && static_cast<bool>(parsed.toneVar["local"]);
    if (!parsed.valid || local || parsed.toneId <= 0 || parsed.firstModelId <= 0) {
      reject(local ? "Local tones can't be part of a search rig." : "A tone in the rig is invalid.");
      return;
    }
    const juce::String title = parsed.toneVar["title"].toString();
    if (!parsed.modelUrl.startsWithIgnoreCase("https://") &&
        !parsed.modelUrl.startsWithIgnoreCase("http://")) {
      reject("\"" + title + "\" has no downloadable model.");
      return;
    }

    // A fresh block exactly as loadTone makes it (defaults, A2 size), so the
    // rig matches what picking the tones one by one would have built.
    ChainBlock block(juce::Uuid().toString().toStdString(), parsed.type);
    setToneOnBlock(block, parsed.toneId, parsed.toneJson, parsed.toneVar);
    block.activeModelId = parsed.firstModelId;
    block.namSlimSize = slimSize;
    lane.appendChild(serializeBlockSettings(block), nullptr);

    SearchRigTask::Model model;
    model.blockId = block.id;
    model.title = title;
    model.url = parsed.modelUrl;
    model.authHeader = authorizationHeaderFor(parsed.modelUrl, token, apiOrigin);
    model.type = parsed.type;
    model.modelId = parsed.firstModelId;
    task->models.push_back(model);

    StagedEngine engine;
    engine.type = parsed.type;
    engine.toneId = parsed.toneId;
    engine.modelId = parsed.firstModelId;
    engine.slimSize = slimSize;
    engine.defaultMix = true;
    task->engines[block.id] = std::move(engine);
  }

  task->snapshot = juce::ValueTree("ChainSnapshot");
  task->snapshot.setProperty("stereoEnabled", false, nullptr);
  task->snapshot.appendChild(lane, nullptr);

  {
    juce::ScopedLock lock(chainMutex);
    if (!approval.baseline.isValid() || approval.generation != searchRigGeneration.load() ||
        static_cast<int>(getCurrentChainRevision()) != approval.revision ||
        !captureChainSnapshot().isEquivalentTo(approval.baseline)) {
      reject("The rig changed. Review the search rig again.");
      return;
    }
    if (pendingPresetId.isNotEmpty()) {
      reject("A preset is still loading.");
      return;
    }
    // Last request wins, like preset switches.
    cancelSearchRigLocked("A newer search rig replaced this one.");
    task->generation = searchRigGeneration.load();
    task->baseline = approval.baseline;
    task->originalScenes = scenes;
    if (isSpreadPre())
      task->snapshot.setProperty("spreadPre", true, nullptr);
    task->namVoices = wantedNamVoices(false);
    pendingSearchRig = task;
    pendingSearchRigDone = std::move(done);
  }

  juce::Logger::writeToLog("[SearchRig] Loading " + juce::String(toneJsons.size()) + " tone(s)");
  loadingThreadPool.addJob([this, task] {
    downloadSearchRig(task);
    if (!task->cancelled.load())
      presetStagePool.addJob([this, task] { buildSearchRig(task); });
  });
}

void TONE3000Processor::downloadSearchRig(const std::shared_ptr<SearchRigTask>& task) {
  const auto aborted = [&task] { return task->cancelled.load(); };
  for (const auto& model : task->models) {
    if (aborted())
      return;
    std::vector<uint8_t> bytes =
        task->fetcher ? task->fetcher(model.url)
                      : downloadModelBytes(model.url, model.authHeader, aborted,
                                           kMaxSearchRigModelBytes);
    if (aborted())
      return;
    if (bytes.empty() || bytes.size() > kMaxSearchRigModelBytes) {
      task->error = "Couldn't download \"" + model.title + "\".";
      return;
    }
    task->engines[model.blockId].bytes = std::move(bytes);
  }

  // The bytes ride the snapshot as each block's ModelCache, so the restore
  // seeds the blocks' caches with them: duplicate, model reloads and preset
  // saves then work offline, exactly as after a loadTone.
  for (auto blockState : task->snapshot.getChildWithName(chainSideTreeName(ChainSide::Left))) {
    const auto& engine = task->engines[blockState.getProperty("id").toString().toStdString()];
    juce::ValueTree cached("CachedModel");
    cached.setProperty("modelId", engine.modelId, nullptr);
    cached.setProperty("data", juce::var(juce::MemoryBlock(engine.bytes.data(), engine.bytes.size())),
                       nullptr);
    juce::ValueTree cache("ModelCache");
    cache.appendChild(cached, nullptr);
    blockState.appendChild(cache, nullptr);
  }
}

void TONE3000Processor::buildSearchRig(const std::shared_ptr<SearchRigTask>& task) {
  lowerStageThreadPriority();

  for (const auto& model : task->models) {
    if (task->cancelled.load())
      return;
    if (task->error.isNotEmpty())
      break;  // failed download, report it through the same hand-off
    StagedEngine& engine = task->engines[model.blockId];
    const juce::String filename =
        "model " + juce::String(engine.modelId) + (engine.type == ChainBlockType::NAM ? ".nam" : ".wav");
    engine.prepared = prepareBlockModelOffThread(engine.type, engine.bytes, filename,
                                                 engine.slimSize, task->namVoices);
    std::vector<uint8_t>().swap(engine.bytes);

    const PreparedBlockModel& prepared = engine.prepared;
    const bool built = prepared.success && (engine.type == ChainBlockType::NAM
                                                ? prepared.namEngine != nullptr
                                                : prepared.convolverMono != nullptr);
    if (!built) {
      task->error = "\"" + model.title + "\" couldn't be loaded.";
      break;
    }
    // The chain runs every NAM at its base rate; a capture trained at
    // another rate would play pitched and voiced wrong. Unknown (<= 0)
    // passes, as everywhere else.
    if (prepared.namEngine != nullptr) {
      const double rate = prepared.namEngine->getModelSampleRate();
      if (rate > 0.0 && std::abs(rate - kChainBaseSampleRate) > 0.1) {
        task->error = "\"" + model.title + "\" was captured at " +
                      juce::String(rate / 1000.0, 1) + " kHz, not 48 kHz.";
        break;
      }
    }
  }

  {
    juce::ScopedLock lock(stagedPresetLock);
    if (task->cancelled.load())
      return;
    readySearchRig = task;
  }
  triggerAsyncUpdate();
}

void TONE3000Processor::applySearchRig(const std::shared_ptr<SearchRigTask>& task) {
  if (task->cancelled.load() || task->generation != searchRigGeneration.load())
    return;
  if (task->error.isNotEmpty()) {
    finishSearchRig(task->generation, task->error);
    return;
  }
  {
    juce::ScopedLock lock(chainMutex);
    if (pendingSearchRig != task)
      return;
    if (!searchRigBaselineHolds(*task)) {
      cancelSearchRigLocked("The rig changed before the search rig was ready.");
      return;
    }
  }

  // Keep the last vendor edits available to Undo before retiring the rig.
  if (!capturePluginStates()) {
    finishSearchRig(task->generation, "Could not capture the current plug-in settings.");
    return;
  }
  // The whole chain is replaced: mute-splice it like a preset switch.
  ChainEditFade editFade(*this, kSwitchFadeSeconds);

  Lane retired;  // destroyed after the lock; see restoreChainSnapshot
  std::function<void(juce::String)> done;
  {
    juce::ScopedLock lock(chainMutex);
    // The fade waited without the lock; re-check what it may have let in.
    if (pendingSearchRig != task)
      return;
    if (!searchRigBaselineHolds(*task)) {
      cancelSearchRigLocked("The rig changed before the search rig was ready.");
      return;
    }
    // One undo step back to the approved rig. Unlike other entries it embeds
    // the rig's model bytes (what a preset save embeds): every block it
    // holds is retired below, caches and all, and undo must bring the rig
    // back without a network round trip.
    chainHistory.push({captureChainSnapshot(nullptr, PluginSnapshot::withModels), scenes}, {}, nullptr, true);
    stagedEngines = &task->engines;
    retired = restoreChainSnapshot(task->snapshot);
    stagedEngines = nullptr;
    activePresetId.clear();
    activePresetName.clear();

    // Commit the answer with the splice. A host reset or a reentrant
    // display listener must never cancel an already installed rig.
    pendingSearchRig.reset();
    done = std::move(pendingSearchRigDone);
    pendingSearchRigDone = nullptr;
  }
  retired.clear();
  // The outgoing engines the install swapped out die here, off the lock.
  task->engines.clear();

  editFade.releaseWhenChainLoadsSettle();
  juce::Logger::writeToLog("[SearchRig] Applied");
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
  deliverSearchRigResult(std::move(done), {});
}

juce::ValueTree TONE3000Processor::capturePresetParameters() const {
  // Values are stored denormalized (real dB/ratio units), so preset files
  // stay meaningful if a parameter's range is ever retuned.
  juce::ValueTree params("Params");
  for (const auto& paramId : presetParameterIds()) {
    if (auto* p = parameters.getParameter(paramId)) {
      juce::ValueTree paramTree("Param");
      paramTree.setProperty("id", paramId, nullptr);
      paramTree.setProperty("value", static_cast<double>(p->convertFrom0to1(p->getValue())),
                            nullptr);
      params.appendChild(paramTree, nullptr);
    }
  }
  return params;
}

void TONE3000Processor::applyPresetParameters(juce::ValueTree params, bool changedOnly) {
  // Ids an older build wrote are renamed first (in this copy of the tree;
  // the file is rewritten with the current ids on its next save).
  // Scene snapshots are immutable and already contain only current ids.
  if (!changedOnly)
    t3k::legacy_ids::migrateParamIds(params, "id");

  // Every preset-managed id is set, so a preset always restores the same
  // rig: entries missing from the tree (saved before a parameter existed, or
  // no tree at all for a reset) land on the parameter default. Gestured so
  // hosts treat this like a user edit (automation write modes record it
  // instead of fighting it).
  for (const auto& paramId : presetParameterIds()) {
    auto* p = parameters.getParameter(paramId);
    if (p == nullptr)
      continue;
    const juce::ValueTree paramTree = params.getChildWithProperty("id", paramId);
    const float norm =
        paramTree.isValid()
            ? p->convertTo0to1(
                  static_cast<float>(static_cast<double>(paramTree.getProperty("value"))))
            : p->getDefaultValue();
    if (changedOnly && std::abs(norm - p->getValue()) < 1.0e-6f)
      continue;
    p->beginChangeGesture();
    p->setValueNotifyingHost(norm);
    p->endChangeGesture();
  }
}

bool TONE3000Processor::renamePreset(const juce::String& presetId, const juce::String& newName) {
  if (!presetManager.rename(presetId, newName))
    return false;
  hostProgramInfoCache.clear();  // host program names follow the rename
  {
    juce::ScopedLock lock(chainMutex);
    if (activePresetId == presetId) {
      activePresetName = newName.trim();
      bumpChainRevision();
    }
  }
  // A rename can reorder the list (name order within a section), moving the
  // active preset's program index.
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
  return true;
}

bool TONE3000Processor::deletePreset(const juce::String& presetId) {
  if (!presetManager.remove(presetId))
    return false;
  hostProgramInfoCache.clear();
  {
    juce::ScopedLock lock(chainMutex);
    if (activePresetId == presetId) {
      activePresetId.clear();
      activePresetName.clear();
      bumpChainRevision();
    }
  }
  // Every preset after the deleted one shifted down a program slot (and the
  // active one may be gone entirely), so host program state moved.
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
  return true;
}

bool TONE3000Processor::movePreset(const juce::String& presetId, int delta) {
  // Pure list-order change: nothing about the loaded chain moves, so no
  // revision bump; the UI re-pulls the preset list after the call. Program
  // numbers follow the list order though, so host displays must refresh.
  if (!presetManager.move(presetId, delta))
    return false;
  hostProgramInfoCache.clear();
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
  return true;
}

void TONE3000Processor::presetsImported() {
  // The initiating editor may have closed while its documents were staged.
  presetImportFinished.store(true);
  triggerAsyncUpdate();
}

bool TONE3000Processor::isChainAtDefault() const {
  for (const auto& slot : scenes.slots)
    if (slot)
      return false;
  if (activePresetId.isNotEmpty() || stereoEnabled.load() || isSpreadPre())
    return false;
  for (const auto& l : lanes)
    for (const auto& b : l)
      if (b->type != ChainBlockType::INSERT)
        return false;
  // Normalized-space tolerance: UI resets and preset loads land exactly on
  // the default, but a knob dragged back or host automation can be a hair
  // off. 1e-4 of a ±24 dB range is 0.005 dB, far below any UI step.
  for (const auto& paramId : presetParameterIds())
    if (auto* p = parameters.getParameter(paramId))
      if (std::abs(p->getValue() - p->getDefaultValue()) > 1.0e-4f)
        return false;
  return true;
}

bool TONE3000Processor::resetToDefault() {
  capturePluginStates();
  {
    juce::ScopedLock lock(chainMutex);
    if (isChainAtDefault())
      return false;  // nothing to reset; spare the audio the edit fade
  }

  supersedeStagedPreset();

  // The whole chain is replaced, so mute-splice the swap like a preset load.
  ChainEditFade editFade(*this);

  Lane retired;  // destroyed after the lock; see restoreChainSnapshot
  {
    juce::ScopedLock lock(chainMutex);
    pushChainHistory();
    // A bare snapshot *is* the default state: the restore retires every
    // block (lanes pad back to fresh insert slots), turns stereo off and
    // clears the routing, in one undoable step.
    retired = restoreChainSnapshot(juce::ValueTree("ChainSnapshot"));
    activePresetId.clear();
    activePresetName.clear();
  }
  retired.clear();

  applyPresetParameters({});  // every parameter to its default

  juce::Logger::writeToLog("[Presets] Reset to default");
  // The active preset is gone, so the host program index fell back (see
  // getCurrentProgram); keep host program displays in step.
  updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
  // No deferred fade release: an empty chain queues no model loads.
  return true;
}

// #############################
// HOST PROGRAM API
// #############################
//
// The internal preset list, exposed as the JUCE/host program list. This is
// what makes MIDI program changes work in VST3 hosts (Cubase, Ableton, VST
// Live; GitHub issue #38): VST3 never delivers PC as MIDI. JUCE's wrapper
// reconstructs CCs/notes/pitch bend/aftertouch from IMidiMapping emulation
// parameters, but a program change can only arrive as a change of the
// wrapper's program parameter, which exists only when getNumPrograms() > 1.
// Hosts map incoming PC n onto that parameter and the wrapper lands it in
// setCurrentProgram(n) on the message thread. Raw-MIDI formats (Standalone,
// AU, LV2, CLAP) keep delivering PC through MidiMapper::processMidi →
// loadPresetAtIndex; both routes load the preset at index n in list order,
// so a preset's PC number (shown in the preset browser) means the same tone
// everywhere.
//
// Known wrapper edge, accepted: on an instance that never had a preset
// active, getCurrentProgram() necessarily reports 0, and JUCE's VST3
// wrapper drops program changes that match the current program, so the
// very first PC targeting program 0 is swallowed until any other program
// (or any preset via UI/MIDI) has been selected. Every JUCE plugin with
// programs shares this; the alternative (reserving slot 0) would shift the
// advertised "PC n = nth preset" numbering.

int TONE3000Processor::getNumPrograms() {
  return kNumHostPrograms;
}

int TONE3000Processor::getCurrentProgram() {
  juce::String id;
  {
    juce::ScopedLock lock(chainMutex);
    id = activePresetId;
  }
  if (id.isEmpty())
    return 0;  // no active preset; the API still needs a valid index
  // Fresh list, not the name cache: guards compare against this (see
  // applyHostProgram and the wrapper's own echo suppression), so it must
  // track the store exactly. One scan per call, event-rate only.
  const auto presets = presetManager.list();
  const int count = juce::jmin(static_cast<int>(presets.size()), kNumHostPrograms);
  for (int i = 0; i < count; ++i)
    if (presets[static_cast<size_t>(i)].id == id)
      return i;
  return 0;  // active preset deleted elsewhere or beyond the program range
}

void TONE3000Processor::setCurrentProgram(int index) {
  if (index < 0 || index >= kNumHostPrograms)
    return;
  // Preset loads are heavyweight message-thread work (chain lock, undo
  // history, background model builds). VST3 lands here on the message
  // thread, but the AudioProcessor contract doesn't promise one, so defer
  // exactly like MidiMapper defers its PC deliveries.
  if (juce::MessageManager::existsAndIsCurrentThread()) {
    applyHostProgram(index);
  } else {
    pendingHostProgram.store(index);
    triggerAsyncUpdate();
  }
}

void TONE3000Processor::applyHostProgram(int index) {
  const auto presets = presetManager.list();
  if (index < 0 || index >= static_cast<int>(presets.size()))
    return;  // empty program slot: ignore, like an out-of-range PC
  {
    juce::ScopedLock lock(chainMutex);
    // Already active, or already on its way in: a host echo or re-select
    // must not reload (and wipe knob tweaks).
    if (targetPresetId() == presets[static_cast<size_t>(index)].id)
      return;
  }
  loadPreset(presets[static_cast<size_t>(index)].id);
}

const juce::String TONE3000Processor::getProgramName(int index) {
  // Mutations clear the snapshot; the 500 ms expiry re-reads names saved by
  // another instance sharing the preset folder.
  const auto now = juce::Time::getMillisecondCounter();
  if (hostProgramInfoCache.empty() || now - hostProgramInfoCacheTime > 500) {
    hostProgramInfoCache = presetManager.list();
    hostProgramInfoCacheTime = now;
  }
  if (index >= 0 && index < static_cast<int>(hostProgramInfoCache.size()))
    return hostProgramInfoCache[static_cast<size_t>(index)].name;
  return "(empty)";
}

void TONE3000Processor::changeProgramName(int, const juce::String&) {
  // Preset renames go through renamePreset (the preset browser); host
  // program-name edits are not supported.
}
