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
//   - Pitch Pedal learns only CCs and delivers the latest value per position
//     when the processor renders a nonempty audio block,
//   - preset prev/next virtual targets deliver coalesced step deltas,
//   - the tuner target delivers one toggle per stomp,
//   - recorder commands fire on presses and expose no clear target,
//   - program changes deliver their program number unmapped.
//
// The mapper defers learn and discrete actions to the message thread via
// AsyncUpdater, so these tests pump the dispatch loop (the test target
// builds with JUCE_MODAL_LOOPS_PERMITTED=1 for runDispatchLoopUntil).
#include "Processor.h"

#include <gtest/gtest.h>
#include <juce_events/juce_events.h>

#include <thread>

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

TEST(MidiMapperTest, PendingCaptureCannotFollowLearnToAnotherTargetOrSession) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  // Retarget before the previous capture's AsyncUpdater runs. Both targets
  // have the same learn mode, so checking the mode alone is insufficient.
  mapper.startLearn("block1Pedal");
  mapper.processMidi(ccEvent(11, 64));
  mapper.startLearn("block2Pedal");
  pumpMessages();
  EXPECT_EQ(mapper.getState()["learnTargetId"].toString(), "block2Pedal");
  EXPECT_EQ(mapper.toValueTree().getNumChildren(), 0);

  mapper.processMidi(ccEvent(12, 64));
  pumpMessages();
  const auto saved = mapper.toValueTree();
  ASSERT_EQ(saved.getNumChildren(), 1);
  EXPECT_EQ(saved.getChild(0).getProperty("targetId").toString(), "block2Pedal");
  EXPECT_EQ(static_cast<int>(saved.getChild(0).getProperty("number")), 12);

  mapper.startLearn("block2Pedal");
  mapper.processMidi(ccEvent(13, 64));
  mapper.restoreFromValueTree(saved);
  pumpMessages();
  EXPECT_EQ(static_cast<int>(mapper.toValueTree().getChild(0).getProperty("number")), 12);
  EXPECT_TRUE(mapper.getState()["learnTargetId"].toString().isEmpty());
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

TEST(MidiMapperTest, AcceptedSessionCancelsAnArmedOrUndeliveredLearn) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("gateEnabled", 46));
  juce::MemoryBlock saved;
  proc.getStateInformation(saved);

  for (bool captured : {false, true}) {
    SCOPED_TRACE(captured ? "waiting for delivery" : "waiting for CC");
    mapper.startLearn("gateEnabled");
    if (captured)
      mapper.processMidi(ccEvent(24, 127));
    ASSERT_TRUE(proc.trySetStateInformation(saved.getData(), saved.getSize()));
    mapper.processMidi(ccEvent(25, 127));
    pumpMessages();
    const auto state = mapper.getState();
    EXPECT_TRUE(state["learnTargetId"].toString().isEmpty());
    ASSERT_EQ(state["mappings"].size(), 1);
    EXPECT_EQ(static_cast<int>(state["mappings"][0]["number"]), 46);
  }

  mapper.startLearn("gateEnabled");
  mapper.processMidi(ccEvent(24, 127));
  EXPECT_FALSE(proc.trySetStateInformation(saved.getData(), saved.getSize() - 1));
  pumpMessages();
  const auto after = mapper.getState();
  ASSERT_EQ(after["mappings"].size(), 1);
  EXPECT_EQ(static_cast<int>(after["mappings"][0]["number"]), 24);
}

