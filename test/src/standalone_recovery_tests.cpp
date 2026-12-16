#include "StandaloneRecovery.h"
#include "RecoveryFile.h"
#include "chain_test_helpers.h"

namespace {

using t3k::ui::UiPrefs;
using Copy = StandaloneRecovery::Copy;
using Issue = StandaloneRecovery::Issue;

class StandaloneRecoveryTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(root.createDirectory().wasOk());
    proc.setPresetStoreForTesting(root.getChildFile("Presets"));
    proc.setPlayConfigDetails(2, 2, kFs, 256);
    proc.prepareToPlay(kFs, 256);
  }

  void TearDown() override {
    recovery.reset();
    root.deleteRecursively();
  }

  void enable() {
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    prefs.setBool(StandaloneRecovery::kAutoBackup, true);
    recovery = std::make_unique<StandaloneRecovery>(proc, prefs, root);
  }

  void tick() {
    recovery->checkpoint();
    const auto start = juce::Time::getMillisecondCounter();
    while (recovery->writing() && juce::Time::getMillisecondCounter() - start < 5000)
      juce::Thread::sleep(5);
    ASSERT_FALSE(recovery->writing());
  }

  void edit(float value) { proc.parameters.getParameter("toneBass")->setValueNotifyingHost(value); }
  float bass() const { return proc.parameters.getParameter("toneBass")->getValue(); }

  juce::MemoryBlock bytes(const juce::File& file) {
    juce::MemoryBlock data;
    EXPECT_TRUE(file.loadFileAsData(data));
    return data;
  }

  juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("t3k-recovery-" + juce::Uuid().toString());
  juce::File backup = root.getChildFile(t3k::recovery::kFileName);
  juce::File previousBackup = root.getChildFile(t3k::recovery::kPreviousFileName);
  ChainTestProcessor proc;
  UiPrefs prefs;
  std::unique_ptr<StandaloneRecovery> recovery;
  juce::String when;
};

TEST_F(StandaloneRecoveryTest, RequiresBothOptInsAndDoesNotSaveOnEnableOrMonitoringChanges) {
  recovery = std::make_unique<StandaloneRecovery>(proc, prefs, root);
  edit(0.1f);
  tick();
  prefs.setBool(UiPrefs::kAdvancedTools, true);
  edit(0.2f);
  tick();
  EXPECT_FALSE(backup.exists());
  prefs.setBool(StandaloneRecovery::kAutoBackup, true);
  proc.setInputMode(TONE3000Processor::InputMode::Right);
  proc.parameters.getParameter("chainSoloLeft")->setValueNotifyingHost(1.0f);
  tick();
  EXPECT_FALSE(backup.exists());
  EXPECT_TRUE(recovery->prepareRestore(when).failed());

  edit(0.3f);  // a faceplate edit without a chain revision
  tick();
  ASSERT_TRUE(backup.existsAsFile());
  const auto saved = bytes(backup);
  prefs.setBool(UiPrefs::kAdvancedTools, false);
  edit(0.4f);
  tick();
  EXPECT_EQ(bytes(backup), saved);
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  ASSERT_TRUE(recovery->confirmRestore().wasOk());
  EXPECT_NEAR(bass(), 0.3f, 1.e-6f);
  prefs.setBool(StandaloneRecovery::kAutoBackup, false);
  edit(0.6f);
  tick();
  EXPECT_EQ(bytes(backup), saved);
  EXPECT_TRUE(recovery->prepareRestore(when).wasOk());
  recovery->cancelRestore();
  prefs.setBool(UiPrefs::kAdvancedTools, true);
  EXPECT_TRUE(recovery->prepareRestore(when).wasOk());
}

