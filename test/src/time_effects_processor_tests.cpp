#include "Processor.h"

#include <gtest/gtest.h>

namespace {

void set(TONE3000Processor& proc, const char* id, float value) {
  auto* p = proc.parameters.getParameter(id);
  ASSERT_NE(p, nullptr) << id;
  p->setValueNotifyingHost(p->convertTo0to1(value));
}

float value(TONE3000Processor& proc, const char* id) {
  return proc.parameters.getRawParameterValue(id)->load();
}

TEST(TimeEffectsProcessorTest, DelayShiftsTheDryPulseByExactlyTheRequestedHostSamples) {
  for (const int rate : {44100, 48000, 96000}) {
    for (const int channels : {1, 2}) {
      SCOPED_TRACE(rate);
      SCOPED_TRACE(channels);
      const auto render = [&](bool wet) {
        TONE3000Processor proc;
        constexpr int block = 127;
        proc.setPlayConfigDetails(channels, channels, rate, block);
        proc.prepareToPlay(rate, block);
        const auto latency = proc.getLatencySamples();
        EXPECT_EQ(value(proc, "flangerEnabled"), 0);
        EXPECT_EQ(value(proc, "delayEnabled"), 0);
        EXPECT_DOUBLE_EQ(proc.getTailLengthSeconds(), 2.0);
        set(proc, "gateEnabled", 0);
        if (wet) {
          set(proc, "delayTime", 100.0f);
          set(proc, "delayFeedback", 0.0f);
          set(proc, "delayMix", 1.0f);
          set(proc, "delayEnabled", 1.0f);
          EXPECT_NEAR(proc.getTailLengthSeconds(), 2.1, 1.0e-5);
        }

        juce::AudioBuffer<float> buffer(channels, block);
        juce::MidiBuffer midi;
        std::vector<float> output;
        for (int offset = -32 * block; offset < rate / 5; offset += block) {
          buffer.clear();
          // A single host sample can fall between decimation phases at 96 kHz.
          // A raised cosine spans both phases with its peak at sample 16.
          if (offset == 0) {
            for (int i = 0; i <= 32; ++i) {
              const auto pulse = 0.25f * (1 - std::cos(i * juce::MathConstants<float>::pi / 16));
              for (int ch = 0; ch < channels; ++ch) buffer.setSample(ch, i, pulse);
            }
          }
          proc.processBlock(buffer, midi);
          if (offset >= 0)
            output.insert(output.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + block);
        }
        EXPECT_EQ(proc.getLatencySamples(), latency);
        return output;
      };

      const auto dry = render(false);
      const auto wet = render(true);
      ASSERT_EQ(wet.size(), dry.size());
      ASSERT_GT(*std::max_element(dry.begin(), dry.end()), 0.1f);
      const size_t lag = static_cast<size_t>(rate / 10);
      float worstError = 0;
      for (size_t i = 0; i < wet.size(); ++i)
        worstError = std::max(worstError, std::abs(wet[i] - (i < lag ? 0.0f : dry[i - lag])));
      EXPECT_LT(worstError, 1.0e-6f);
    }
  }
}

TEST(TimeEffectsProcessorTest, TransportResetBypassAndMutedTuningLeaveNoDelayedNote) {
  enum class Interrupt { reset, bypass, tune };
  for (auto action : {Interrupt::reset, Interrupt::bypass, Interrupt::tune}) {
    const bool tuning = action == Interrupt::tune;
    SCOPED_TRACE(static_cast<int>(action));
    TONE3000Processor proc;
    proc.setPlayConfigDetails(2, 2, 48000, 64);
    set(proc, "gateEnabled", 0);
    set(proc, "delayTime", 100);
    set(proc, "delayMix", 1);
    set(proc, "delayEnabled", 1);
    proc.prepareToPlay(48000, 64);
    proc.setTunerEnabled(tuning);
    proc.setTunerMuted(tuning);

    juce::AudioBuffer<float> audio(2, 64);
    juce::MidiBuffer midi;
    for (int i = -32; i < 100; ++i) {
      if (i == 16) {
        if (tuning)
          proc.setTunerEnabled(false);
        else if (action == Interrupt::bypass)
          proc.processBlockBypassed(audio, midi);
        else
          proc.reset();
      }
      audio.clear();
      if (i == 0) {
        audio.setSample(0, 0, 0.5f);
        audio.setSample(1, 0, 0.5f);
      }
      proc.processBlock(audio, midi);
      if (i >= 74)
        EXPECT_LT(audio.getMagnitude(0, 64), 0.001f);
    }
  }
}

TEST(TimeEffectsProcessorTest, AutoAlignCannotRecordTheSweepOrTheMutedAnalysisInterval) {
  TONE3000Processor proc;
  proc.setPlayConfigDetails(2, 2, 48000, 256);
  proc.setStereoMode(true);
  set(proc, "gateEnabled", 0);
  set(proc, "delayTime", 750);
  set(proc, "delayMix", 1);
  set(proc, "delayEnabled", 1);
  proc.prepareToPlay(48000, 256);
  juce::AudioBuffer<float> audio(2, 256);
  juce::MidiBuffer midi;
  proc.startAutoOffset();
  for (int i = 0; i < 300; ++i) {
    audio.clear();
    // At 533 ms capture has ended but the UI has not analysed the sweep.
    if (i == 100)
      for (int c = 0; c < 2; ++c) audio.setSample(c, 0, 0.5f);
    if (i == 120)
      ASSERT_NE(proc.pollAutoOffset()["state"].toString(), "listening");
    proc.processBlock(audio, midi);
    if (i > 130)
      EXPECT_LT(audio.getMagnitude(0, 256), 0.001f);
  }
}

TEST(TimeEffectsProcessorTest, UnmutingAfterOneLargeCallbackCannotReplayATuningNote) {
  constexpr int block = 2048;
  TONE3000Processor proc;
  proc.setPlayConfigDetails(2, 2, 48000, block);
  set(proc, "gateEnabled", 0);
  set(proc, "delayEnabled", 1);
  set(proc, "delayTime", 100);
  set(proc, "delayMix", 1);
  proc.prepareToPlay(48000, block);
  juce::AudioBuffer<float> audio(2, block);
  juce::MidiBuffer midi;
  audio.clear();
  proc.processBlock(audio, midi);

  // The 20 ms fade ends at frame 960. Release mute before the next callback.
  proc.setTunerEnabled(true);
  proc.setTunerMuted(true);
  audio.clear();
  for (int c = 0; c < 2; ++c)
    audio.setSample(c, 1300, 0.5f);
  proc.processBlock(audio, midi);
  proc.setTunerEnabled(false);
  // Only the fresh note should return, 4800 frames after release.
  for (int i = 0; i < 3; ++i) {
    audio.clear();
    if (i == 0)
      for (int c = 0; c < 2; ++c)
        audio.setSample(c, 0, 0.5f);
    proc.processBlock(audio, midi);
    if (i == 2)
      EXPECT_GT(audio.getMagnitude(0, block), 0.2f);
    else
      EXPECT_LT(audio.getMagnitude(0, block), 0.001f);
  }
}

TEST(TimeEffectsProcessorTest, CancellingACapturedProbeCannotExposeADryBlock) {
  constexpr int block = 256;
  TONE3000Processor proc;
  proc.setPlayConfigDetails(2, 2, 48000, block);
  proc.setStereoMode(true);
  set(proc, "gateEnabled", 0);
  set(proc, "delayEnabled", 1);
  set(proc, "delayTime", 100);
  set(proc, "delayMix", 1);
  proc.prepareToPlay(48000, block);
  juce::AudioBuffer<float> audio(2, block);
  juce::MidiBuffer midi;
  proc.startAutoOffset();
  for (int i = 0; i < 100; ++i) {
    audio.clear();
    proc.processBlock(audio, midi);
  }

  // Losing stereo cancels alignment inside the next callback. The first
  // audible block must have passed through the fully wet delay.
  proc.setStereoMode(false);
  audio.clear();
  for (int c = 0; c < 2; ++c)
    audio.setSample(c, 200, 0.5f);
  proc.processBlock(audio, midi);
  EXPECT_LT(audio.getMagnitude(0, block), 0.001f);

  for (int i = 0; i < 20; ++i) {
    audio.clear();
    if (i == 0)
      for (int c = 0; c < 2; ++c)
        audio.setSample(c, 200, 0.5f);
    proc.processBlock(audio, midi);
    if (i == 19)
      EXPECT_GT(audio.getMagnitude(0, block), 0.2f);
    else
      EXPECT_LT(audio.getMagnitude(0, block), 0.001f);
  }
}

TEST(TimeEffectsProcessorTest, CcChangesFeedbackAndPowersTheDelay) {
  TONE3000Processor proc;
  proc.setPlayConfigDetails(2, 2, 48000, 64);
  proc.prepareToPlay(48000, 64);
  ASSERT_TRUE(proc.midiMapper.setCcMapping("delayEnabled", 72));
  ASSERT_TRUE(proc.midiMapper.setCcMapping("flangerFeedback", 73));
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 72, 127), 0);
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 73, 0), 0);
  juce::AudioBuffer<float> buffer(2, 64);
  buffer.clear();
  proc.processBlock(buffer, midi);
  EXPECT_EQ(value(proc, "delayEnabled"), 1);
  EXPECT_NEAR(value(proc, "flangerFeedback"), -0.9f, 0.0001f);
  EXPECT_EQ(value(proc, "flangerEnabled"), 0);
}

