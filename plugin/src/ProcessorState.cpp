#include "Processor.h"

#include <atomic>
#include <cmath>
#include <cstring>

#include "AppData.h"
#include "LegacyParamIds.h"

// #############################
// STATE PERSISTENCE
// #############################

// Machine-wide user settings.
// Shared PropertiesFile for preferences that belong to the machine, not the
// session/preset (multi-core processing, the default A2 size for new
// blocks, and the machine defaults for the calibration and oversampling
// parameters). Same app-data root as PresetManager (AppData.h).
namespace {

constexpr auto kMultiCoreKey = "multiCore";
constexpr auto kNamSlimSizeDefaultKey = "namSlimSizeDefault";
// The loudness match reference, in LUFS (see setMatchReference). Also the
// property name it takes in the project state.
constexpr auto kMatchReferenceKey = "matchReference";

// Plugin Settings parameters that double as machine-wide defaults (see
// Processor.h, isMachineDefaultParameter). Each is stored under its
// parameter id.
constexpr const char* kMachineDefaultParameterIds[] = {"calibrateInput", "inputCalibrationLevel",
                                                       "osEnabled", "osFactor"};

// Process-wide test switch for the constructor's seeding (see
// disableMachineDefaultParametersForTesting).
std::atomic<bool> machineDefaultParametersEnabled{true};

// Magic prefix for the binary ValueTree state format (see getStateInformation).
constexpr char kStateMagic[] = {'T', '3', 'K', 'B'};

// Bump when the TONE3000State tree changes shape. Readers ignore state from a
// newer schema rather than guessing at it.
constexpr int kStateSchemaVersion = 2;

// ValueTree can return a partial tree on EOF. In particular, a missing
// final child count reads as zero, indistinguishable from a complete leaf.
class StateInput final : public juce::MemoryInputStream {
public:
  using MemoryInputStream::MemoryInputStream;

  int read(void* dest, int bytes) override {
    const int count = MemoryInputStream::read(dest, bytes);
    if (count != bytes)
      invalid = true;
    return count;
  }

  // The only compressed integers in a ValueTree are sizes and counts.
  // JUCE can interpret a negative child count as a complete leaf and an
  // oversized length as an empty value. Reject both before applying the rig.
  int readCompressedInt() override {
    if (invalid || isExhausted() ||
        static_cast<const juce::uint8*>(getData())[getPosition()] > 4) {
      invalid = true;
      return 0;
    }
    const int count = MemoryInputStream::readCompressedInt();
    if (count < 0 || count > getNumBytesRemaining()) {
      invalid = true;
      return 0;
    }
    return count;
  }

  // ValueTree uses readString for node and property names. String values
  // have a separate, length-prefixed representation and may be empty.
  juce::String readString() override {
    auto name = invalid ? juce::String{} : MemoryInputStream::readString();
    if (name.isEmpty())
      invalid = true;
    return name;
  }

  bool invalid = false;
};

juce::PropertiesFile::Options userSettingsOptions() {
  juce::PropertiesFile::Options options;
  // getDefaultFile() uses applicationName as the filename stem. "preferences"
  // keeps this store distinct from the standalone holder's TONE3000.settings
  // in the same folder: two PropertiesFile instances on one file clobber each
  // other, since each save rewrites the whole file from its in-memory copy.
  options.applicationName = "preferences";
  options.filenameSuffix = ".settings";
  // Only read when folderName is relative; set so getDefaultFile() accepts
  // the options at all on macOS / iOS (it asserts on the legacy default).
  options.osxLibrarySubFolder = "Application Support";
  // The data root as an absolute path (getDefaultFile() takes one verbatim),
  // so the file sits beside the presets and the stash on every platform,
  // including the App Group container on iOS.
  options.folderName = t3k::appdata::root().getFullPathName();
  return options;
}

// Save now and say so when it fails: with an unwritable app-data folder,
// settings silently vanish on every relaunch, and the log's startup snapshot
// ("exists=no" forever) is the only trace (github issue #76). The
// constructor heals the folder (see ensureWritableDir); this keeps the
// write itself honest.
void saveSettingsOrLog(juce::PropertiesFile& settings) {
  if (!settings.saveIfNeeded())
    juce::Logger::writeToLog("[Processor] Couldn't write the settings file: " +
                             settings.getFile().getFullPathName());
}

}  // namespace

