// MIDI mapping engine tests
//
// MidiMapper driven through the real processor (headless build), the way
// processBlock feeds it. These pin the mapping contracts that footswitch
// hardware depends on:
//
//   - learn captures a CC and the mapping round-trips through getState,
//   - setCcMapping assigns a typed CC without learn, validates its input,
//     and supersedes an armed learn on the same target,
//   - CC press detection: momentary switches (127 then 0) fire once per
//     stomp, and switches that only ever send low values still fire on
//     every press (the "works for notes but not CC" field report),
//   - note-ons always toggle,
//   - CC on a continuous parameter tracks absolutely,
//   - block-power targets deliver their position and lane (left / right),
//   - preset prev/next virtual targets deliver coalesced step deltas,
//   - the tuner target delivers one toggle per stomp,
//   - program changes deliver their program number unmapped.
//
// The mapper defers non-parameter work to the message thread via
// AsyncUpdater and Timer, so these tests pump the dispatch loop (the test target
// builds with JUCE_MODAL_LOOPS_PERMITTED=1 for runDispatchLoopUntil).
#include "chain_test_helpers.h"

#include <gtest/gtest.h>
#include <juce_events/juce_events.h>

#include <limits>

namespace {

// Deliver pending AsyncUpdater callbacks (learn commits, preset steps).
void pumpMessages(int ms = 20) {
  juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
}

juce::MidiBuffer ccEvent(int number, int value, int channel = 1) {
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::controllerEvent(channel, number, value), 0);
  return midi;
}

juce::MidiBuffer noteOnEvent(int note, int channel = 1) {
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(channel, note, (juce::uint8)100), 0);
  return midi;
}

// Arm learn for `targetId` and answer with the given event; the mapping
// exists once the async commit lands.
void learn(TONE3000Processor& proc, const juce::String& targetId, const juce::MidiBuffer& midi) {
  proc.midiMapper.startLearn(targetId);
  pumpMessages();
  proc.midiMapper.processMidi(midi);
  pumpMessages();
}

float paramValue(TONE3000Processor& proc, const char* id) {
  return proc.parameters.getRawParameterValue(id)->load();
}

TEST(MidiMapperTest, LearnCapturesCcAndRoundTripsThroughState) {
  TONE3000Processor proc;
  learn(proc, "gateEnabled", ccEvent(24, 0));

  const juce::var state = proc.midiMapper.getState();
  const auto* mappings = state["mappings"].getArray();
  ASSERT_NE(mappings, nullptr);
  ASSERT_EQ(mappings->size(), 1);
  EXPECT_EQ((*mappings)[0]["targetId"].toString(), "gateEnabled");
  EXPECT_EQ((*mappings)[0]["source"].toString(), "cc");
  EXPECT_EQ(static_cast<int>((*mappings)[0]["number"]), 24);
  EXPECT_TRUE(state["learnTargetId"].toString().isEmpty()) << "learn must disarm after capture";
}

TEST(MidiMapperTest, SetCcMappingAssignsWithoutLearn) {
  TONE3000Processor proc;
  ASSERT_TRUE(proc.midiMapper.setCcMapping("inputLevel", 11));

  const juce::var state = proc.midiMapper.getState();
  const auto* mappings = state["mappings"].getArray();
  ASSERT_NE(mappings, nullptr);
  ASSERT_EQ(mappings->size(), 1);
  EXPECT_EQ((*mappings)[0]["targetId"].toString(), "inputLevel");
  EXPECT_EQ((*mappings)[0]["source"].toString(), "cc");
  EXPECT_EQ(static_cast<int>((*mappings)[0]["number"]), 11);

  proc.midiMapper.processMidi(ccEvent(11, 127));
  EXPECT_NEAR(paramValue(proc, "inputLevel"),
              proc.parameters.getParameter("inputLevel")->convertFrom0to1(1.0f), 1e-4f);
}