TEST(MidiMapperTest, SessionRestoreDropsCommandsForThePreviousRig) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  learn(proc, "block1Power", ccEvent(30, 127));
  learn(proc, "rightBlock2Power", ccEvent(31, 127));
  learn(proc, "stereoEnabled", ccEvent(32, 127));
  learn(proc, "presetNext", ccEvent(33, 127));
  const auto saved = mapper.toValueTree();

  int commands = 0;
  mapper.onBlockPowerToggle = [&](int, bool) { ++commands; };
  mapper.onStereoToggle = [&] { ++commands; };
  mapper.onPresetStep = [&](int) { ++commands; };
  const auto press = [&] {
    for (int cc = 30; cc <= 33; ++cc)
      mapper.processMidi(ccEvent(cc, 127));
  };

  press();
  mapper.restoreFromValueTree(saved);
  pumpMessages();
  EXPECT_EQ(commands, 0);
  press();
  pumpMessages();
  EXPECT_EQ(commands, 4);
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

TEST(MidiMapperTest, PitchPedalLearnsOnlyCcAndSweepsWithoutMapNotifications) {
  int notifications = 0;
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  mapper.setChannelFilter(2);
  mapper.startLearn("rightBlock3Pedal");
  mapper.processMidi(noteOnEvent(40, 2));
  mapper.processMidi(ccEvent(11, 64, 1));
  pumpMessages();
  EXPECT_EQ(mapper.getState()["learnTargetId"].toString(), "rightBlock3Pedal");

  mapper.processMidi(ccEvent(11, 64, 2));
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());  // the learn event never drives the pedal
  pumpMessages();
  EXPECT_TRUE(mapper.getState()["learnTargetId"].toString().isEmpty());
  mapper.onChanged = [&] { ++notifications; };
  for (const int value : {0, 64, 127, 1}) {
    mapper.processMidi(ccEvent(11, value, 2));
    const auto moves = mapper.takePitchPedalMoves();
    ASSERT_EQ(moves.size(), 1u);
    EXPECT_EQ(moves.front().blockIndex, 2);
    EXPECT_TRUE(moves.front().rightLane);
    EXPECT_FLOAT_EQ(moves.front().value, static_cast<float>(value) / 127.0f);
  }
  mapper.processMidi(juce::MidiBuffer{});
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());
  mapper.processMidi(ccEvent(11, 127, 1));
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());
  pumpMessages();
  EXPECT_EQ(notifications, 0);
}

TEST(MidiMapperTest, PitchPedalMovesWaitForRenderAndAreConsumedOnce) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("block64Pedal", 11));
  ASSERT_TRUE(mapper.setCcMapping("rightBlock1Pedal", 12));
  // A host can send MIDI in a callback with no audio to render.
  mapper.processMidi(ccEvent(11, 127));
  mapper.processMidi(ccEvent(12, 32));
  mapper.processMidi(ccEvent(11, 0));
  mapper.processMidi(juce::MidiBuffer{});
  const auto moves = mapper.takePitchPedalMoves();
  ASSERT_EQ(moves.size(), 2u);
  EXPECT_TRUE(moves[0].rightLane);
  EXPECT_FLOAT_EQ(moves[0].value, 32.0f / 127.0f);
  EXPECT_EQ(moves[1].blockIndex, 63);
  EXPECT_FLOAT_EQ(moves[1].value, 0.0f);
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());
}

TEST(MidiMapperTest, PitchPedalEditsDiscardOnlySupersededMoves) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("block1Pedal", 11));
  ASSERT_TRUE(mapper.setCcMapping("rightBlock1Pedal", 11));
  mapper.processMidi(ccEvent(11, 127));
  ASSERT_TRUE(mapper.removeMapping("block1Pedal"));
  const auto moves = mapper.takePitchPedalMoves();
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_TRUE(moves.front().rightLane);

  mapper.processMidi(ccEvent(11, 0));
  ASSERT_TRUE(mapper.setCcMapping("rightBlock1Pedal", 12));
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());
  mapper.processMidi(ccEvent(12, 127));
  mapper.restoreFromValueTree(mapper.toValueTree());
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());
}