juce::File TONE3000Processor::getSettingsFile() {
  return userSettingsOptions().getDefaultFile();
}

juce::PropertiesFile::Options TONE3000Processor::uiPreferencesOptions() {
  // Same folder as the shared settings, own file: the native UI's per-machine
  // preferences get written by the editor on every toggle, and two
  // PropertiesFile instances must never share a file.
  auto options = userSettingsOptions();
  options.applicationName = "ui-preferences";
  return options;
}

bool TONE3000Processor::readPersistedMultiCoreEnabled() {
  return juce::PropertiesFile(userSettingsOptions()).getBoolValue(kMultiCoreKey, true);
}

double TONE3000Processor::readPersistedNamSlimSizeDefault() {
  // 0.0 = lite, the shipped default (see ChainBlock::namSlimSize).
  return juce::jlimit(
      0.0, 1.0,
      juce::PropertiesFile(userSettingsOptions()).getDoubleValue(kNamSlimSizeDefaultKey, 0.0));
}

void TONE3000Processor::setMultiCoreEnabled(bool enabled, bool persist) {
  if (multiCoreEnabled.load() == enabled)
    return;

  // No fade, no lock: the flag only picks serial vs. parallel scheduling for
  // the next callback, and both schedules produce bit-identical audio.
  multiCoreEnabled.store(enabled);
  if (persist) {
    juce::PropertiesFile settings(userSettingsOptions());
    settings.setValue(kMultiCoreKey, enabled);
    saveSettingsOrLog(settings);
  }

  juce::Logger::writeToLog(juce::String("[Processor] Multi-core processing ") +
                           (enabled ? "enabled" : "disabled"));
  bumpChainRevision();
}
void TONE3000Processor::setNamSlimSizeDefault(double slimSize) {
  slimSize = juce::jlimit(0.0, 1.0, slimSize);
  if (namSlimSizeDefault.load() == slimSize)
    return;

  // No fade, no lock: loaded engines are untouched (each block owns its
  // size); this only decides what loadTone stamps on the next new block.
  namSlimSizeDefault.store(slimSize);
  juce::PropertiesFile settings(userSettingsOptions());
  settings.setValue(kNamSlimSizeDefaultKey, slimSize);
  saveSettingsOrLog(settings);

  juce::Logger::writeToLog("[Processor] Default NAM A2 size set to " + juce::String(slimSize));
  bumpChainRevision();
}

bool TONE3000Processor::isMachineDefaultParameter(const juce::String& paramId) {
  for (const auto* id : kMachineDefaultParameterIds)
    if (paramId == id)
      return true;
  return false;
}

void TONE3000Processor::disableMachineDefaultParametersForTesting() {
  machineDefaultParametersEnabled.store(false);
}

void TONE3000Processor::writeMachineDefaultParameter(juce::PropertySet& settings,
                                                     const juce::String& paramId) const {
  auto* p = parameters.getParameter(paramId);
  if (p == nullptr)
    return;
  settings.setValue(paramId, static_cast<double>(p->convertFrom0to1(p->getValue())));
}

