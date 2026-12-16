#include "StandaloneRecovery.h"

#include <set>

#include "AppData.h"
#include "Processor.h"
#include "RecoveryFile.h"

namespace {

using t3k::ui::UiPrefs;
using t3k::recovery::readRig;

constexpr int kIntervalMs = 15000;

// Message thread only. OS locks may be reentrant within one process.
std::set<juce::File> writerRoots;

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

bool writeRig(const juce::File& root, const juce::ValueTree& rig, bool firstWrite,
              const std::atomic<unsigned>& generation, unsigned request) {
  using namespace t3k::recovery;
  FileAccess access(root);
  if (!access.enter() || !modelsAvailable(rig, root) || !root.createDirectory())
    return false;
  const auto file = root.getChildFile(kFileName);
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
  if (!readRig(temp.getFile()).isValid() || generation.load() != request)
    return false;

  // Keep the startup generation through every edit in this session. A
  // failed rotation must leave the startup file at its original path.
  const auto startup = firstWrite ? readRig(file) : juce::ValueTree{};
  if (startup.isValid() && startup["session"] != rig["session"]) {
    juce::TemporaryFile previous(root.getChildFile(kPreviousFileName));
    if (!file.copyFileTo(previous.getFile()) || !readRig(previous.getFile()).isValid() ||
        generation.load() != request || !previous.overwriteTargetFileWithTemporary())
      return false;
  }
  return generation.load() == request && temp.overwriteTargetFileWithTemporary();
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
      root_(root == juce::File() ? t3k::appdata::root() : root) {
  prefs_.addListener(this);
  // Undo and redo of a restore are recalls too. Observe them immediately
  // so only subsequent edits can replace the last good backup.
  owner_.onRecoveryRecall = [this] {
    observed_ = {};
    if (isTimerRunning())
      observe(true);
  };
  sync();
}

StandaloneRecovery::~StandaloneRecovery() {
  stopTimer();
  owner_.onRecoveryRecall = {};
  prefs_.removeListener(this);
  releaseWriter();
}

bool StandaloneRecovery::claimWriter() {
  if (writerLock_)
    return true;
  if (writerRoots.count(root_) != 0)
    return false;
  auto lock = std::make_unique<juce::InterProcessLock>(
      "t3k-rig-writer-" + juce::String::toHexString(root_.getFullPathName().hashCode64()));
  if (!lock->enter(0))
    return false;
  writerRoots.insert(root_);
  writerLock_ = std::move(lock);
  return true;
}

void StandaloneRecovery::releaseWriter() {
  writer_.reset();  // Finish any active copy before a different session rotates it.
  if (writerLock_) {
    writerLock_->exit();
    writerLock_.reset();
    writerRoots.erase(root_);
    wroteThisSession_ = false;
  }
}

void StandaloneRecovery::prefChanged(const juce::String& key) {
  if (key == UiPrefs::kAdvancedTools || key == kAutoBackup)
    sync();
}

void StandaloneRecovery::sync() {
  const bool advanced = prefs_.getBool(UiPrefs::kAdvancedTools, false);
  const bool enabled = advanced && prefs_.getBool(kAutoBackup, false);
  if (enabled == isTimerRunning())
    return;
  ++generation_;
  setIssue(Issue::none);
  observed_ = {};
  if (enabled) {
    startTimer(kIntervalMs);
    observe(true);
    if (!claimWriter())
      setIssue(Issue::inUse);
  } else {
    stopTimer();
    releaseWriter();
  }
}

void StandaloneRecovery::setIssue(Issue next) {
  if (issue_.exchange(next) != next)
    sendChangeMessage();
}

void StandaloneRecovery::checkpoint() {
  // A DAW in another process can disable either opt-in between ticks.
  prefs_.sync();
  if (!isTimerRunning() || pending_.isValid() || writing())
    return;
  if (!claimWriter()) {
    setIssue(Issue::inUse);
    return;
  }
  observe(false);
}

void StandaloneRecovery::observe(bool baseline) {
  const auto revision = owner_.getCurrentChainRevision();
  const auto params = owner_.capturePresetParameters();
  // Continuous MIDI changes defer the revision until the gesture settles.
  if (!baseline && issue() == Issue::none && revision == revision_ && !owner_.pendingParamBumpAt.load() &&
      params.isEquivalentTo(observed_.getChildWithName("Params")))
    return;

  juce::String presetId;
  juce::ValueTree rig("StandaloneRecovery");
  bool atDefault = false;
  auto blocked = Issue::none;
  {
    // Take the baseline before returning to the editor. Deferring a busy
    // baseline until the next tick would absorb the player's first edit.
    // As for undo, only snapshot settings here. Model I/O runs on the worker.
    juce::ScopedLock lock(owner_.chainMutex);
    if (owner_.pendingPresetId.isNotEmpty())
      blocked = Issue::loading;
    for (const auto& lane : owner_.lanes)
      for (const auto& live : lane)
        if (const auto* block = owner_.committedBlock(*live); block != nullptr) {
          if (block->loadFailed && !block->modelLoading)
            blocked = Issue::failedModel;
          else if (block->modelLoading && blocked == Issue::none)
            blocked = Issue::loading;
        }
    if (baseline || blocked == Issue::none) {
      presetId = owner_.activePresetId;
      atDefault = owner_.isChainAtDefault();
      rig.appendChild(owner_.captureChainSnapshot(), nullptr);
    }
  }
  if (!baseline && blocked != Issue::none) {
    setIssue(blocked);
    return;
  }
  rig.appendChild(params, nullptr);
  revision_ = revision;
  const auto settings = settingsOf(rig);
  const bool changed = !settings.isEquivalentTo(observed_);
  observed_ = settings;
  if (baseline || (!changed && issue() != Issue::write)) {
    setIssue(blocked);
    return;
  }
  // A missing preset cannot prove the changed settings are already saved.
  if (atDefault || (presetId.isNotEmpty() &&
                    owner_.comparePreset(presetId) == TONE3000Processor::PresetComparison::clean)) {
    setIssue(Issue::none);
    return;
  }

  if (!writer_)
    writer_ = std::make_unique<juce::ThreadPool>(1, juce::Thread::osDefaultStackSize, juce::Thread::Priority::low);
  // Re-enabling backups in this window keeps the previous generation
  // unless another window took ownership and wrote a new file meanwhile.
  rig.setProperty("session", session_.toString(), nullptr);
  rig.setProperty("savedAt", juce::Time::currentTimeMillis(), nullptr);
  writer_->addJob([this, rig, request = generation_.load()] {
    const bool saved = writeRig(root_, rig, !wroteThisSession_, generation_, request);
    wroteThisSession_ |= saved;
    if (generation_.load() == request) {
      if (!saved && issue() != Issue::write)
        juce::Logger::writeToLog("[Recovery] Could not update the standalone rig backup");
      issue_ = saved ? Issue::none : Issue::write;
      sendChangeMessage();
    }
  });
}

juce::File StandaloneRecovery::fileFor(Copy copy) const {
  return root_.getChildFile(copy == Copy::latest ? t3k::recovery::kFileName : t3k::recovery::kPreviousFileName);
}

bool StandaloneRecovery::hasBackup(Copy copy) const { return fileFor(copy).existsAsFile(); }

juce::Result StandaloneRecovery::prepareRestore(juce::String& savedAt, Copy copy) {
  cancelRestore();
  if (writing())
    return juce::Result::fail("Saving the latest edits. Try again in a moment.");
  if (!hasBackup(copy))
    return juce::Result::fail("No rig backup yet.");
  const auto rig = readRig(fileFor(copy));
  if (!rig.isValid())
    return juce::Result::fail("The rig backup is damaged or incompatible.");
  savedAt = juce::Time(static_cast<juce::int64>(rig["savedAt"])).toString(true, true, true, true);
  pending_ = rig;
  return juce::Result::ok();
}

juce::Result StandaloneRecovery::confirmRestore() {
  const auto rig = pending_;
  cancelRestore();
  if (!rig.isValid())
    return juce::Result::fail("No backup selected.");
  if (!modelsAvailable(rig, root_))
    return juce::Result::fail("A model is missing or unreadable. Your current rig is unchanged.");

  // No preset identity: use the normal mute, model loading and full undo
  // path without writing to the preset store or selecting a save target.
  owner_.supersedeStagedPreset();
  owner_.applyPreset({}, rig);
  owner_.onRecoveryRecall();
  return juce::Result::ok();
}