TEST(TimeEffectsProcessorTest, PresetsAndHostStateRestoreTheRackAndOlderStateIsDry) {
  const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("t3k-time-effects-" + juce::Uuid().toString());
  ASSERT_TRUE(dir.createDirectory().wasOk());
  juce::MemoryBlock state;
  {
    TONE3000Processor proc;
    proc.setPresetStoreForTesting(dir);
    set(proc, "flangerEnabled", 1);
    set(proc, "flangerRate", 1.2f);
    set(proc, "flangerDepth", 0.75f);
    set(proc, "flangerFeedback", -0.6f);
    set(proc, "flangerMix", 0.4f);
    set(proc, "delayEnabled", 1);
    set(proc, "delayTime", 650.0f);
    set(proc, "delayFeedback", 0.2f);
    set(proc, "delayMix", 0.3f);
    const auto preset = proc.savePreset("Slow sweep");
    ASSERT_TRUE(preset.isObject());
    ASSERT_TRUE(proc.resetToDefault());
    EXPECT_EQ(value(proc, "delayEnabled"), 0);
    EXPECT_EQ(value(proc, "flangerEnabled"), 0);
    ASSERT_TRUE(proc.loadPreset(preset["id"].toString()));
    EXPECT_GT(proc.getTailLengthSeconds(), 5);
    proc.getStateInformation(state);
  }
  dir.deleteRecursively();

  TONE3000Processor restored;
  restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
  EXPECT_EQ(value(restored, "flangerEnabled"), 1);
  EXPECT_NEAR(value(restored, "flangerRate"), 1.2f, 0.001f);
  EXPECT_NEAR(value(restored, "flangerDepth"), 0.75f, 0.001f);
  EXPECT_NEAR(value(restored, "flangerFeedback"), -0.6f, 0.001f);
  EXPECT_NEAR(value(restored, "flangerMix"), 0.4f, 0.001f);
  EXPECT_EQ(value(restored, "delayEnabled"), 1);
  EXPECT_NEAR(value(restored, "delayTime"), 650, 0.01f);
  EXPECT_NEAR(value(restored, "delayFeedback"), 0.2f, 0.001f);
  EXPECT_NEAR(value(restored, "delayMix"), 0.3f, 0.001f);

  auto tree = juce::ValueTree::readFromData(static_cast<const char*>(state.getData()) + 4,
                                           state.getSize() - 4);
  auto params = tree.getChildWithName("PARAMETERS");
  ASSERT_TRUE(params.isValid());
  for (int i = params.getNumChildren(); --i >= 0;) {
    const auto id = params.getChild(i)["id"].toString();
    if (id.startsWith("flanger") || id.startsWith("delay"))
      params.removeChild(i, nullptr);
  }
  juce::MemoryOutputStream older;
  older.write("T3KB", 4);
  tree.writeToStream(older);
  restored.setStateInformation(older.getData(), static_cast<int>(older.getDataSize()));
  EXPECT_EQ(value(restored, "delayEnabled"), 0);
  EXPECT_EQ(value(restored, "flangerEnabled"), 0);
  EXPECT_NEAR(value(restored, "delayTime"), 375.0f, 0.01f);
  EXPECT_NEAR(value(restored, "flangerRate"), 0.25f, 0.001f);
}

}  // namespace