TEST(MidiMapperTest, SetCcMappingValidatesAndSupersedesLearn) {
  TONE3000Processor proc;
  EXPECT_FALSE(proc.midiMapper.setCcMapping("inputLevel", 128));
  EXPECT_FALSE(proc.midiMapper.setCcMapping("inputLevel", -1));
  EXPECT_FALSE(proc.midiMapper.setCcMapping("noSuchTarget", 1));

  // Typing while the same target is listening replaces the learn: the map
  // holds the typed CC and the armed state clears.
  proc.midiMapper.startLearn("gateEnabled");
  pumpMessages();
  ASSERT_TRUE(proc.midiMapper.setCcMapping("gateEnabled", 24));
  pumpMessages();

  const juce::var state = proc.midiMapper.getState();
  EXPECT_TRUE(state["learnTargetId"].toString().isEmpty()) << "typed CC must disarm the learn";
  const float initial = paramValue(proc, "gateEnabled");
  proc.midiMapper.processMidi(ccEvent(24, 127));
  EXPECT_NE(paramValue(proc, "gateEnabled"), initial);
}

TEST(MidiMapperTest, LowValueOnlyCcFiresEveryPress) {
  // A footswitch programmed to send only low values (value 0 per press) must
  // toggle on every message; a plain "value ≥ 64" press gate drops all of
  // them, which is exactly the field report this pins down.
  TONE3000Processor proc;
  learn(proc, "gateEnabled", ccEvent(24, 0));

  const float initial = paramValue(proc, "gateEnabled");
  proc.midiMapper.processMidi(ccEvent(24, 0));
  EXPECT_NE(paramValue(proc, "gateEnabled"), initial) << "first low-value press dropped";
  proc.midiMapper.processMidi(ccEvent(24, 0));
  EXPECT_EQ(paramValue(proc, "gateEnabled"), initial) << "second low-value press dropped";
}

TEST(MidiMapperTest, MomentaryCcFiresOncePerStomp) {
  // A momentary switch sends 127 on press and 0 on release: the pair must
  // flip the target once, not twice, and the next stomp must fire again.
  TONE3000Processor proc;
  learn(proc, "gateEnabled", ccEvent(25, 127));

  const float initial = paramValue(proc, "gateEnabled");
  proc.midiMapper.processMidi(ccEvent(25, 127));
  const float afterPress = paramValue(proc, "gateEnabled");
  EXPECT_NE(afterPress, initial);
  proc.midiMapper.processMidi(ccEvent(25, 0));
  EXPECT_EQ(paramValue(proc, "gateEnabled"), afterPress) << "release must not re-toggle";

  proc.midiMapper.processMidi(ccEvent(25, 127));
  EXPECT_EQ(paramValue(proc, "gateEnabled"), initial);
  proc.midiMapper.processMidi(ccEvent(25, 0));
  EXPECT_EQ(paramValue(proc, "gateEnabled"), initial);
}

TEST(MidiMapperTest, NoteOnAlwaysToggles) {
  TONE3000Processor proc;
  learn(proc, "gateEnabled", noteOnEvent(40));

  const float initial = paramValue(proc, "gateEnabled");
  proc.midiMapper.processMidi(noteOnEvent(40));
  EXPECT_NE(paramValue(proc, "gateEnabled"), initial);
  proc.midiMapper.processMidi(noteOnEvent(40));
  EXPECT_EQ(paramValue(proc, "gateEnabled"), initial);
}

TEST(MidiMapperTest, CcOnContinuousParameterIsAbsolute) {
  TONE3000Processor proc;
  learn(proc, "inputLevel", ccEvent(11, 64));

  proc.midiMapper.processMidi(ccEvent(11, 127));
  EXPECT_NEAR(paramValue(proc, "inputLevel"),
              proc.parameters.getParameter("inputLevel")->convertFrom0to1(1.0f), 1e-4f);
  proc.midiMapper.processMidi(ccEvent(11, 0));
  EXPECT_NEAR(paramValue(proc, "inputLevel"),
              proc.parameters.getParameter("inputLevel")->convertFrom0to1(0.0f), 1e-4f);
}