void TONE3000Processor::applyMachineDefaultParameters(const juce::PropertySet& settings) {
  juce::String applied;
  for (const auto* id : kMachineDefaultParameterIds) {
    if (!settings.containsKey(id))
      continue;
    auto* p = parameters.getParameter(id);
    if (p == nullptr)
      continue;
    // Out-of-range file values (a hand edit, a future build's wider range)
    // clamp to the parameter's own range through convertTo0to1.
    const auto denormalised = static_cast<float>(settings.getDoubleValue(id));
    p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->convertTo0to1(denormalised)));
    applied << (applied.isEmpty() ? "" : ", ") << id << "=" << settings.getValue(id);
  }
  // The loudness match reference is the player's listening level, so a new
  // instance starts from the one in use on this machine. Read strictly: the
  // file holds text, and a value that is not a level leaves things as they
  // are (see matchReferenceFrom).
  if (settings.containsKey(kMatchReferenceKey)) {
    const juce::String stored = settings.getValue(kMatchReferenceKey);
    if (const auto reference = matchReferenceFrom(stored)) {
      setMatchReference(*reference, /*persist=*/false);
      applied << (applied.isEmpty() ? "" : ", ") << kMatchReferenceKey << "=" << stored;
    } else {
      juce::Logger::writeToLog("[Processor] Ignored a loudness match reference that is not a level: \"" +
                               stored + "\"");
    }
  }
  if (applied.isNotEmpty())
    juce::Logger::writeToLog("[Processor] Machine defaults applied: " + applied);
}

std::optional<double> TONE3000Processor::matchReferenceFrom(const juce::var& stored) {
  double value = 0.0;
  if (stored.isDouble() || stored.isInt() || stored.isInt64()) {
    value = static_cast<double>(stored);
  } else if (stored.isString()) {
    // An optional sign, digits with at most one point among them, and
    // nothing else: String::getDoubleValue alone reads "" as 0 and stops
    // quietly at the first character it does not like.
    const juce::String text = stored.toString().trim();
    const int length = text.length();
    int at = (length > 0 && (text[0] == '+' || text[0] == '-')) ? 1 : 0;
    int digits = 0;
    bool point = false;
    for (; at < length; ++at) {
      if (juce::CharacterFunctions::isDigit(text[at]))
        ++digits;
      else if (text[at] == '.' && !point)
        point = true;
      else
        return std::nullopt;
    }
    if (digits == 0)
      return std::nullopt;
    value = text.getDoubleValue();
  } else {
    return std::nullopt;
  }
  if (!std::isfinite(value) || value < kMatchReferenceMin || value > kMatchReferenceMax)
    return std::nullopt;
  return value;
}

std::optional<double> TONE3000Processor::getMatchReference() const {
  const double lufs = matchReference.load();
  return lufs < kNoMatchReference ? std::optional<double>(lufs) : std::nullopt;
}

void TONE3000Processor::writeMatchReferenceDefault(juce::PropertySet& settings) const {
  if (const auto lufs = getMatchReference())
    settings.setValue(kMatchReferenceKey, *lufs);
  else
    settings.removeValue(kMatchReferenceKey);
}

void TONE3000Processor::setMatchReference(std::optional<double> lufs, bool persist) {
  // A value no loudness can take is no reference at all, not one to chase
  // with 24 dB of gain.
  const auto valid = lufs.has_value() ? matchReferenceFrom(*lufs) : std::nullopt;
  const double next = valid.value_or(kNoMatchReference);
  const bool changed = matchReference.exchange(next) != next;
  // The test binary never touches the user's settings file, whichever call
  // gets here (a finished measurement persists too).
  if (persist && machineDefaultParametersEnabled.load()) {
    juce::PropertiesFile settings(userSettingsOptions());
    writeMatchReferenceDefault(settings);
    saveSettingsOrLog(settings);
  }
  if (changed)
    bumpChainRevision();
}

void TONE3000Processor::persistParameterAsMachineDefault(const juce::String& paramId) {
  // Only the Settings-page set: a stray id here would turn a tone parameter
  // into a machine-wide default.
  if (!isMachineDefaultParameter(paramId)) {
    jassertfalse;
    return;
  }
  juce::PropertiesFile settings(userSettingsOptions());
  writeMachineDefaultParameter(settings, paramId);
  saveSettingsOrLog(settings);
}

void TONE3000Processor::seedMachineDefaultParameters() {
  if (!machineDefaultParametersEnabled.load())
    return;
  // Nothing on disk yet: a fresh install runs on the parameter defaults.
  if (!getSettingsFile().existsAsFile())
    return;
  applyMachineDefaultParameters(juce::PropertiesFile(userSettingsOptions()));
}

