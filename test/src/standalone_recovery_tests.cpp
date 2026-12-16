#include "StandaloneRecovery.h"
#include "chain_test_helpers.h"

namespace {

using t3k::ui::UiPrefs;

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
  juce::File backup = root.getChildFile("standalone-recovery.bin");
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
  EXPECT_TRUE(recovery->prepareRestore(when).failed());
  prefs.setBool(UiPrefs::kAdvancedTools, true);
  prefs.setBool(StandaloneRecovery::kAutoBackup, false);
  edit(0.6f);
  tick();
  EXPECT_EQ(bytes(backup), saved);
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
  edit(0.8f);
  tick();
  EXPECT_NE(bytes(backup), original);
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
  EXPECT_EQ(bytes(preset), before);
  EXPECT_EQ(startup.loadFileAsString(), juce::String("existing startup state"));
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
  edit(0.6f);
  tick();
  const auto saved = bytes(backup);
  ASSERT_TRUE(recovery->prepareRestore(when).wasOk());
  ASSERT_TRUE(ir.deleteFile());
  edit(0.9f);
  EXPECT_TRUE(recovery->confirmRestore().failed());
  EXPECT_NEAR(bass(), 0.9f, 1.e-6f);
  tick();
  EXPECT_TRUE(recovery->lastWriteFailed());
  EXPECT_EQ(bytes(backup), saved);

  ASSERT_TRUE(testFile("cab-ir-test.wav").copyFileTo(ir));
  tick();  // retry the failed write without requiring another edit
  EXPECT_FALSE(recovery->lastWriteFailed());
  EXPECT_NE(bytes(backup), saved);
}

}  // namespace