TEST_F(StandaloneRecoveryTest, CleanPresetChangesAndNewSessionPreservePreviousBackup) {
  enable();
  proc.setStereoMode(true);
  tick();
  ASSERT_TRUE(backup.existsAsFile());
  const auto original = bytes(backup);
  proc.resetToDefault();
  tick();
  edit(0.7f);
  const auto id = proc.savePreset("Clean")["id"].toString();
  ASSERT_TRUE(id.isNotEmpty());
  tick();
  ASSERT_TRUE(proc.resetToDefault());
  ASSERT_TRUE(proc.loadPreset(id));
  tick();
  EXPECT_EQ(bytes(backup), original);

  recovery.reset();
  edit(0.2f);
  enable();
  tick();
  EXPECT_FALSE(proc.isStereoMode());
  EXPECT_NEAR(bass(), 0.2f, 1.e-6f);
  EXPECT_EQ(bytes(backup), original);
  EXPECT_FALSE(recovery->hasBackup(Copy::previous));
  edit(0.8f);
  tick();
  EXPECT_NE(bytes(backup), original);
  ASSERT_TRUE(recovery->hasBackup(Copy::previous));
  EXPECT_EQ(bytes(previousBackup), original);

  prefs.setBool(UiPrefs::kAdvancedTools, false);
  prefs.setBool(UiPrefs::kAdvancedTools, true);
  edit(0.6f);
  tick();
  const auto latest = bytes(backup);
  EXPECT_EQ(bytes(previousBackup), original);
  ASSERT_TRUE(recovery->prepareRestore(when, Copy::previous).wasOk());
  EXPECT_FALSE(proc.isStereoMode());
  ASSERT_TRUE(recovery->confirmRestore().wasOk());
  EXPECT_TRUE(proc.isStereoMode());
  tick();
  EXPECT_EQ(bytes(backup), latest);
  ASSERT_TRUE(proc.undoChain());
  EXPECT_NEAR(bass(), 0.6f, 1.e-6f);

  recovery.reset();
  enable();
  tick();  // opening the next session alone must not rotate either copy
  EXPECT_EQ(bytes(previousBackup), original);
  EXPECT_EQ(bytes(backup), latest);
  edit(0.4f);
  tick();
  EXPECT_EQ(bytes(previousBackup), latest);
}

TEST_F(StandaloneRecoveryTest, FailedRotationLeavesStartupBackupIntactAndRetries) {
  enable();
  edit(0.2f);
  tick();
  const auto original = bytes(backup);
  recovery.reset();
  ASSERT_TRUE(previousBackup.createDirectory().wasOk());
  ASSERT_TRUE(previousBackup.getChildFile("keep").replaceWithText("occupied"));
  enable();
  edit(0.7f);
  tick();
  EXPECT_EQ(recovery->issue(), Issue::write);
  EXPECT_EQ(bytes(backup), original);
  ASSERT_TRUE(previousBackup.deleteRecursively());
  tick();
  EXPECT_EQ(recovery->issue(), Issue::none);
  EXPECT_EQ(bytes(previousBackup), original);
  EXPECT_NE(bytes(backup), original);
}

TEST_F(StandaloneRecoveryTest, SecondWindowCannotOverwriteAnActiveWriterAndResumesWhenItCloses) {
  enable();
  edit(0.6f);
  tick();
  const auto first = bytes(backup);
  ChainTestProcessor other;
  other.setPlayConfigDetails(2, 2, kFs, 256);
  other.prepareToPlay(kFs, 256);
  StandaloneRecovery second(other, prefs, root);
  EXPECT_EQ(second.issue(), Issue::inUse);
  other.parameters.getParameter("toneBass")->setValueNotifyingHost(0.8f);
  second.checkpoint();
  EXPECT_FALSE(second.writing());
  EXPECT_EQ(bytes(backup), first);
  EXPECT_FALSE(previousBackup.exists());

  recovery.reset();
  second.checkpoint();
  const auto started = juce::Time::getMillisecondCounter();
  while (second.writing() && juce::Time::getMillisecondCounter() - started < 5000)
    juce::Thread::sleep(5);
  ASSERT_FALSE(second.writing());
  EXPECT_EQ(second.issue(), Issue::none);
  EXPECT_EQ(bytes(previousBackup), first);
  EXPECT_NE(bytes(backup), first);
}

TEST_F(StandaloneRecoveryTest, UndoBranchedRecoveryRestoresDisplacedInputAndRedoUsesMono) {
  using Mode = TONE3000Processor::InputMode;
  enable();
  proc.setStereoMode(true);
  const auto state = proc.getChainState(-1);
  const auto slot = (*state["chain"].getArray())[0]["blockId"].toString().toStdString();
  ASSERT_TRUE(proc.setChainBranch("left", slot));
  tick();
  ASSERT_TRUE(proc.clearChainBranch());
  proc.setInputMode(Mode::DualMono);
  ASSERT_EQ(proc.getInputMode(), Mode::DualMono);
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  ASSERT_TRUE(recovery->confirmRestore().wasOk());
  EXPECT_EQ(proc.getInputMode(), Mode::Left);
  ASSERT_TRUE(proc.undoChain());
  EXPECT_EQ(proc.getInputMode(), Mode::DualMono);
  ASSERT_TRUE(proc.redoChain());
  EXPECT_EQ(proc.getInputMode(), Mode::Left);
}