// A live block or the settings-only copy taken for scene history.
static juce::ValueTree blockSettingsTree(const auto& block, bool history = true) {
  juce::ValueTree blockState("ChainBlock");

  blockState.setProperty("id", juce::String(block.id), nullptr);
  blockState.setProperty("type", chainBlockTypeToString(block.type), nullptr);
  blockState.setProperty("enabled", block.enabled, nullptr);
  if (!isEffect(block.type)) {
    blockState.setProperty("normalize", block.normalizeEnabled, nullptr);
    blockState.setProperty("slimSize", block.namSlimSize, nullptr);
    blockState.setProperty("irStereo", block.irStereoEnabled, nullptr);
  }
  blockState.setProperty("inputGain", block.inputGainNormalized, nullptr);
  blockState.setProperty("outputGain", block.outputGainNormalized, nullptr);
  blockState.setProperty("mix", block.mixNormalized, nullptr);

  if (isEffect(block.type)) {
    if (block.plugin) block.plugin->write(blockState, history);
    for (const auto& c : effectControls(chainEffect(block.type)))
      blockState.setProperty(c.key, block.effectParams.*c.member, nullptr);
  } else if (isModel(block.type)) {
    blockState.setProperty("toneId", block.toneId, nullptr);
    blockState.setProperty("toneJson", block.toneJson, nullptr);
    blockState.setProperty("activeModelId", block.activeModelId, nullptr);
  }
  if (block.type != ChainBlockType::INSERT)
    blockState.appendChild(block.eq.toValueTree(), nullptr);

  return blockState;
}

juce::ValueTree TONE3000Processor::serializeBlockSettings(const ChainBlock& block, bool history) {
  return blockSettingsTree(block, history);
}

ChainHistory::State TONE3000Processor::captureSceneHistory(
    juce::uint32 revision, const std::array<size_t, kNumLanes>& counts) const {
  // Live recall has no mute window for building hundreds of ValueTrees.
  // Allocate the rows first, then copy only scalars and shared tone strings
  // under the lock. Model bytes, engines and IR workers never leave the rig.
  struct Row {
    std::string id;
    ChainBlockType type;
    bool enabled, normalizeEnabled, irStereoEnabled;
    double namSlimSize;
    float inputGainNormalized, outputGainNormalized, mixNormalized;
    int toneId, activeModelId;
    juce::String toneJson;
    EffectParams effectParams;
    std::shared_ptr<HostedPlugin> plugin;
    BlockEq eq;
  };
  std::array<std::vector<Row>, kNumLanes> rows;
  for (size_t n = 0; n < rows.size(); ++n) {
    rows[n].resize(counts[n]);
    for (auto& row : rows[n])
      row.id.reserve(128);
  }
  SceneBank bank;
  SharedLane branch, merge;
  bool stereo, pre;
  {
    juce::ScopedLock lock(chainMutex);
    if (revision != chainRevision.load() || audition)
      return {};
    bank = scenes;
    stereo = stereoEnabled.load();
    pre = isSpreadPre();
    branch = chainBranch;
    merge = chainMerge;
    for (size_t n = 0; n < rows.size(); ++n) {
      if (lanes[n].size() != rows[n].size())
        return {};
      for (size_t j = 0; j < rows[n].size(); ++j) {
        const auto& b = *lanes[n][j];
        auto& row = rows[n][j];
        row.id = b.id;
        row.type = b.type;
        row.enabled = b.enabled;
        row.normalizeEnabled = b.normalizeEnabled;
        row.irStereoEnabled = b.irStereoEnabled;
        row.namSlimSize = b.namSlimSize;
        row.inputGainNormalized = b.inputGainNormalized;
        row.outputGainNormalized = b.outputGainNormalized;
        row.mixNormalized = b.mixNormalized;
        row.toneId = b.toneId;
        row.activeModelId = b.activeModelId;
        row.toneJson = b.toneJson;
        row.eq = b.eq;
        row.effectParams = b.effectParams;
        row.plugin = b.plugin;
      }
    }
  }
  juce::ValueTree snapshot("ChainSnapshot");
  snapshot.setProperty("stereoEnabled", stereo, nullptr);
  snapshot.setProperty("spreadPre", pre, nullptr);
  if (branch.active) {
    snapshot.setProperty("branched", true, nullptr);
    snapshot.setProperty("branchSide", chainSideName(branch.home), nullptr);
    if (branch.split != BranchSplit::Full)
      snapshot.setProperty("branchSplit", branchSplitToString(branch.split), nullptr);
  }
  if (merge.active) {
    snapshot.setProperty("merged", true, nullptr);
    snapshot.setProperty("mergeSide", chainSideName(merge.home), nullptr);
  }
  for (const auto side : kChainSides) {
    juce::ValueTree tree(chainSideTreeName(side));
    for (const auto& row : rows[static_cast<size_t>(laneIndex(side))])
      tree.appendChild(blockSettingsTree(row), nullptr);
    if (tree.getNumChildren() != 0)
      snapshot.appendChild(tree, nullptr);
  }
  return {snapshot, std::move(bank), capturePresetParameters()};
}