TEST(MidiMapperTest, RestoredPitchPedalsKeepFinalMovesInEventOrder) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("block2Pedal", 11));
  ASSERT_TRUE(mapper.setCcMapping("rightBlock2Pedal", 12));
  auto saved = mapper.toValueTree();
  ASSERT_TRUE(mapper.removeMapping("block2Pedal"));
  mapper.restoreFromValueTree(saved);

  // Both positions could resolve to the same shared tail. The final left
  // move must follow the right one, although left was mapped first.
  auto sweep = ccEvent(11, 127);
  sweep.addEvent(juce::MidiMessage::controllerEvent(1, 12, 72), 1);
  sweep.addEvent(juce::MidiMessage::controllerEvent(1, 11, 0), 2);
  mapper.processMidi(sweep);
  const auto moves = mapper.takePitchPedalMoves();
  ASSERT_EQ(moves.size(), 2u);
  EXPECT_TRUE(moves[0].rightLane);
  EXPECT_FLOAT_EQ(moves[0].value, 72.0f / 127.0f);
  EXPECT_FALSE(moves[1].rightLane);
  EXPECT_FLOAT_EQ(moves[1].value, 0.0f);

  // A malformed session cannot turn an expression target into a note toggle.
  saved.getChild(0).setProperty("source", "note", nullptr);
  mapper.restoreFromValueTree(saved);
  EXPECT_EQ(mapper.toValueTree().getNumChildren(), 1);
  mapper.processMidi(noteOnEvent(11));
  EXPECT_TRUE(mapper.takePitchPedalMoves().empty());
}

TEST(MidiMapperTest, PitchPedalStorageCoversAllValidPositionsOnBothLanes) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  EXPECT_FALSE(mapper.setCcMapping("block0Pedal", 11));
  EXPECT_FALSE(mapper.setCcMapping("rightBlock65Pedal", 11));
  EXPECT_FALSE(mapper.setCcMapping("block1xPedal", 11));
  for (int position = 1; position <= 64; ++position) {
    ASSERT_TRUE(mapper.setCcMapping("block" + juce::String(position) + "Pedal", 11));
    ASSERT_TRUE(mapper.setCcMapping("rightBlock" + juce::String(position) + "Pedal", 11));
  }
  auto sweep = ccEvent(11, 0);
  sweep.addEvent(juce::MidiMessage::controllerEvent(1, 11, 127), 1);
  mapper.processMidi(sweep);
  const auto moves = mapper.takePitchPedalMoves();
  ASSERT_EQ(moves.size(), 128u);
  for (const auto& move : moves)
    EXPECT_FLOAT_EQ(move.value, 1.0f);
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

  // Live mode temporarily redirects relative footswitch actions only.
  int liveSteps = 0;
  int liveScene = -1;
  ASSERT_TRUE(proc.midiMapper.setCcMapping("sceneB", 31));
  proc.midiMapper.onLiveStep = [&](int delta, int scene) {
    liveSteps += delta;
    liveScene = scene;
    return true;
  };
  proc.midiMapper.onSceneRecall = [](int) { ADD_FAILURE() << "Scene went to the outgoing preset"; };
  proc.midiMapper.processMidi(ccEvent(27, 127));
  proc.midiMapper.processMidi(ccEvent(31, 127));
  proc.midiMapper.processMidi(ccEvent(27, 0));
  pumpMessages();
  EXPECT_EQ(liveSteps, -1);
  EXPECT_EQ(liveScene, 1);
  ASSERT_TRUE(proc.midiMapper.setCcMapping("sceneC", 32));
  proc.midiMapper.processMidi(ccEvent(32, 127));
  pumpMessages();
  EXPECT_EQ(liveSteps, -1);
  EXPECT_EQ(liveScene, 2);
  EXPECT_EQ(deltas.size(), 1u);
  proc.midiMapper.onLiveStep = {};
  proc.midiMapper.processMidi(ccEvent(26, 127));
  pumpMessages();
  ASSERT_EQ(deltas.size(), 2u);
  EXPECT_EQ(deltas.back(), 1);
  EXPECT_EQ(liveSteps, -1);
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