TEST(MidiMapperTest, OneCcDrivesIndependentRangesAndDirections) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  mapper.setChannelFilter(2);
  ASSERT_TRUE(mapper.setCcMapping("inputLevel", 11));
  ASSERT_TRUE(mapper.setCcMapping("toneBass", 11));
  ASSERT_TRUE(mapper.setCcOptions("inputLevel", 0.1f, 0.7f, false, false));
  ASSERT_TRUE(mapper.setCcOptions("toneBass", 0.2f, 0.9f, true, false));
  const float before = paramValue(proc, "inputLevel");
  mapper.processMidi(ccEvent(11, 127, 1));
  EXPECT_FLOAT_EQ(paramValue(proc, "inputLevel"), before);

  for (int value : {0, 64, 127}) {
    mapper.processMidi(ccEvent(11, value, 2));
    const float pedal = static_cast<float>(value) / 127.0f;
    EXPECT_NEAR(paramValue(proc, "inputLevel"), 0.1f + 0.6f * pedal, 1.0e-4f);
    // The target's own range is 0..10. Expression operates in normalized space.
    EXPECT_NEAR(paramValue(proc, "toneBass"), 9.0f - 7.0f * pedal, 0.01f);
  }
}

TEST(MidiMapperTest, SoftTakeoverWaitsForCrossingAndRearmsOnExternalChanges) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  auto* parameter = proc.parameters.getParameter("inputLevel");
  parameter->setValueNotifyingHost(0.5f);
  ASSERT_TRUE(mapper.setCcMapping("inputLevel", 11));
  ASSERT_TRUE(mapper.setCcOptions("inputLevel", 0.2f, 0.8f, true, true));

  mapper.processMidi(ccEvent(11, 0));
  mapper.processMidi(ccEvent(11, 45));
  EXPECT_NEAR(parameter->getValue(), 0.5f, 1.0e-4f);
  mapper.processMidi(ccEvent(11, 85));  // crosses 63.5 in one physical step
  EXPECT_NEAR(parameter->getValue(), 0.8f - 0.6f * 85.0f / 127.0f, 1.0e-4f);
  mapper.processMidi(ccEvent(11, 127));
  EXPECT_NEAR(parameter->getValue(), 0.2f, 1.0e-4f);

  // An external edit outside the range can still be picked up at the end stop.
  parameter->setValueNotifyingHost(0.95f);
  mapper.processMidi(ccEvent(11, 15));
  EXPECT_NEAR(parameter->getValue(), 0.95f, 1.0e-4f);
  mapper.processMidi(ccEvent(11, 0));
  EXPECT_NEAR(parameter->getValue(), 0.8f, 1.0e-4f);

  mapper.resetTakeover();  // even a new rig with the exact same value must re-arm
  mapper.processMidi(ccEvent(11, 127));
  EXPECT_NEAR(parameter->getValue(), 0.8f, 1.0e-4f);
  mapper.processMidi(ccEvent(11, 0));
  mapper.processMidi(ccEvent(11, 127));
  EXPECT_NEAR(parameter->getValue(), 0.2f, 1.0e-4f);
}

TEST(MidiMapperTest, OnlyContinuousCcAssignmentsAcceptValidOptions) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  for (const auto* bad : {"block0Mix", "block65Input", "rightBlock-2Output", "blockInput", "block1Gain",
                          "block1Output2", "rightblock1Mix", "block1MixPower", "block010Output"})
    EXPECT_FALSE(mapper.setCcMapping(bad, 1)) << bad;
  EXPECT_TRUE(mapper.setCcMapping("rightBlock64Output", 127));
  EXPECT_FALSE(mapper.setCcOptions("inputLevel", 0, 1, false, false));
  for (const auto* toggle : {"gateEnabled", "block1Power", "stereoEnabled", "presetNext", "tuner"}) {
    ASSERT_TRUE(mapper.setCcMapping(toggle, 9));
    EXPECT_FALSE(mapper.setCcOptions(toggle, 0, 1, false, true));
  }
  learn(proc, "block1Mix", noteOnEvent(50));
  EXPECT_FALSE(mapper.setCcOptions("block1Mix", 0, 1, true, false));
  ASSERT_TRUE(mapper.setCcMapping("inputLevel", 4));
  ASSERT_TRUE(mapper.setCcOptions("inputLevel", 0.2f, 0.8f, false, false));
  for (float lo : {-0.1f, 0.9f, 1.1f, std::numeric_limits<float>::quiet_NaN()})
    EXPECT_FALSE(mapper.setCcOptions("inputLevel", lo, 0.9f, false, false));
  EXPECT_FALSE(mapper.setCcOptions("inputLevel", 0.0f, 1.01f, true, false));
  mapper.processMidi(ccEvent(4, 127));
  EXPECT_NEAR(paramValue(proc, "inputLevel"), 0.8f, 1.0e-4f);
}