void TONE3000Processor::applyBlockSettings(ChainBlock& block, const juce::ValueTree& blockState) {
  block.sceneTailFrames = 0;
  const auto normalized = [&](const char* key, float fallback) {
    const auto value = static_cast<double>(blockState.getProperty(key, fallback));
    return std::isfinite(value) ? static_cast<float>(juce::jlimit(0.0, 1.0, value)) : fallback;
  };
  const auto kind = chainEffect(block.type);
  block.enabled = static_cast<bool>(blockState.getProperty("enabled", true));
  block.inputGainNormalized = normalized("inputGain", 0.5f);
  block.outputGainNormalized = normalized("outputGain", 0.5f);
  block.mixNormalized = normalized("mix", defaultEffectMix(kind));

  if (block.type == ChainBlockType::VST3) {
    // Power, order and gain edits belong to the chain. Undoing one must
    // leave the vendor's live controls and open window alone.
    if (!block.plugin || !block.plugin->matchesHistory(blockState)) {
      block.plugin = HostedPlugin::read(blockState);
      block.loaded = false;
      block.modelLoading = supportsHostedPlugins();
      block.loadFailed = !block.modelLoading;
      if (block.modelLoading) triggerAsyncUpdate();
    }
  } else if (isEffect(block.type)) {
    // A reused effect starts with the same defaults as a new one. Missing
    // or malformed fields must never inherit the previous preset's values.
    block.effectParams = defaultEffectParams(kind);
    for (const auto& c : effectControls(kind)) {
      const auto* key = c.key;
      const auto value = blockState.getProperty(key);
      if (value.isDouble() || value.isInt() || value.isInt64())
        setEffectParam(block.effectParams, kind, key, static_cast<double>(value));
    }
  } else {
    block.normalizeEnabled = static_cast<bool>(blockState.getProperty("normalize", true));
    block.irStereoEnabled = static_cast<bool>(blockState.getProperty("irStereo", true));

    // States from before per-block sizes restore as lite (0.0). An engine the
    // restore keeps loaded (see reconcileChainFromTree) retiers in place: the
    // NAM container fast-paths an unchanged tier, and every restore path runs
    // under the chain-edit fade, so a real retier splices in silently.
    block.namSlimSize =
        juce::jlimit(0.0, 1.0, static_cast<double>(blockState.getProperty("slimSize", 0.0)));
    if (block.namEngine != nullptr)
      block.namEngine->setSlimmableSize(block.namSlimSize);
  }

  if (block.type != ChainBlockType::INSERT) {
    // A missing Eq child restores as flat. The restored bands are then
    // designed for the live chain rate: this is the creation funnel for
    // duplicated, pasted and undo/preset-restored blocks, none of which
    // prepareChain has seen.
    block.eq.restoreFromValueTree(blockState.getChildWithName("Eq"));
    prepareBlockForChainRate(block);
  }
}

