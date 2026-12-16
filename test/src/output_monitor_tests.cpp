#include "OutputMonitor.h"
#include "Processor.h"
#include "test_helpers.h"

#include <algorithm>
#include <limits>

namespace {
using Buffer = juce::AudioBuffer<float>;

void fill(Buffer& audio, float level) {
  for (int ch = 0; ch < audio.getNumChannels(); ++ch)
    std::fill_n(audio.getWritePointer(ch), audio.getNumSamples(), level);
}

TEST(OutputMonitorTest, NeutralIsBitExactEvenOnHotSignals) {
  OutputMonitor monitor;
  monitor.prepare(kFs, 64, 0);
  monitor.setMonitoring(true);
  Buffer audio(2, 1024);
  const auto signal = makeNoise(audio.getNumSamples(), 1234, 2.0f);
  const OutputMonitor::Eq settings[] = {{}, {true, {}}, {false, {6, -6, 3}}};
  for (const auto& eq : settings) {
    monitor.setEq(eq);
    for (int ch = 0; ch < 2; ++ch)
      audio.copyFrom(ch, 0, signal.data(), audio.getNumSamples());
    monitor.capture(audio, 0);
    monitor.process(audio, 4.0f);
    for (int ch = 0; ch < 2; ++ch)
      EXPECT_TRUE(std::equal(signal.begin(), signal.end(), audio.getReadPointer(ch)));
  }
}

TEST(OutputMonitorTest, EachBandHasAnIndependentCutAndBoost) {
  const auto response = [](size_t band, int amount, double hz) {
    OutputMonitor monitor;
    monitor.prepare(kFs, 128, 0);
    monitor.setMonitoring(true);
    OutputMonitor::Eq eq{true, {}};
    eq.db[band] = static_cast<std::int8_t>(amount);
    monitor.setEq(eq);
    Buffer audio(2, 7200);
    audio.clear();
    const auto signal = makeSine(audio.getNumSamples(), hz, 0.1f);
    audio.copyFrom(0, 0, signal.data(), audio.getNumSamples());
    monitor.capture(audio, 0);
    monitor.process(audio, 1.0f);
    EXPECT_EQ(audio.getMagnitude(1, 0, audio.getNumSamples()), 0.0f);
    return db(goertzelPower(audio.getReadPointer(0, 2400), 4800, hz)) + 20.0;
  };
  constexpr double centres[] = {40, 800, 12000};
  for (size_t band = 0; band < 3; ++band) {
    EXPECT_GT(response(band, 6, centres[band]), 5.0);
    EXPECT_LT(response(band, -6, centres[band]), -4.5);
  }
  EXPECT_NEAR(response(0, 6, centres[2]), 0.0, 0.1);
  EXPECT_NEAR(response(2, 6, centres[0]), 0.0, 0.1);
}

TEST(OutputMonitorTest, BothDirectionsFadeAndRecoverExactUnity) {
  OutputMonitor monitor;
  monitor.prepare(kFs, 64, 0);
  monitor.setMonitoring(true);
  Buffer audio(1, 64);
  float last = 0.5f;
  for (const bool bypass : {true, false}) {
    monitor.setBypassed(bypass);
    for (int block = 0; block < 10; ++block) {
      audio.clear();
      monitor.capture(audio, 0);
      fill(audio, 0.5f);
      monitor.process(audio, 1.0f);
      for (int i = 0; i < audio.getNumSamples(); ++i) {
        const float y = audio.getSample(0, i);
        ASSERT_LE(std::abs(y - last), 0.0011f);
        last = y;
      }
    }
    EXPECT_EQ(last, bypass ? 0.0f : 0.5f);
  }
}

TEST(OutputMonitorTest, BoostedEqRespectsTheMasterRampAndRejectsBadSamples) {
  OutputMonitor monitor;
  monitor.prepare(kFs, 128, 0);
  monitor.setMonitoring(true);
  monitor.setEq({true, {9, 6, 6}});
  EXPECT_EQ(monitor.getEq().db.front(), 6);
  Buffer audio(1, 2000);
  fill(audio, 0.5f);
  audio.setSample(0, 40, std::numeric_limits<float>::infinity());
  monitor.capture(audio, 0);
  juce::SmoothedValue<float> master(1.0f);
  master.reset(kFs, 0.02);
  master.setTargetValue(8.0f);
  monitor.process(audio, master);
  EXPECT_EQ(master.getCurrentValue(), 1.0f);
  EXPECT_EQ(audio.getSample(0, 40), 0.0f);
  for (int i = 0; i < audio.getNumSamples(); ++i)
    ASSERT_LE(std::abs(audio.getSample(0, i) * master.getNextValue()), 1.000001f);

  // Turning the master down gives the EQ real headroom before the cap.
  fill(audio, 0.75f);
  monitor.capture(audio, 0);
  monitor.process(audio, 0.25f);
  EXPECT_NEAR(audio.getSample(0, 1000), 0.75f * juce::Decibels::decibelsToGain(6.0f), 1.0e-6f);
}

TEST(OutputMonitorTest, MatchesBoundaryAndPitchLatencyAcrossRingWrapAndDeviceChange) {
  OutputMonitor monitor;
  monitor.setMonitoring(true);
  monitor.setBypassed(true);
  monitor.setEq({true, {6, 6, 6}});
  for (const double rate : {96000.0, 44100.0, 48000.0}) {
    constexpr int block = 113;
    const int boundary = rate == kFs ? 0 : 37;
    monitor.prepare(rate, block, boundary);
    const int lag = boundary + PitchShift::latencySamples(PitchShift::Window::ms60, rate);
    Buffer audio(2, block);
    for (int offset = 0; offset < 14500; offset += block) {
      audio.clear();
      constexpr int impulse = 8100;
      if (offset <= impulse && offset + block > impulse)
        audio.setSample(1, impulse - offset, 0.6f);
      monitor.capture(audio, lag);
      fill(audio, std::numeric_limits<float>::quiet_NaN());
      monitor.process(audio, 8.0f);
      audio.applyGain(8.0f);
      EXPECT_EQ(audio.getMagnitude(0, 0, block), 0.0f);
      for (int i = 0; i < block; ++i) {
        const float sample = audio.getSample(1, i);
        if (offset + i == impulse + lag)
          EXPECT_NEAR(sample, 0.3f, 1.0e-6f);
        else
          ASSERT_LT(std::abs(sample), 0.001f);
      }
    }
  }
}

TEST(OutputMonitorTest, DryHasNoBoostEvenAcrossDcStepsAndOutputGainRamps) {
  OutputMonitor monitor;
  monitor.setMonitoring(true);
  monitor.setBypassed(true);
  monitor.prepare(kFs, 128, 0);
  Buffer audio(1, 256);
  juce::SmoothedValue<float> master(0.25f);
  master.reset(kFs, 0.02);
  master.setTargetValue(15.85f);
  for (int block = 0; block < 250; ++block) {
    fill(audio, block < 125 ? 0.25f : -0.25f);
    monitor.capture(audio, 0);
    fill(audio, 10.0f);
    monitor.process(audio, master);
    for (int i = 0; i < audio.getNumSamples(); ++i) {
      const auto final = audio.getSample(0, i) * master.getNextValue();
      ASSERT_LE(std::abs(final), 0.250001f);
      if (block == 124 || block == 249)
        ASSERT_LT(std::abs(final), 1.0e-6f);
    }
  }
}

TEST(OutputMonitorTest, BypassedLatencyChangeCrossfadesBetweenTaps) {
  OutputMonitor monitor;
  monitor.setBypassed(true);
  monitor.setMonitoring(true);
  monitor.prepare(kFs, 512, 0);
  Buffer audio(1, 512);
  audio.clear();
  monitor.capture(audio, 0);
  monitor.process(audio, 1.0f);
  for (int block = 0; block < 2; ++block) {
    audio.clear();
    audio.setSample(0, 0, 1.0f);
    monitor.capture(audio, 100);
    monitor.process(audio, 1.0f);
    if (block == 0) {
      EXPECT_GT(audio.getSample(0, 0), 0.49f);
      EXPECT_NEAR(audio.getSample(0, 100), 0.105f, 0.001f);
    } else {
      EXPECT_NEAR(audio.getSample(0, 0), 0.0f, 0.001f);
      EXPECT_NEAR(audio.getSample(0, 100), 0.5f, 0.001f);
    }
  }
}

TEST(OutputMonitorTest, MuteFlushesDelayAndMissingInputNeverRestoresTheRig) {
  OutputMonitor monitor;
  monitor.setBypassed(true);
  monitor.prepare(kFs, 64, 0);
  Buffer audio(2, 64);
  auto render = [&](bool capture) {
    if (capture) monitor.capture(audio, 80, true);
    fill(audio, 0.9f);
    monitor.process(audio, 1.0f);
    return audio.getMagnitude(0, 64);
  };
  fill(audio, 1.0f);
  EXPECT_EQ(render(true), 0.0f);  // no monitoring permission yet
  monitor.setMonitoring(true);
  audio.setSample(1, 0, 1.0f);
  EXPECT_EQ(render(true), 0.0f);
  monitor.setMonitoring(false);
  monitor.setMonitoring(true);  // both changes between callbacks
  EXPECT_EQ(render(true), 0.0f);
  audio.setSample(1, 0, 1.0f);
  EXPECT_EQ(render(true), 0.0f);
  EXPECT_NEAR(render(true), 0.25f, 1.0e-6f);  // mono output includes the right source
  monitor.capture(audio, 80);
  monitor.setMonitoring(false);  // mute after capture
  EXPECT_EQ(render(false), 0.0f);
  monitor.setMonitoring(true);
  EXPECT_EQ(render(false), 0.0f);
  Buffer tooLarge(2, 100000);
  fill(tooLarge, 0.5f);
  monitor.capture(tooLarge, 0);
  monitor.process(tooLarge, 1.0f);
  EXPECT_EQ(tooLarge.getMagnitude(0, tooLarge.getNumSamples()), 0.0f);
}

TEST(OutputMonitorTest, StandaloneRetainsTunerMuteAndKeepsSettingsOutOfHostState) {
  using AP = juce::AudioProcessor;
  AP::setTypeOfNextNewPlugin(AP::wrapperType_Standalone);
  TONE3000Processor processor;
  AP::setTypeOfNextNewPlugin(AP::wrapperType_Undefined);
  auto* monitor = processor.standaloneMonitor();
  ASSERT_NE(monitor, nullptr);
  juce::MemoryBlock state;
  processor.getStateInformation(state);
  monitor->setMonitoring(true);
  monitor->setBypassed(true);
  monitor->setEq({true, {6, -6, 2}});
  processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
  ASSERT_TRUE(monitor->isBypassed());
  ASSERT_EQ(monitor->getEq().db[1], -6);
  processor.setStereoMode(true);
  processor.parameters.getParameter("inputLevel")->setValueNotifyingHost(1.0f);
  processor.parameters.getParameter("outputLevel")->setValueNotifyingHost(1.0f);
  processor.setPlayConfigDetails(2, 2, kFs, 128);
  processor.prepareToPlay(kFs, 128);
  Buffer audio(2, 128);
  juce::MidiBuffer midi;
  auto render = [&] {
    const auto input = makeSine(128, 750, 0.25f);
    for (int ch = 0; ch < 2; ++ch)
      audio.copyFrom(ch, 0, input.data(), 128);
    processor.processBlock(audio, midi);
    return audio.getMagnitude(0, 128);
  };
  EXPECT_NEAR(render(), 0.125f, 0.002f);
  processor.setTunerEnabled(true);
  processor.setTunerMuted(true);
  for (int i = 0; i < 10; ++i) render();
  EXPECT_EQ(render(), 0.0f);
  processor.releaseResources();
  processor.prepareToPlay(kFs, 128);
  EXPECT_EQ(render(), 0.0f);
  processor.setTunerEnabled(false);
  for (int i = 0; i < 10; ++i) render();
  EXPECT_NEAR(render(), 0.125f, 0.002f);
  processor.startAutoOffset();
  for (int i = 0; i < 4; ++i) render();
  EXPECT_EQ(render(), 0.0f);
  processor.cancelAutoOffset();
  for (int i = 0; i < 6; ++i) render();
  EXPECT_NEAR(render(), 0.125f, 0.002f);
  monitor->setMonitoring(false);
  EXPECT_EQ(render(), 0.0f);
  processor.releaseResources();
  TONE3000Processor hosted;
  EXPECT_EQ(hosted.standaloneMonitor(), nullptr);
}
}  // namespace