TEST(MidiMapperTest, OptionsFollowTheTargetThroughRelearnAndSessionRestore) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("rightBlock3Mix", 11));
  ASSERT_TRUE(mapper.setCcOptions("rightBlock3Mix", 0.3f, 0.9f, true, true));
  ASSERT_TRUE(mapper.setCcMapping("rightBlock3Mix", 12));
  learn(proc, "rightBlock3Mix", ccEvent(13, 30));
  juce::MemoryBlock bytes;
  proc.getStateInformation(bytes);

  TONE3000Processor restored;
  restored.setStateInformation(bytes.getData(), static_cast<int>(bytes.getSize()));
  const auto state = restored.midiMapper.getState();
  const auto* list = state["mappings"].getArray();
  ASSERT_NE(list, nullptr);
  ASSERT_EQ(list->size(), 1);
  const auto& item = (*list)[0];
  EXPECT_EQ(item["targetId"].toString(), "rightBlock3Mix");
  EXPECT_EQ(static_cast<int>(item["number"]), 13);
  EXPECT_FLOAT_EQ(static_cast<float>(item["minimum"]), 0.3f);
  EXPECT_FLOAT_EQ(static_cast<float>(item["maximum"]), 0.9f);
  EXPECT_TRUE(static_cast<bool>(item["reverse"]));
  EXPECT_TRUE(static_cast<bool>(item["pickup"]));
}

TEST(MidiMapperTest, LegacyAndInvalidRangesDefaultToFullTravelAndRestoreCancelsPendingLearn) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  juce::ValueTree legacy("MidiMappings");
  juce::ValueTree input("Mapping");
  input.setProperty("targetId", "inputLevel", nullptr);
  input.setProperty("source", "cc", nullptr);
  input.setProperty("number", 19, nullptr);
  legacy.appendChild(input, nullptr);
  mapper.startLearn("gateEnabled");
  mapper.processMidi(ccEvent(7, 127));  // captured, not committed
  mapper.restoreFromValueTree(legacy);
  pumpMessages();
  ASSERT_EQ(mapper.toValueTree().getNumChildren(), 1);
  mapper.processMidi(ccEvent(19, 127));
  EXPECT_NEAR(paramValue(proc, "inputLevel"), 1.0f, 1.0e-4f);

  input.setProperty("minimum", 0.8, nullptr);
  input.setProperty("maximum", 0.1, nullptr);
  input.setProperty("reverse", true, nullptr);
  mapper.restoreFromValueTree(legacy);
  mapper.processMidi(ccEvent(19, 0));
  EXPECT_NEAR(paramValue(proc, "inputLevel"), 0.0f, 1.0e-4f);
}

TEST(MidiMapperTest, BlockControlsFollowTheSignalPathAndUndoTogether) {
  ChainTestProcessor proc;
  seedStereoChains(proc, {"head", "left", "tail"}, {"right"});
  ASSERT_TRUE(waitForChainLoaded(proc));
  ASSERT_TRUE(proc.setChainBranch("left", "head"));
  ASSERT_TRUE(proc.setChainMerge("left", "left"));

  auto& mapper = proc.midiMapper;
  for (const auto* id : {"block1Input", "block2Mix", "block3Output", "rightBlock1Mix",
                         "rightBlock2Output", "rightBlock3Input", "block4Mix"})
    ASSERT_TRUE(mapper.setCcMapping(id, 11));
  ASSERT_TRUE(mapper.setCcOptions("rightBlock2Output", 0.25f, 0.75f, true, false));
  mapper.processMidi(ccEvent(11, 0));
  pumpMessages(70);
  const auto after = proc.getChainState(-1);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chainHead"][0]["params"]["inputGain"]), 0.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chainHead"][0]["params"]["mix"]), 0.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chain"][0]["params"]["mix"]), 0.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chain"][0]["params"]["outputGain"]), 0.5f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chainRight"][0]["params"]["outputGain"]), 0.75f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chainRight"][0]["params"]["mix"]), 1.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chainTail"][0]["params"]["inputGain"]), 0.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(after["chainTail"][0]["params"]["outputGain"]), 0.0f);

  mapper.processMidi(ccEvent(11, 127));  // pending on the old rig
  ASSERT_TRUE(proc.undoChain());
  pumpMessages(60);
  const auto undone = proc.getChainState(-1);
  EXPECT_FLOAT_EQ(static_cast<float>(undone["chainHead"][0]["params"]["inputGain"]), 0.5f);
  EXPECT_FLOAT_EQ(static_cast<float>(undone["chain"][0]["params"]["mix"]), 1.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(undone["chainRight"][0]["params"]["outputGain"]), 0.5f);
  EXPECT_FLOAT_EQ(static_cast<float>(undone["chainTail"][0]["params"]["outputGain"]), 0.5f);

  proc.setStereoMode(false);
  mapper.processMidi(ccEvent(11, 0));
  pumpMessages(60);
  const auto mono = proc.getChainState(-1);
  EXPECT_FLOAT_EQ(static_cast<float>(mono["chain"][0]["params"]["mix"]), 0.0f);
  EXPECT_FLOAT_EQ(static_cast<float>(mono["chainHead"][0]["params"]["mix"]), 1.0f);
  proc.setStereoMode(true);
  const auto stereo = proc.getChainState(-1);
  EXPECT_FLOAT_EQ(static_cast<float>(stereo["chainRight"][0]["params"]["outputGain"]), 0.5f);
}