TEST(MidiMapperTest, ScenePressRecallIsDeferredFilteredAndLastPressWins) {
  TONE3000Processor proc;
  proc.parameters.getParameter("outputLevel")->setValueNotifyingHost(0.35f);
  ASSERT_TRUE(proc.storeScene(0, "Verse"));
  proc.parameters.getParameter("outputLevel")->setValueNotifyingHost(0.65f);
  ASSERT_TRUE(proc.storeScene(3, "Solo"));
  EXPECT_FALSE(proc.midiMapper.setCcMapping("sceneE", 31));
  EXPECT_FALSE(proc.midiMapper.setCcMapping("sceneAA", 31));
  ASSERT_TRUE(proc.midiMapper.setCcMapping("sceneA", 31));
  learn(proc, "sceneD", noteOnEvent(47));
  proc.midiMapper.setChannelFilter(2);
  proc.midiMapper.processMidi(ccEvent(31, 127, 1));
  pumpMessages();
  EXPECT_NEAR(paramValue(proc, "outputLevel"), 0.65f, 1e-5f);
  proc.midiMapper.processMidi(ccEvent(31, 127, 2));
  EXPECT_NEAR(paramValue(proc, "outputLevel"), 0.65f, 1e-5f);
  pumpMessages();
  EXPECT_NEAR(paramValue(proc, "outputLevel"), 0.35f, 1e-5f);
  proc.midiMapper.processMidi(noteOnEvent(47, 2));
  proc.midiMapper.processMidi(ccEvent(31, 0, 2));  // release
  pumpMessages();
  EXPECT_NEAR(paramValue(proc, "outputLevel"), 0.65f, 1e-5f);
  proc.parameters.getParameter("outputLevel")->setValueNotifyingHost(0.5f);
  proc.midiMapper.processMidi(ccEvent(31, 127, 2));
  proc.midiMapper.processMidi(noteOnEvent(47, 2));
  pumpMessages();
  EXPECT_NEAR(paramValue(proc, "outputLevel"), 0.65f, 1e-5f);
  proc.midiMapper.processMidi(ccEvent(31, 127, 2));
  proc.midiMapper.restoreFromValueTree({});
  pumpMessages();
  EXPECT_NEAR(paramValue(proc, "outputLevel"), 0.65f, 1e-5f);
}

TEST(MidiMapperTest, SceneAndProgramStayPairedAcrossOverlappingPedalPresses) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("sceneA", 31));
  ASSERT_TRUE(mapper.setCcMapping("sceneB", 32));
  const auto press = [&](int program, int number) {
    juce::MidiBuffer pedal;
    pedal.addEvent(juce::MidiMessage::programChange(1, program), 0);
    if (number >= 0)
      pedal.addEvent(juce::MidiMessage::controllerEvent(1, number, 127), 1);
    mapper.processMidi(pedal);
  };
  int current = -1;
  std::vector<std::pair<int, int>> recalls;
  mapper.onProgramChange = [&](int program) {
    current = program;
    if (program == 1)
      press(2, 32);  // the next buffer arrives while the first program loads
    return true;
  };
  mapper.onSceneRecall = [&](int index) { recalls.emplace_back(current, index); };
  press(1, 31);
  pumpMessages();
  ASSERT_EQ(recalls.size(), 1u);
  EXPECT_EQ(recalls.front(), std::make_pair(2, 1));
  press(3, 31);
  press(4, -1);
  pumpMessages();
  EXPECT_EQ(current, 4);
  EXPECT_EQ(recalls.size(), 1u);
  press(5, 32);
  mapper.restoreFromValueTree({});
  pumpMessages();
  EXPECT_EQ(current, 4);
  EXPECT_EQ(recalls.size(), 1u);
}

