#include "StandaloneRecovery.h"

#include <cstring>

#include "AppData.h"
#include "Processor.h"

namespace {

using t3k::ui::UiPrefs;

constexpr int kIntervalMs = 15000;
constexpr int kMaxBytes = 16 * 1024 * 1024;  // settings and tone JSON only
constexpr int kHeaderBytes = 12;

// FNV-1a detects accidental corruption before JUCE's tolerant ValueTree
// reader can turn a partial body into a valid-looking but incomplete rig.
juce::uint32 checksum(const void* bytes, size_t count) {
  juce::uint32 hash = 2166136261u;
  const auto* data = static_cast<const juce::uint8*>(bytes);
  for (size_t i = 0; i < count; ++i)
    hash = (hash ^ data[i]) * 16777619u;
  return hash;
}

bool modelsAvailable(const juce::ValueTree& rig, const juce::File& root) {
  for (const auto& lane : rig.getChildWithName("ChainSnapshot")) {
    for (const auto& block : lane) {
      if (!block.hasType("ChainBlock"))
        return false;
      const auto type = block["type"].toString();
      if (type == "insert")
        continue;
      if (type != "nam" && type != "ir")
        return false;

      const auto tone = juce::JSON::parse(block["toneJson"].toString());
      const int id = block["activeModelId"];
      juce::String url;
      if (const auto* models = tone["models"].getArray()) {
        for (const auto& model : *models)
          if (static_cast<int>(model["id"]) == id) {
            url = model["model_url"].toString();
            break;
          }
      }
      if (url.isEmpty())
        return false;
      if (juce::URL(url).isLocalFile()) {
        const auto file = TONE3000Processor::resolveLocalModelFile(root.getChildFile("LocalModels"), url);
        juce::FileInputStream in(file);
        if (!in.openedOk() || in.getTotalLength() <= 0)
          return false;
      }
    }
  }
  return true;
}

juce::ValueTree readRig(const juce::File& file) {
  juce::FileInputStream in(file);
  char magic[4];
  if (!in.openedOk() || in.read(magic, 4) != 4 || std::memcmp(magic, "T3R1", 4) != 0)
    return {};
  const int count = in.readInt();
  const auto expected = static_cast<juce::uint32>(in.readInt());
  if (count <= 0 || count > kMaxBytes || in.getTotalLength() != count + kHeaderBytes)
    return {};
  juce::MemoryBlock bytes(static_cast<size_t>(count));
  if (in.read(bytes.getData(), count) != count || checksum(bytes.getData(), bytes.getSize()) != expected)
    return {};

  juce::MemoryInputStream body(bytes, false);
  const auto rig = juce::ValueTree::readFromStream(body);
  const auto chain = rig.getChildWithName("ChainSnapshot");
  if (!body.isExhausted() || !rig.hasType("StandaloneRecovery") || !rig.hasProperty("savedAt") ||
      !chain.getChildWithName("ChainBlocks").isValid() || !chain.getChildWithName("RightChainBlocks").isValid() ||
      rig.getChildWithName("Params").getNumChildren() == 0)
    return {};
  return rig;
}

bool writeRig(const juce::File& file, const juce::ValueTree& rig,
              const std::atomic<unsigned>& generation, unsigned request) {
  const auto root = file.getParentDirectory();
  if (!modelsAvailable(rig, root) || !root.createDirectory())
    return false;
  juce::MemoryOutputStream body;
  rig.writeToStream(body);
  if (body.getDataSize() > kMaxBytes)
    return false;

  juce::TemporaryFile temp(file);
  {
    juce::FileOutputStream out(temp.getFile());
    if (!out.openedOk() || !out.write("T3R1", 4) || !out.writeInt(static_cast<int>(body.getDataSize())) ||
        !out.writeInt(static_cast<int>(checksum(body.getData(), body.getDataSize()))) ||
        !out.write(body.getData(), body.getDataSize()))
      return false;
    out.flush();
    if (out.getStatus().failed())
      return false;
  }
  // Verify the closed sibling before replacing the previous good copy.
  return readRig(temp.getFile()).isValid() && generation.load() == request &&
         temp.overwriteTargetFileWithTemporary();
}

// Tone metadata can refresh during startup. Ignore catalog descriptions,
// artwork and internal block identities when comparing the sound.
juce::ValueTree settingsOf(const juce::ValueTree& rig) {
  auto copy = rig.createCopy();
  for (const auto& lane : copy.getChildWithName("ChainSnapshot"))
    for (auto block : lane) {
      block.removeProperty("toneJson", nullptr);
      block.removeProperty("id", nullptr);
    }
  return copy;
}

}  // namespace

StandaloneRecovery::StandaloneRecovery(TONE3000Processor& owner, UiPrefs& prefs, juce::File root)
    : owner_(owner),
      prefs_(prefs),
      file_((root == juce::File() ? t3k::appdata::root() : root).getChildFile("standalone-recovery.bin")) {
  prefs_.addListener(this);
  sync();
}