TEST_F(StandaloneRecoveryTest, MissingPresetDoesNotBlockNewEditsAfterSessionRestore) {
  const auto id = proc.savePreset("Gone")["id"].toString();
  ASSERT_TRUE(id.isNotEmpty());
  juce::MemoryBlock state;
  proc.getStateInformation(state);
  ASSERT_TRUE(proc.deletePreset(id));
  proc.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
  enable();
  tick();
  EXPECT_FALSE(backup.exists());
  EXPECT_FALSE(proc.isPresetModified(id));  // no file to offer for Revert
  edit(0.7f);
  tick();
  ASSERT_TRUE(backup.existsAsFile());
  const auto first = bytes(backup);
  edit(0.8f);
  tick();
  EXPECT_NE(bytes(backup), first);
}

TEST_F(StandaloneRecoveryTest, OnlyConfirmationChangesTheRigAndUndoRestoresItWithoutPresetWrites) {
  const auto startup = root.getChildFile("TONE3000.settings");
  ASSERT_TRUE(startup.replaceWithText("existing startup state"));
  const auto id = proc.savePreset("Original")["id"].toString();
  ASSERT_TRUE(id.isNotEmpty());
  const auto preset = root.getChildFile("Presets/Original.t3kpreset");
  const auto before = bytes(preset);
  enable();
  proc.setStereoMode(true);
  edit(0.9f);
  tick();
  const auto originalBackup = bytes(backup);
  ASSERT_TRUE(proc.loadPreset(id));
  edit(0.1f);
  proc.setInputMode(TONE3000Processor::InputMode::Right);
  EXPECT_TRUE(recovery->confirmRestore().failed());
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  EXPECT_TRUE(when.isNotEmpty());
  recovery->cancelRestore();
  EXPECT_TRUE(recovery->confirmRestore().failed());
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  tick();  // do not replace the backup while confirmation is outstanding
  EXPECT_FALSE(proc.isStereoMode());
  EXPECT_NEAR(bass(), 0.1f, 1.e-6f);

  ASSERT_TRUE(recovery->confirmRestore().wasOk());
  EXPECT_TRUE(proc.isStereoMode());
  EXPECT_NEAR(bass(), 0.9f, 1.e-6f);
  EXPECT_EQ(proc.getInputMode(), TONE3000Processor::InputMode::Right);
  EXPECT_TRUE(proc.getChainState(-1)["preset"].isVoid());
  EXPECT_TRUE(recovery->confirmRestore().failed());
  ASSERT_TRUE(proc.undoChain());
  EXPECT_FALSE(proc.isStereoMode());
  EXPECT_NEAR(bass(), 0.1f, 1.e-6f);
  EXPECT_EQ(proc.getChainState(-1)["preset"]["id"].toString(), id);
  EXPECT_EQ(proc.getChainState(-1)["preset"]["name"].toString(), juce::String("Original"));
  EXPECT_TRUE(proc.isPresetModified(id));
  tick();
  EXPECT_EQ(bytes(backup), originalBackup);
  ASSERT_TRUE(proc.redoChain());
  EXPECT_TRUE(proc.getChainState(-1)["preset"].isVoid());
  EXPECT_NEAR(bass(), 0.9f, 1.e-6f);
  tick();
  EXPECT_EQ(bytes(backup), originalBackup);
  ASSERT_TRUE(proc.undoChain());
  edit(0.3f);  // an edit before the next checkpoint must be retained
  tick();
  EXPECT_NE(bytes(backup), originalBackup);
  EXPECT_EQ(bytes(preset), before);
  EXPECT_EQ(startup.loadFileAsString(), juce::String("existing startup state"));
}

TEST_F(StandaloneRecoveryTest, UndoRestoreRetainsTheOriginalSavedReference) {
  enable();
  edit(0.6f);
  tick();
  const auto previous = bytes(backup);
  edit(0.7f);
  const auto id = proc.savePreset("Clean")["id"].toString();
  ASSERT_TRUE(id.isNotEmpty());
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  ASSERT_TRUE(recovery->confirmRestore().wasOk());
  ASSERT_TRUE(PresetManager(root.getChildFile("Presets")).remove(id));
  ASSERT_TRUE(proc.undoChain());
  EXPECT_EQ(proc.getChainState(-1)["preset"]["id"].toString(), id);
  EXPECT_FALSE(proc.isPresetModified(id));
  tick();
  EXPECT_EQ(bytes(backup), previous);
  edit(0.8f);
  EXPECT_TRUE(proc.isPresetModified(id));  // retained reference, no file read
  tick();
  EXPECT_NE(bytes(backup), previous);
}