TEST(MidiMapperTest, RecorderCcRequiresAFreshPressAfterLearnAndTracksChannelsSeparately) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  int starts = 0;
  mapper.setRecorderCallbacks([&] { ++starts; }, {});
  learn(proc, "recorderStart", ccEvent(24, 127));
  mapper.processMidi(ccEvent(24, 100));  // still holding the pedal used for Learn
  mapper.processMidi(ccEvent(24, 63));
  mapper.processMidi(ccEvent(24, 0));
  pumpMessages();
  EXPECT_EQ(starts, 0);

  mapper.processMidi(ccEvent(24, 64));
  pumpMessages();
  EXPECT_EQ(starts, 1);
  mapper.processMidi(ccEvent(24, 127));
  mapper.processMidi(ccEvent(24, 0, 2));  // channel 1 is still held
  mapper.processMidi(ccEvent(24, 80));
  pumpMessages();
  EXPECT_EQ(starts, 1);
  mapper.processMidi(ccEvent(24, 127, 2));
  pumpMessages();
  EXPECT_EQ(starts, 2);
  mapper.processMidi(ccEvent(24, 0));
  mapper.processMidi(ccEvent(24, 127));
  pumpMessages();
  EXPECT_EQ(starts, 3);
}

TEST(MidiMapperTest, RestoredRecorderCommandsRunOnceInPressOrderOnTheMessageThread) {
  juce::MemoryBlock state;
  {
    TONE3000Processor proc;
    proc.midiMapper.setChannelFilter(3);
    ASSERT_TRUE(proc.midiMapper.setCcMapping("recorderStart", 25));
    proc.midiMapper.startLearn("recorderSave");
    proc.midiMapper.processMidi(noteOnEvent(50, 1));  // filtered during Learn
    proc.midiMapper.processMidi(noteOnEvent(51, 3));
    pumpMessages();
    proc.getStateInformation(state);
  }

  TONE3000Processor restored;
  restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
  auto& mapper = restored.midiMapper;
  std::vector<std::string> actions;
  const auto receive = [&](const char* command) {
    EXPECT_TRUE(juce::MessageManager::getInstance()->isThisTheMessageThread());
    actions.emplace_back(command);
  };
  mapper.setRecorderCallbacks([&] { receive("start"); }, [&] { receive("save"); });
  mapper.processMidi(ccEvent(25, 127, 1));
  mapper.processMidi(noteOnEvent(51, 1));
  juce::MidiBuffer releases;
  releases.addEvent(juce::MidiMessage::noteOff(3, 51), 0);
  releases.addEvent(juce::MidiMessage::noteOn(3, 51, static_cast<juce::uint8>(0)), 1);
  mapper.processMidi(releases);
  pumpMessages();
  EXPECT_TRUE(actions.empty());

  const auto press = ccEvent(25, 127, 3);
  const auto save = noteOnEvent(51, 3);
  std::thread audio([&] {
    mapper.processMidi(save);
    mapper.processMidi(save);
    mapper.processMidi(press);
  });
  audio.join();
  EXPECT_TRUE(actions.empty()) << "the audio callback must only enqueue requests";
  pumpMessages();
  EXPECT_EQ(actions, (std::vector<std::string>{"save", "start"}));

  actions.clear();
  mapper.processMidi(ccEvent(25, 0, 3));
  mapper.processMidi(press);
  mapper.processMidi(save);
  pumpMessages();
  EXPECT_EQ(actions, (std::vector<std::string>{"start", "save"}));
}

TEST(MidiMapperTest, RecorderRequestsCannotLeakAcrossEditorsOrProjectRestores) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  ASSERT_TRUE(mapper.setCcMapping("recorderStart", 25));
  const auto map = mapper.toValueTree();
  int starts = 0;
  mapper.setRecorderCallbacks([&] { ++starts; }, {});
  mapper.processMidi(ccEvent(25, 127));
  mapper.setRecorderCallbacks({}, {});
  mapper.processMidi(ccEvent(25, 0));
  mapper.processMidi(ccEvent(25, 127));
  mapper.setRecorderCallbacks([&] { ++starts; }, {});
  pumpMessages();
  EXPECT_EQ(starts, 0);

  mapper.processMidi(ccEvent(25, 0));
  mapper.processMidi(ccEvent(25, 127));
  mapper.startLearn("recorderStart");
  mapper.processMidi(noteOnEvent(50));
  mapper.restoreFromValueTree(map);
  pumpMessages();
  EXPECT_EQ(starts, 0);
  mapper.processMidi(ccEvent(25, 127));
  pumpMessages();
  EXPECT_EQ(starts, 1) << "restore discards pending Learn and resets held controls";
}