TEST(MidiMapperTest, BlockPickupKeepsTheWholeSweepButWritesOnceAndDropsStaleEvents) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("block2Mix", 7));
  ASSERT_TRUE(mapper.setCcOptions("block2Mix", 0, 1, false, true));
  float current = 0.5f;
  bool present = true;
  int reads = 0, writes = 0;
  mapper.readBlockParam = [&](int index, bool right, const char* name) -> std::optional<float> {
    EXPECT_EQ(index, 1);
    EXPECT_FALSE(right);
    EXPECT_STREQ(name, "mix");
    ++reads;
    if (!present) return std::nullopt;
    return current;
  };
  mapper.onBlockParam = [&](int, bool, const char*, float value) {
    EXPECT_TRUE(mapper.isBlockEditCurrent());
    current = value;
    ++writes;
  };

  for (int value : {2, 12, 72, 15})
    mapper.processMidi(ccEvent(7, value));
  EXPECT_EQ(reads, 0);
  EXPECT_EQ(writes, 0);
  pumpMessages(70);
  EXPECT_EQ(reads, 1);
  EXPECT_EQ(writes, 1);
  EXPECT_NEAR(current, 15.0f / 127.0f, 1.0e-6f);
  mapper.processMidi(ccEvent(7, 15));
  pumpMessages(50);
  EXPECT_EQ(writes, 1);  // duplicate controller value

  mapper.processMidi(ccEvent(7, 0));
  mapper.resetTakeover();
  pumpMessages(50);
  mapper.processMidi(ccEvent(7, 127));
  pumpMessages(50);
  EXPECT_EQ(writes, 1);
  mapper.processMidi(ccEvent(7, 0));
  pumpMessages(50);
  EXPECT_EQ(writes, 2);
  present = false;
  mapper.processMidi(ccEvent(7, 120));
  pumpMessages(50);
  present = true;
  mapper.processMidi(ccEvent(7, 115));
  pumpMessages(50);
  EXPECT_EQ(writes, 2);  // absent slot cleared its latch
  mapper.processMidi(ccEvent(7, 0));
  mapper.processMidi(ccEvent(7, 127));
  EXPECT_TRUE(mapper.removeMapping("block2Mix"));
  pumpMessages(50);
  EXPECT_EQ(writes, 2);
}

TEST(MidiMapperTest, NoteOnBlockControlPreservesToggleParity) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  learn(proc, "rightBlock1Input", noteOnEvent(41));
  float current = 0.3f;
  mapper.readBlockParam = [&](int, bool, const char*) { return std::optional<float>(current); };
  mapper.onBlockParam = [&](int, bool, const char*, float value) { current = value; };
  mapper.processMidi(noteOnEvent(41));
  mapper.processMidi(noteOnEvent(41));
  pumpMessages(50);
  EXPECT_FLOAT_EQ(current, 0.3f);
  mapper.processMidi(noteOnEvent(41));
  pumpMessages(50);
  EXPECT_FLOAT_EQ(current, 1.0f);
  mapper.processMidi(noteOnEvent(41));
  pumpMessages(50);
  EXPECT_FLOAT_EQ(current, 0.0f);
}