void TONE3000Processor::serializeChainToTree(
    const std::vector<std::unique_ptr<ChainBlock>>& blocks, juce::ValueTree& chainState,
    PendingArtwork* artwork, PluginSnapshot plugins) const {
  for (const auto& live : blocks) {
    // An auditioned tone is not part of the chain: its position stores what
    // it stands in for.
    const ChainBlock* block = committedBlock(*live);
    if (block == nullptr)
      continue;
    const bool linkVendorState = artwork == nullptr && plugins != PluginSnapshot::frozen;
    juce::ValueTree blockState = serializeBlockSettings(*block, linkVendorState);

    if (artwork != nullptr && isEffect(block->type)) {
      // Older versions see a free slot here. See chain_snapshot::blockType.
      blockState.setProperty("effectType", blockState.hasProperty("pluginFormat") ? juce::String("plugin") : chainBlockTypeToString(block->type), nullptr);
      blockState.setProperty("type", "insert", nullptr);
    }

    if ((artwork != nullptr || plugins == PluginSnapshot::withModels) && isModel(block->type)) {
      juce::ValueTree cacheState("ModelCache");
      for (const auto& [modelId, modelData] : block->modelCache) {
        // Only models the block's tone still references are persisted: the
        // active model (what the project needs to reopen offline) and, for
        // local tones, the rest of their stored model list. Auditioned
        // catalog models accumulate in the in-memory cache (switchModel
        // collapses toneJson to the active model but never evicts the old
        // bytes); persisting them would write 50-224 MB states nothing can
        // ever read again, which hosts then multiply across autosaves and
        // backups (issue #127).
        if (!block->referencesModel(modelId))
          continue;

        juce::ValueTree cachedModel("CachedModel");
        cachedModel.setProperty("modelId", modelId, nullptr);

        // Raw bytes in a binary var. The ValueTree binary stream writes these
        // verbatim, which matters because this can run with chainMutex held
        // (~8 MB per heavy rig).
        cachedModel.setProperty(
            "data", juce::var(juce::MemoryBlock(modelData.data(), modelData.size())), nullptr);

        cacheState.appendChild(cachedModel, nullptr);
      }
      blockState.appendChild(cacheState, nullptr);

      const auto url = block->toneVar["local_image"].toString();
      if (artwork != nullptr && url.isNotEmpty()) artwork->emplace_back(blockState, url);
    }

    chainState.appendChild(blockState, nullptr);
  }
}

void TONE3000Processor::embedArtwork(PendingArtwork& pending) {
  for (auto& [block, url] : pending) {
    const auto artwork = localArtworkFile(url);
    juce::MemoryBlock jpeg;
    if (!artwork.loadFileAsData(jpeg)) continue;
    // Reading it is a use, so refresh the stash GC's liveness stamp too.
    artwork.setLastModificationTime(juce::Time::getCurrentTime());
    juce::ValueTree artworkState("LocalImage");
    artworkState.setProperty("data", jpeg, nullptr);
    block.appendChild(artworkState, nullptr);
  }
}

void TONE3000Processor::getStateInformation(juce::MemoryBlock& destData) {
  capturePluginStates();
  juce::ValueTree state("TONE3000State");

  const auto params = parameters.copyState();
  // A v1 reader would silently drop an active trim of up to 24 dB.
  // Use the saved parameter, not a second read racing host automation.
  const bool matched = params.getChildWithProperty("id", "matchEnabled").getProperty("value");
  state.appendChild(params, nullptr);

  // Session-only settings. Presets deliberately don't carry these: input
  // mode is I/O routing, editor scale is a workstation preference, and the
  // MIDI map describes the user's rig, not the tone. (Per-block NAM A2
  // sizes ride the chain snapshot below, with presets and undo.)
  state.setProperty("inputMode", inputModeToString(getInputMode()), nullptr);
  state.setProperty("editorScale", editorScale.load(), nullptr);
  state.setProperty("editorStretch", editorStretch.load(), nullptr);
  state.setProperty("editorExtraHeight", editorExtraHeight.load(), nullptr);
  // The loudness match reference is the player's listening level: with the
  // session, never with a preset. Written once there is one.
  if (const auto reference = getMatchReference())
    state.setProperty(kMatchReferenceKey, *reference, nullptr);
  state.appendChild(midiMapper.toValueTree(), nullptr);

  PendingArtwork artwork;
  {
    juce::ScopedLock lock(chainMutex);
    state.setProperty("activePresetId", activePresetId, nullptr);
    state.setProperty("activePresetName", activePresetName, nullptr);
    // The same ChainSnapshot tree that undo and presets use, with the
    // referenced models' bytes embedded so the project reopens offline
    // (see serializeChainToTree for what qualifies).
    const auto snapshot = captureChainSnapshot(&artwork);
    const bool requiresV2 = matched || snapshot.hasProperty("branchSplit") ||
                            snapshot.getChildWithName("Scenes").isValid();
    state.setProperty("schemaVersion", requiresV2 ? kStateSchemaVersion : 1, nullptr);
    state.appendChild(snapshot, nullptr);
  }
  embedArtwork(artwork);

  // Magic-prefixed binary ValueTree stream. Binary rather than XML so the
  // embedded model bytes go out verbatim; Base64 in XML costs 100+ ms per
  // host save on a heavy rig.
  juce::MemoryOutputStream out(destData, false);
  out.write(kStateMagic, sizeof(kStateMagic));
  state.writeToStream(out);
  DBG("Plugin state saved successfully");
}