TEST(MidiMapperTest, InvalidRecorderMappingsCannotBecomeCommands) {
  TONE3000Processor proc;
  auto& mapper = proc.midiMapper;
  EXPECT_FALSE(mapper.setCcMapping("recorderClear", 12));
  EXPECT_FALSE(mapper.setCcMapping("recorderSave", 128));
  mapper.startLearn("recorderClear");
  EXPECT_TRUE(mapper.getState()["learnTargetId"].toString().isEmpty());

  juce::ValueTree tree("MidiMappings");
  const auto add = [&](const char* source, const juce::var& number) {
    juce::ValueTree child("Mapping");
    child.setProperty("targetId", "recorderSave", nullptr);
    child.setProperty("source", source, nullptr);
    child.setProperty("number", number, nullptr);
    tree.appendChild(child, nullptr);
  };
  add("bad", 10);
  add("note", -1);
  add("cc", 128);
  add("cc", "27x");
  add("cc", 27);
  add("note", 45);
  mapper.restoreFromValueTree(tree);
  const auto restored = mapper.toValueTree();
  ASSERT_EQ(restored.getNumChildren(), 1);
  EXPECT_EQ(static_cast<int>(restored.getChild(0).getProperty("number")), 27);
}

TEST(MidiMapperTest, ProgramChangeDeliversProgramNumber) {
  // Program changes need no mapping. Observe the delivery instead of loading
  // real presets (the processor's hook indexes the on-disk list; the
  // PresetManager tests pin that user presets lead that list).
  TONE3000Processor proc;
  std::vector<int> programs;
  proc.midiMapper.onProgramChange = [&programs](int program) {
    programs.push_back(program);
    return true;
  };

  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::programChange(1, 5), 0);
  proc.midiMapper.processMidi(midi);
  pumpMessages();

  ASSERT_EQ(programs.size(), 1u);
  EXPECT_EQ(programs[0], 5);

  std::vector<int> positions;
  int requested = -1;
  int directScene = -1;
  proc.midiMapper.onSceneRecall = [&](int scene) { directScene = scene; };
  proc.midiMapper.onLiveProgram = [&](int pc, int scene) {
    requested = scene;
    positions.push_back(pc);
    return true;
  };
  int steps = 0;
  proc.midiMapper.onLiveStep = [&](int delta, int) { steps += delta; return true; };
  ASSERT_TRUE(proc.midiMapper.setCcMapping("sceneC", 27));
  ASSERT_TRUE(proc.midiMapper.setCcMapping("presetNext", 26));
  auto burst = ccEvent(26, 127);
  burst.addEvent(juce::MidiMessage::programChange(1, 0), 1);
  burst.addEvent(juce::MidiMessage::programChange(1, 127), 2);
  burst.addEvent(juce::MidiMessage::controllerEvent(1, 27, 127), 3);
  proc.midiMapper.processMidi(burst);
  pumpMessages();
  EXPECT_EQ(positions, std::vector<int>{127});
  EXPECT_EQ(requested, 2);
  EXPECT_EQ(directScene, -1);
  EXPECT_EQ(programs.size(), 1u);
  EXPECT_EQ(steps, 0);

  proc.midiMapper.onLiveProgram = [](int, int) { return false; };
  proc.midiMapper.processMidi(midi);
  pumpMessages();
  EXPECT_EQ(programs.size(), 2u);
}

}  // namespace