StandaloneRecovery::~StandaloneRecovery() {
  stopTimer();
  prefs_.removeListener(this);
  writer_.reset();
}

void StandaloneRecovery::prefChanged(const juce::String& key) {
  if (key == UiPrefs::kAdvancedTools || key == kAutoBackup)
    sync();
}

void StandaloneRecovery::sync() {
  const bool advanced = prefs_.getBool(UiPrefs::kAdvancedTools, false);
  if (!advanced)
    cancelRestore();
  const bool enabled = advanced && prefs_.getBool(kAutoBackup, false);
  if (enabled == isTimerRunning())
    return;
  ++generation_;
  writeFailed_ = false;
  observed_ = {};
  if (enabled) {
    startTimer(kIntervalMs);
    observe(true);
  } else {
    stopTimer();
    writer_.reset();
  }
}

void StandaloneRecovery::checkpoint() {
  if (getTimerInterval() > 0 && getTimerInterval() != kIntervalMs)
    startTimer(kIntervalMs);
  if (isTimerRunning() && !pending_.isValid() && !writing())
    observe(!observed_.isValid());
}

void StandaloneRecovery::observe(bool baseline) {
  const auto revision = owner_.getCurrentChainRevision();
  const auto params = owner_.capturePresetParameters();
  if (!baseline && !writeFailed_ && revision == revision_ &&
      params.isEquivalentTo(observed_.getChildWithName("Params")))
    return;

  juce::String presetId;
  juce::ValueTree rig("StandaloneRecovery");
  bool atDefault;
  {
    // As for undo, capture only settings under the chain lock. Never read
    // artwork or copy model caches here. A single busy callback should
    // not cost another 15 seconds, especially on the initial observation.
    juce::ScopedTryLock lock(owner_.chainMutex);
    if (!lock.isLocked()) {
      startTimer(100);
      return;
    }
    if (!baseline && owner_.pendingPresetId.isNotEmpty())
      return;
    if (!baseline) {
      for (const auto& lane : owner_.lanes)
        for (const auto& live : lane)
          if (const auto* block = owner_.committedBlock(*live);
              block != nullptr && (block->modelLoading || block->loadFailed))
            return;
    }
    presetId = owner_.activePresetId;
    atDefault = owner_.isChainAtDefault();
    rig.appendChild(owner_.captureChainSnapshot(), nullptr);
  }
  rig.appendChild(params, nullptr);
  revision_ = revision;
  const auto settings = settingsOf(rig);
  const bool changed = !settings.isEquivalentTo(observed_);
  observed_ = settings;
  if (baseline || (!changed && !writeFailed_))
    return;
  if (atDefault || (presetId.isNotEmpty() && !owner_.isPresetModified(presetId))) {
    if (writeFailed_.exchange(false))
      sendChangeMessage();
    return;
  }

  if (!writer_)
    writer_ = std::make_unique<juce::ThreadPool>(1, juce::Thread::osDefaultStackSize, juce::Thread::Priority::low);
  rig.setProperty("savedAt", juce::Time::currentTimeMillis(), nullptr);
  writer_->addJob([this, rig, request = generation_.load()] {
    const bool saved = writeRig(file_, rig, generation_, request);
    if (generation_.load() == request) {
      if (!saved && !writeFailed_.load())
        juce::Logger::writeToLog("[Recovery] Could not update the standalone rig backup");
      writeFailed_ = !saved;
      sendChangeMessage();
    }
  });
}

juce::Result StandaloneRecovery::prepareRestore(juce::String& savedAt) {
  cancelRestore();
  if (!prefs_.getBool(UiPrefs::kAdvancedTools, false))
    return juce::Result::fail("Enable Advanced Tools to restore a backup.");
  if (writing())
    return juce::Result::fail("Saving the latest edits. Try again in a moment.");
  if (!file_.existsAsFile())
    return juce::Result::fail("No rig backup yet.");
  const auto rig = readRig(file_);
  if (!rig.isValid())
    return juce::Result::fail("The rig backup is damaged or incompatible.");
  savedAt = juce::Time(static_cast<juce::int64>(rig["savedAt"])).toString(true, true, true, true);
  pending_ = rig;
  return juce::Result::ok();
}

juce::Result StandaloneRecovery::confirmRestore() {
  const auto rig = pending_;
  cancelRestore();
  if (!rig.isValid() || !prefs_.getBool(UiPrefs::kAdvancedTools, false))
    return juce::Result::fail("No backup selected.");
  if (!modelsAvailable(rig, file_.getParentDirectory()))
    return juce::Result::fail("A model is missing or unreadable. Your current rig is unchanged.");

  // No preset identity: use the normal mute, model loading and full undo
  // path without writing to the preset store or selecting a save target.
  owner_.supersedeStagedPreset();
  owner_.applyPreset({}, rig);
  observed_ = {};
  if (isTimerRunning())
    observe(true);
  return juce::Result::ok();
}
