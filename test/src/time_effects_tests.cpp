#include "TimeEffects.h"

#include <gtest/gtest.h>
#include <cmath>
#include <limits>

namespace {

using Audio = juce::AudioBuffer<float>;
using Settings = TimeEffects::Settings;

void stream(TimeEffects& fx, Audio& audio, const Settings& settings, int blockSize) {
  for (int i = 0; i < audio.getNumSamples(); i += blockSize) {
    Audio block(audio.getArrayOfWritePointers(), audio.getNumChannels(), i,
                juce::jmin(blockSize, audio.getNumSamples() - i));
    fx.process(block, settings);
  }
}

TEST(TimeEffectsTest, BypassAndZeroMixAreBitExactAndDoNotDelayDryAudio) {
  TimeEffects fx;
  fx.prepare(48000);
  Audio audio(2, 8192);
  for (int i = 0; i < audio.getNumSamples(); ++i) {
    audio.setSample(0, i, 0.125f * (i % 7 - 3));
    audio.setSample(1, i, 0.25f * (i % 5 - 2));
  }
  const Audio original(audio);
  stream(fx, audio, {}, 31);
  Settings s;
  s.flangerEnabled = s.delayEnabled = true;
  s.flangerMix = s.delayMix = 0.0f;
  s.delayTime = 10.0f;
  stream(fx, audio, s, 64);
  for (int c = 0; c < 2; ++c)
    for (int i = 0; i < audio.getNumSamples(); ++i)
      ASSERT_EQ(audio.getSample(c, i), original.getSample(c, i));
}

TEST(TimeEffectsTest, DottedEighthAt120BpmRepeatsOnGridWithoutStereoBleed) {
  // 375 ms at 44.1 kHz falls halfway between samples. Round to the
  // nearest sample once and preserve that interval on every repeat.
  for (double hz : {1234.5678, 44100.0, 48000.0, 96000.0, 192000.0}) {
    SCOPED_TRACE(hz);
    TimeEffects fx;
    fx.prepare(hz);
    Settings s;
    s.delayEnabled = true;
    s.delayTime = 375.0f;
    s.delayMix = 1.0f;
    s.delayFeedback = 0.5f;
    const int beat = static_cast<int>(std::round(0.375 * hz));
    Audio audio(2, 3 * beat + 1);
    audio.clear();
    audio.setSample(0, 0, 1.0f);
    stream(fx, audio, s, 127);
    EXPECT_EQ(audio.getMagnitude(1, 0, audio.getNumSamples()), 0.0f);
    for (int repeat = 1; repeat <= 3; ++repeat) {
      EXPECT_EQ(audio.getMagnitude(0, (repeat - 1) * beat + 1, beat - 1), 0.0f);
      EXPECT_EQ(audio.getSample(0, repeat * beat), 1.0f / (1 << (repeat - 1)));
    }
    EXPECT_EQ(audio.getSample(0, 0), 0.0f);
  }
}

TEST(TimeEffectsTest, MaximumDelaySurvivesRingWrapAndResetDropsTheTail) {
  TimeEffects fx;
  fx.prepare(48000);
  Settings s;
  s.delayEnabled = true;
  s.delayMix = 1.0f;
  s.delayTime = 2000.0f;
  s.delayFeedback = 0.75f;
  Audio audio(1, 96000);
  audio.clear();
  audio.setSample(0, 19, 1.0f);
  fx.process(audio, s);
  EXPECT_EQ(audio.getMagnitude(0, 96000), 0.0f);
  stream(fx, audio, s, 512);
  EXPECT_EQ(audio.getSample(0, 19), 1.0f);
  fx.reset();
  audio.clear();
  stream(fx, audio, s, 17);
  EXPECT_EQ(audio.getMagnitude(0, 96000), 0.0f);
}

TEST(TimeEffectsTest, FlangerMovesTheCombInPhaseAndDelayRepeatsThatPerformance) {
  Settings s;
  s.flangerEnabled = true;
  s.flangerRate = 1.0f;
  s.flangerDepth = 1.0f;
  s.flangerFeedback = 0.0f;
  s.flangerMix = 0.5f;
  Audio audio(2, 30000);
  for (int i = 0; i < audio.getNumSamples(); ++i) {
    const auto x = static_cast<float>(std::cos(juce::MathConstants<double>::twoPi * i / 96.0));
    audio.setSample(0, i, x);
    audio.setSample(1, i, x);
  }
  Audio cascade(audio);
  TimeEffects fx;
  fx.prepare(48000);
  stream(fx, audio, s, 37);
  // At 500 Hz the 3 ms tap cancels dry. A quarter-cycle later, the
  // 0.5 ms tap is in quadrature, so half of the dry peak remains.
  EXPECT_NEAR(audio.getSample(0, 12000), 0.0f, 1.0e-5f);
  EXPECT_NEAR(audio.getSample(0, 24000), 0.5f, 1.0e-5f);

  fx.reset();
  s.delayEnabled = true;
  s.delayTime = 100.0f;
  s.delayMix = 1.0f;
  s.delayFeedback = 0.0f;
  stream(fx, cascade, s, 512);
  for (int i = 4800; i < cascade.getNumSamples(); ++i) {
    ASSERT_EQ(cascade.getSample(0, i), audio.getSample(0, i - 4800));
    ASSERT_EQ(cascade.getSample(1, i), cascade.getSample(0, i));
  }
}

TEST(TimeEffectsTest, NegativeFeedbackAlternatesAndReEnablingCannotReplayOldSamples) {
  TimeEffects fx;
  fx.prepare(48000);
  Settings s;
  s.flangerEnabled = true;
  s.flangerDepth = 0.0f;
  s.flangerMix = 1.0f;
  s.flangerFeedback = -0.5f;
  Audio audio(1, 1200);
  audio.clear();
  audio.setSample(0, 0, 1.0f);
  fx.process(audio, s);
  EXPECT_EQ(audio.getSample(0, 144), 1.0f);
  EXPECT_EQ(audio.getSample(0, 288), -0.5f);
  EXPECT_EQ(audio.getSample(0, 432), 0.25f);
  audio.clear();
  audio.setSample(0, 1199, 1.0f);
  fx.process(audio, {});
  audio.clear();
  fx.process(audio, s);
  EXPECT_EQ(audio.getMagnitude(0, 1200), 0.0f);
}

TEST(TimeEffectsTest, DelayPowerFadesBothWaysAndDropsOldEchoes) {
  TimeEffects fx;
  fx.prepare(48000);
  Settings s;
  s.delayEnabled = true;
  s.delayTime = 100.0f;
  s.delayMix = 1.0f;
  Audio audio(1, 1200);
  audio.clear();
  fx.process(audio, {});
  juce::FloatVectorOperations::fill(audio.getWritePointer(0), 1.0f, 1200);
  stream(fx, audio, s, 1);
  EXPECT_NEAR(audio.getSample(0, 0), 1.0f, 0.001f);
  EXPECT_NEAR(audio.getSample(0, 599), 0.5f, 0.001f);
  EXPECT_EQ(audio.getSample(0, 1199), 0.0f);
  juce::FloatVectorOperations::fill(audio.getWritePointer(0), 1.0f, 1200);
  s.delayEnabled = false;
  stream(fx, audio, s, 23);
  EXPECT_NEAR(audio.getSample(0, 0), 0.0f, 0.001f);
  EXPECT_EQ(audio.getSample(0, 1199), 1.0f);
  s.delayEnabled = true;
  Audio silence(1, 7200);
  silence.clear();
  fx.process(silence, s);
  EXPECT_EQ(silence.getMagnitude(0, 7200), 0.0f);
}

TEST(TimeEffectsTest, RapidDelayMovesCrossfadeAndSettleAtTheLastTap) {
  TimeEffects fx;
  fx.prepare(48000);
  Settings s;
  s.delayEnabled = true;
  s.delayMix = 1.0f;
  s.delayFeedback = 0.0f;
  Audio audio(1, 256);
  int frame = 0;
  float previous = 0.0f;
  // 10 ms and 15 ms are opposite polarities at 100 Hz. A hard jump
  // between the taps can step by 2. A 25 ms crossfade adds at most 2/1200
  // per sample to the sine's own maximum step of 2 pi / 480.
  for (int block = 0; block < 32; ++block) {
    s.delayTime = block < 8 ? 10.0f : block < 16 ? 15.0f - (block % 5) : 15.0f;
    for (int i = 0; i < 256; ++i)
      audio.setSample(0, i, static_cast<float>(std::cos(juce::MathConstants<double>::twoPi *
                                                       (frame + i) / 480.0)));
    fx.process(audio, s);
    for (int i = 0; i < 256; ++i, ++frame) {
      const float y = audio.getSample(0, i);
      if (frame > 480)
        ASSERT_LT(std::abs(y - previous), 0.016f);
      if (block == 31)
        ASSERT_NEAR(y, -std::cos(juce::MathConstants<double>::twoPi * frame / 480.0), 1.0e-5);
      previous = y;
    }
  }
}

TEST(TimeEffectsTest, InvalidControlsDoNotPoisonFeedbackOrIndexOutsideTheHistory) {
  TimeEffects fx;
  Settings s;
  s.flangerEnabled = s.delayEnabled = true;
  s.flangerDepth = s.delayTime = std::numeric_limits<float>::quiet_NaN();
  s.flangerRate = s.flangerFeedback = std::numeric_limits<float>::infinity();
  s.delayFeedback = 10.0f;
  Audio audio(2, 8192);
  audio.clear();
  audio.setSample(1, 0, 1.0f);
  fx.prepare(1234.5678);
  stream(fx, audio, s, 73);
  EXPECT_EQ(audio.getMagnitude(0, 0, 8192), 0.0f);
  for (int i = 0; i < 8192; ++i)
    ASSERT_TRUE(std::isfinite(audio.getSample(1, i)));
}

}  // namespace