TEST_F(StandaloneRecoveryTest, DamagedOrTruncatedBackupCannotReplaceCurrentRig) {
  enable();
  proc.setStereoMode(true);
  tick();
  const auto saved = bytes(backup);
  ASSERT_GT(saved.getSize(), 16u);
  ASSERT_TRUE(proc.resetToDefault());
  edit(0.7f);
  for (const size_t length : {size_t(2), size_t(12), saved.getSize() - 1}) {
    ASSERT_TRUE(backup.replaceWithData(saved.getData(), length));
    EXPECT_TRUE(recovery->prepareRestore(when).failed());
    EXPECT_TRUE(recovery->confirmRestore().failed());
  }
  auto corrupt = saved;
  static_cast<char*>(corrupt.getData())[saved.getSize() - 1] ^= 1;
  ASSERT_TRUE(backup.replaceWithData(corrupt.getData(), corrupt.getSize()));
  EXPECT_TRUE(recovery->prepareRestore(when).failed());
  EXPECT_TRUE(recovery->confirmRestore().failed());
  EXPECT_FALSE(proc.isStereoMode());
  EXPECT_NEAR(bass(), 0.7f, 1.e-6f);
}

TEST_F(StandaloneRecoveryTest, FailedLoadPausesBackupUntilTheModelIsRepaired) {
  enable();
  edit(0.6f);
  tick();
  const auto saved = bytes(backup);
  const juce::TemporaryFile source(".wav");
  const auto block = makeIrBlockTree("cab", 11, 12);
  const auto id = proc.loadTone(block["toneJson"].toString().replace("https://test.invalid/cab.wav",
                                                                      juce::URL(source.getFile()).toString(false)));
  ASSERT_FALSE(id.empty());
  edit(0.9f);
  const auto start = juce::Time::getMillisecondCounter();
  do {
    tick();
    if (recovery->issue() == Issue::failedModel)
      break;
    juce::Thread::sleep(10);
  } while (juce::Time::getMillisecondCounter() - start < 5000);
  ASSERT_EQ(recovery->issue(), Issue::failedModel);
  EXPECT_EQ(bytes(backup), saved);
  ASSERT_TRUE(testFile("cab-ir-test.wav").copyFileTo(source.getFile()));
  ASSERT_TRUE(proc.retryModelLoad(id));
  ASSERT_TRUE(waitForChainLoaded(proc));
  tick();
  EXPECT_EQ(recovery->issue(), Issue::none);
  EXPECT_NE(bytes(backup), saved);
}

TEST_F(StandaloneRecoveryTest, MissingLocalModelBlocksRestoreAndPreservesLastGoodBackup) {
  const auto ir = root.getChildFile("cab.wav");
  ASSERT_TRUE(testFile("cab-ir-test.wav").copyFileTo(ir));
  auto block = makeIrBlockTree("cab", 11, 12);
  block.setProperty("toneJson", block["toneJson"].toString().replace("https://test.invalid/cab.wav",
                                                                   juce::URL(ir).toString(false)), nullptr);
  juce::ValueTree snapshot("ChainSnapshot"), left("ChainBlocks");
  left.appendChild(block, nullptr);
  snapshot.appendChild(left, nullptr);
  proc.restoreFromTree(snapshot);
  ASSERT_TRUE(waitForChainLoaded(proc));
  enable();
  // No faceplate or immediate revision change. An expression pedal may
  // still be moving when the next checkpoint falls.
  ASSERT_TRUE(proc.setBlockParam("cab", "mix", 0.6, true));
  tick();
  ASSERT_TRUE(backup.existsAsFile());
  const auto saved = bytes(backup);
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  ASSERT_TRUE(ir.deleteFile());
  edit(0.9f);
  EXPECT_TRUE(recovery->confirmRestore().failed());
  EXPECT_NEAR(bass(), 0.9f, 1.e-6f);
  tick();
  EXPECT_EQ(recovery->issue(), Issue::write);
  EXPECT_EQ(bytes(backup), saved);

  ASSERT_TRUE(testFile("cab-ir-test.wav").copyFileTo(ir));
  tick();  // retry the failed write without requiring another edit
  EXPECT_EQ(recovery->issue(), Issue::none);
  EXPECT_NE(bytes(backup), saved);
}

}  // namespace
