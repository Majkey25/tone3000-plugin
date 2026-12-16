// Optional listening test for the native effects. See README.md for the build command.
#include "Processor.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace {

constexpr int rate = 48000;
constexpr int blockSize = 64;
constexpr int frames = 6 * rate;
static_assert(frames % blockSize == 0);
static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);

std::vector<float> makePhrase() {
  std::vector<float> phrase(frames);
  for (int i = 0; i < frames; ++i) {
    double sample = 0;
    const auto pluck = [&](double onset, double hz, double duration, double level) {
      const auto t = double(i) / rate - onset;
      if (t <= 0 || t >= duration)
        return;

      const auto phase = juce::MathConstants<double>::twoPi * hz * t;
      const double decay = std::exp(-t * 1.9);
      const double env = std::min({1.0, t / 0.002, (duration - t) / 0.045}) * decay;
      for (int h = 1; h <= 18; ++h) {
        const double a = std::sin(0.47 * h) / h * std::exp(-t * h * 0.68);
        sample += level * env * a * std::sin(phase * h * (1.0 + 0.000027 * h * h));
      }
    };
    pluck(0.12, 82.4069, 0.195, 0.38);
    pluck(0.62, 123.471, 0.20, 0.34);
    pluck(0.87, 146.832, 0.21, 0.33);
    pluck(1.12, 164.814, 0.715, 0.36);
    pluck(2.12, 82.4069, 1.53, 0.245);
    pluck(2.13, 123.471, 1.49, 0.18);
    pluck(2.14, 164.814, 1.46, 0.13);
    pluck(3.87, 246.94, 0.18, 0.27);
    phrase[i] = float(sample);
  }
  return phrase;
}

TEST(TimeEffectsDemo, DISABLED_Render) {
  const std::filesystem::path folder("time-effects-demo");
  ASSERT_TRUE(std::filesystem::create_directory(folder)) << "Use a fresh output directory";
  const auto phrase = makePhrase();
  struct Pass {
    const char* filename;
    bool flanger, delay;
  };
  constexpr std::array passes{Pass{"dry.f32", false, false}, Pass{"flanger.f32", true, false},
                              Pass{"delay.f32", false, true}, Pass{"both.f32", true, true}};
  for (const auto& pass : passes) {
    SCOPED_TRACE(pass.filename);
    TONE3000Processor processor;
    processor.setPlayConfigDetails(2, 2, rate, blockSize);
    const auto power = [&](const char* id, bool enabled) {
      auto* param = processor.parameters.getParameter(id);
      ASSERT_NE(param, nullptr) << id;
      param->setValueNotifyingHost(enabled ? 1.0f : 0.0f);
    };
    power("gateEnabled", false);
    power("flangerEnabled", pass.flanger);
    power("delayEnabled", pass.delay);
    processor.prepareToPlay(rate, blockSize);

    juce::AudioBuffer<float> audio(2, blockSize);
    juce::MidiBuffer midi;
    std::ofstream out(folder / pass.filename, std::ios::binary);
    ASSERT_TRUE(out.good());
    for (int i = 0; i < frames; i += blockSize) {
      for (int c = 0; c < 2; ++c)
        audio.copyFrom(c, 0, phrase.data() + i, blockSize);
      processor.processBlock(audio, midi);
      ASSERT_LT(audio.getMagnitude(0, blockSize), 1.0f);
      out.write(reinterpret_cast<const char*>(audio.getReadPointer(0)), blockSize * sizeof(float));
    }
    out.close();
    ASSERT_TRUE(out.good());
    ASSERT_EQ(std::filesystem::file_size(folder / pass.filename), frames * sizeof(float));
  }
}

}  // namespace