void TONE3000Processor::setStateInformation(const void* data, int sizeInBytes) {
  if (sizeInBytes > 0)
    trySetStateInformation(data, static_cast<size_t>(sizeInBytes));
}

// Called only by our CLAP wrapper, whose createPluginFilter() constructs a
// TONE3000Processor. Keep the wrapper independent of the NAM headers.
bool loadTone3000ClapState(juce::AudioProcessor& processor, const juce::MemoryBlock& data) {
  return static_cast<TONE3000Processor&>(processor).trySetStateInformation(data.getData(),
                                                                         data.getSize());
}

bool TONE3000Processor::trySetStateInformation(const void* data, size_t sizeInBytes) {
  juce::ValueTree state;
  if (data != nullptr && sizeInBytes > sizeof(kStateMagic) &&
      std::memcmp(data, kStateMagic, sizeof(kStateMagic)) == 0) {
    StateInput input(static_cast<const char*>(data) + sizeof(kStateMagic),
                     sizeInBytes - sizeof(kStateMagic), false);
    state = juce::ValueTree::readFromStream(input);
    // Older hosts may pad a state chunk after the tree.
    if (input.invalid)
      state = {};
  }

  // Legacy .t3kpreset files also start with T3KB. Validate the session
  // envelope before changing parameters, MIDI mappings, history or routing.
  const juce::ValueTree snapshot = state.getChildWithName("ChainSnapshot");
  if (!state.hasType("TONE3000State") || !snapshot.isValid()) {
    juce::Logger::writeToLog("[Restore] Failed to parse plugin state (" +
                             juce::String(sizeInBytes) + " bytes)");
    return false;
  }

  const auto version = state.getProperty("schemaVersion", 1);
  if ((!version.isInt() && !version.isInt64()) || static_cast<juce::int64>(version) < 1 ||
      static_cast<juce::int64>(version) > kStateSchemaVersion) {
    juce::Logger::writeToLog("[Restore] Unsupported state schema, ignoring");
    return false;
  }

  juce::Logger::writeToLog(
      "[Restore] Restoring state (" + juce::String(sizeInBytes) + " bytes, " +
      juce::String(snapshot.getChildWithName("ChainBlocks").getNumChildren()) + " left / " +
      juce::String(snapshot.getChildWithName("RightChainBlocks").getNumChildren()) +
      " right blocks)");

  // Parameter ids an older build wrote are renamed in place before anything
  // reads them (the tree is this call's own copy); the next save writes the
  // current ids.
  juce::ValueTree parameterState = state.getChildWithName("PARAMETERS");
  juce::ValueTree midiState = state.getChildWithName("MidiMappings");
  if (const int renamed = t3k::legacy_ids::migrateParamIds(parameterState, "id") +
                          t3k::legacy_ids::migrateParamIds(midiState, "targetId");
      renamed > 0)
    juce::Logger::writeToLog("[Restore] Renamed " + juce::String(renamed) + " legacy parameter ids");

  // Hosts can re-set state mid-playback (DAW preset browsers), so mute-splice
  // the restore like any structural edit. The mute is held until the restored
  // chain's models settle (deferred release below); the first audible buffers
  // are the finished rig gliding in, never the raw dry input of still-loading
  // blocks.
  //
  // Armed ahead of the parameters, not just ahead of the chain: they land
  // one at a time, and a callback between two of them plays a rig that was
  // never saved. Harmless for most pairs, not for the Output level and the
  // loudness match trim, which a state can trade against each other (Output
  // down 24 dB, the trim up 24 dB): with one restored and the other not yet,
  // the output is 24 dB hot. Under the mute nobody hears the in-between, and
  // the output stage comes back up on the finished pair (see processBlock).
  supersedeStagedPreset();
  ChainEditFade editFade(*this);

  if (parameterState.isValid()) {
    parameters.replaceState(parameterState);
    DBG("Parameters restored from state");
  }

  // Only an accepted session supersedes queued program selections.
  pendingHostProgram.store(-1);
  inputMode.store(static_cast<int>(
      inputModeFromString(state.getProperty("inputMode").toString())));

  // Older projects have no editorScale; keep the 1x default. The editor
  // clamps to its supported range when it reads this.
  editorScale.store(static_cast<double>(state.getProperty("editorScale", 1.0)));
  // Older projects were aspect-locked: no stretch.
  editorStretch.store(static_cast<int>(state.getProperty("editorStretch", 0)));
  // Default matches the UI's default-visible hint bar (see Processor.h).
  editorExtraHeight.store(static_cast<int>(state.getProperty("editorExtraHeight", 36)));

  // A state that carries a loudness match reference brings it along. One
  // without (saved before the feature, or before the player set one), or
  // with something that is not a level in its place, leaves this instance's
  // as it is, which is the machine-wide one: the level the player's presets
  // were matched to must not vanish with an older project.
  if (const auto reference = matchReferenceFrom(state.getProperty(kMatchReferenceKey)))
    setMatchReference(*reference, /*persist=*/false);

  // A missing child clears the map; a project without mappings must not
  // inherit the previous session's.
  midiMapper.restoreFromValueTree(midiState);

  // A project load is a reconciling restore: matching blocks keep their
  // loaded engines, everything else decodes its embedded model bytes and
  // loads in the background. No synchronous model prepare under the chain
  // lock. (The mute it splices under was armed above, ahead of the
  // parameters.)
  Lane retired;  // destroyed after the lock; see restoreChainSnapshot
  {
    juce::ScopedLock lock(chainMutex);

    retired = restoreChainSnapshot(snapshot);  // updates latency, bumps revision

    pendingAddSide = ChainSide::Left;
    activePresetId = state.getProperty("activePresetId").toString();
    activePresetName = state.getProperty("activePresetName").toString();
    // A project/state load replaces the whole session; undoing across it
    // would resurrect chains the user never saw in this session.
    chainHistory.clear();
    // Likewise the A/B compare slots: the restored rig is rig A, alone.
    compareSlots = {};
    compareLive = 0;
    comparePending = -1;
  }

  editFade.releaseWhenChainLoadsSettle();

  // Tell the host the whole parameter set may have moved. CLAP requires an
  // explicit CLAP_PARAM_RESCAN_VALUES after a state load (clap-juce-extensions
  // maps programChanged to exactly that); VST3/AU hosts drive their own state
  // restores and treat this as a harmless values refresh.
  //
  // Not in the AU wrapper. Its only caller is the host's own restore
  // (RestoreState), during which JUCE holds back every AU event; this one
  // would go out anyway, as ClassInfo and PresentPreset property changes
  // from inside the host's ClassInfo set. Logic can crash handling those
  // while a project is still loading (issue #278).
  if (wrapperType != wrapperType_AudioUnit)
    updateHostDisplay(ChangeDetails{}.withProgramChanged(true));

  DBG("Plugin state restored successfully");
  return true;
}