TEST(MidiMapperTest, BlockPowerTargetsRouteToTheirLane) {
  // "blockNPower" is the Left lane, "rightBlockNPower" the Right lane;
  // deliveries must carry both the position and the lane.
  TONE3000Processor proc;
  learn(proc, "block1Power", ccEvent(30, 127));
  learn(proc, "rightBlock2Power", ccEvent(31, 127));

  std::vector<std::pair<int, bool>> toggles;
  proc.midiMapper.onBlockPowerToggle = [&toggles](int index, bool right) {
    toggles.emplace_back(index, right);
  };

  proc.midiMapper.processMidi(ccEvent(30, 127));
  proc.midiMapper.processMidi(ccEvent(31, 127));
  pumpMessages();

  ASSERT_EQ(toggles.size(), 2u);
  EXPECT_EQ(toggles[0], std::make_pair(0, false));
  EXPECT_EQ(toggles[1], std::make_pair(1, true));
}

TEST(MidiMapperTest, PresetStepTargetsDeliverCoalescedDeltas) {
  TONE3000Processor proc;
  learn(proc, "presetNext", ccEvent(26, 127));
  learn(proc, "presetPrevious", ccEvent(27, 127));

  // Observe the mapper's delivery instead of loading real presets (the
  // processor's own hook walks the on-disk preset list).
  std::vector<int> deltas;
  proc.midiMapper.onPresetStep = [&deltas](int delta) { deltas.push_back(delta); };

  // One next stomp (momentary pair) → one +1.
  proc.midiMapper.processMidi(ccEvent(26, 127));
  proc.midiMapper.processMidi(ccEvent(26, 0));
  pumpMessages();
  ASSERT_EQ(deltas.size(), 1u);
  EXPECT_EQ(deltas[0], 1);

  // One previous stomp → one -1.
  proc.midiMapper.processMidi(ccEvent(27, 127));
  pumpMessages();
  ASSERT_EQ(deltas.size(), 2u);
  EXPECT_EQ(deltas[1], -1);

  // Two rapid next presses before the async hop coalesce into one +2,
  // landing two presets ahead, same as delivering them separately.
  deltas.clear();
  proc.midiMapper.processMidi(ccEvent(26, 127));
  proc.midiMapper.processMidi(ccEvent(26, 127));
  pumpMessages();
  ASSERT_EQ(deltas.size(), 1u);
  EXPECT_EQ(deltas[0], 2);
}

TEST(MidiMapperTest, TunerTargetTogglesOncePerStomp) {
  TONE3000Processor proc;
  learn(proc, "tuner", ccEvent(28, 127));

  int toggles = 0;
  proc.midiMapper.onTunerToggle = [&toggles] { ++toggles; };

  proc.midiMapper.processMidi(ccEvent(28, 127));
  proc.midiMapper.processMidi(ccEvent(28, 0));
  pumpMessages();
  EXPECT_EQ(toggles, 1);

  // Two presses before the async hop cancel out.
  proc.midiMapper.processMidi(ccEvent(28, 127));
  proc.midiMapper.processMidi(ccEvent(28, 127));
  pumpMessages();
  EXPECT_EQ(toggles, 1);

  // The mapping survives a state round trip.
  TONE3000Processor restored;
  restored.midiMapper.restoreFromValueTree(proc.midiMapper.toValueTree());
  const juce::var state = restored.midiMapper.getState();
  const auto* mappings = state["mappings"].getArray();
  ASSERT_NE(mappings, nullptr);
  ASSERT_EQ(mappings->size(), 1);
  EXPECT_EQ((*mappings)[0]["targetId"].toString(), "tuner");
}

TEST(MidiMapperTest, ProgramChangeDeliversProgramNumber) {
  // Program changes need no mapping. Observe the delivery instead of loading
  // real presets (the processor's hook indexes the on-disk list; the
  // PresetManager tests pin that user presets lead that list).
  TONE3000Processor proc;
  std::vector<int> programs;
  proc.midiMapper.onProgramChange = [&programs](int program) { programs.push_back(program); };

  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::programChange(1, 5), 0);
  proc.midiMapper.processMidi(midi);
  pumpMessages();

  ASSERT_EQ(programs.size(), 1u);
  EXPECT_EQ(programs[0], 5);
}

}  // namespace
