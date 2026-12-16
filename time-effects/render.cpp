// Optional listening test for the native effects. See README.md for the build command.
#include "chain_test_helpers.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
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
  const std::filesystem::path folder("chain-effects-demo");
  ASSERT_TRUE(std::filesystem::create_directory(folder)) << "Use a fresh output directory";
  const auto phrase = makePhrase();
  // Export independent, model-free fixtures for the optional SDK host.
  // Never publish the binary session data. The test only needs these files locally.
  {
    std::ofstream in(folder / "phrase.f32", std::ios::binary);
    in.write(reinterpret_cast<const char*>(phrase.data()), phrase.size() * sizeof(float));
    ASSERT_TRUE(in.good());
  }
  for (const auto kind : allEffects) {
    ChainTestProcessor processor;
    processor.setPlayConfigDetails(2, 2, rate, blockSize);
    processor.parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
    processor.prepareToPlay(rate, blockSize);
    const auto id = processor.addEffect(kind);
    ASSERT_FALSE(id.empty());
    if (kind == ChainEffect::whammy) {
      ASSERT_TRUE(processor.setBlockParam(id, "fxPedal", 0.75));
      ASSERT_TRUE(processor.midiMapper.setCcMapping("block1Pedal", 11));
    }
    juce::MemoryBlock state;
    processor.getStateInformation(state);
    const auto stem = effectToString(kind).toStdString();
    std::ofstream file(folder / (stem + ".state"), std::ios::binary);
    file.write(static_cast<const char*>(state.getData()), state.getSize());
    ASSERT_TRUE(file.good());
    ChainTestProcessor reference;
    reference.setPlayConfigDetails(2, 2, rate, blockSize);
    reference.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    ASSERT_FALSE(reference.isChainEditFadeHeld());
    reference.prepareToPlay(rate, blockSize);
    processStereo(reference, std::vector<float>(rate / 2), blockSize);
    const auto result = processStereo(reference, phrase, blockSize);
    std::ofstream output(folder / (stem + ".reference"), std::ios::binary);
    for (const auto* channel : {&result.first, &result.second})
      output.write(reinterpret_cast<const char*>(channel->data()), channel->size() * sizeof(float));
    ASSERT_TRUE(output.good());

    if (kind == ChainEffect::whammy) {
      // A separate reference uses raw MIDI. The VST3 host translates the same
      // gesture into parameter changes via IMidiMapping on the edit controller.
      ChainTestProcessor pedal;
      pedal.setPlayConfigDetails(2, 2, rate, blockSize);
      pedal.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
      pedal.prepareToPlay(rate, blockSize);
      processStereo(pedal, std::vector<float>(rate / 2), blockSize);
      std::vector<float> rendered(2 * frames);
      juce::AudioBuffer<float> buffer(2, blockSize);
      juce::MidiBuffer midi;
      for (int i = 0; i < frames; i += blockSize) {
        const double seconds = i / double(rate);
        const auto position = std::clamp(std::min(seconds - 0.7, 3.6 - seconds), 0.0, 1.0);
        midi.clear();
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, int(position * 127 + 0.5)), 0);
        for (int c = 0; c < 2; ++c)
          buffer.copyFrom(c, 0, phrase.data() + i, blockSize);
        pedal.processBlock(buffer, midi);
        for (int c = 0; c < 2; ++c)
          std::copy_n(buffer.getReadPointer(c), blockSize, rendered.data() + c * frames + i);
      }
      ASSERT_GT(settledMaxChannelDiff(result.first,
                                     std::vector<float>(rendered.begin(), rendered.begin() + frames),
                                     0), 0.01f);
      std::ofstream cc(folder / "pedal-cc.reference", std::ios::binary);
      cc.write(reinterpret_cast<const char*>(rendered.data()), rendered.size() * sizeof(float));
      ASSERT_TRUE(cc.good());
    }
  }
  struct Pass {
    const char* filename;
    bool pre = false, post = false, sweep = false;
    ChainEffect extra = ChainEffect::none;
  };
  constexpr std::array passes{Pass{"dry.f32", false, false, false},
                              Pass{"before.f32", true, false, false},
                              Pass{"after.f32", false, true, false},
                              Pass{"both.f32", false, true, true},
                              Pass{"flanger.f32", false, false, true},
                              Pass{"echo.f32", false, false, false, ChainEffect::echo},
                              Pass{"reverb.f32", false, false, false, ChainEffect::reverb},
                              Pass{"chorus.f32", false, false, false, ChainEffect::chorus},
                              Pass{"phaser.f32", false, false, false, ChainEffect::phaser},
                              Pass{"tremolo.f32", false, false, false, ChainEffect::tremolo},
                              Pass{"rotary.f32", false, false, false, ChainEffect::rotary},
                              Pass{"octaver.f32", false, false, false, ChainEffect::octaver},
                              Pass{"harmonizer.f32", false, false, false, ChainEffect::harmonizer},
                              Pass{"whammy.f32", false, false, false, ChainEffect::whammy},
                              Pass{"envelope.f32", false, false, false, ChainEffect::envelope}};
  std::ofstream timing(folder / "callback.csv", std::ios::binary);
  timing << "render,frames,callbacks,p50_us,p99_us,max_us,over_budget,reported_latency_samples\n";
  for (const auto& pass : passes) {
    SCOPED_TRACE(pass.filename);
    ChainTestProcessor processor;
    processor.setPlayConfigDetails(2, 2, rate, blockSize);
    processor.parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
    processor.prepareToPlay(rate, blockSize);
    juce::ValueTree rig("ChainSnapshot"), left("ChainBlocks");
    left.appendChild(makeNamBlockTree("amp", 1, 101), nullptr);
    rig.appendChild(left, nullptr);
    processor.restoreFromTree(rig);
    ASSERT_TRUE(waitForChainLoaded(processor));
    if (pass.pre || pass.post) {
      auto id = processor.addEffect(ChainEffect::delay);
      ASSERT_FALSE(id.empty());
      if (pass.pre) {
        const auto state = processor.getChainState(-1);
        std::vector<std::string> ids;
        for (const auto& item : *state["chain"].getArray())
          ids.push_back(item["blockId"].toString().toStdString());
        ASSERT_GE(ids.size(), 2u);
        ASSERT_EQ(ids.front(), "amp");
        ASSERT_EQ(ids[1], id);
        std::swap(ids[0], ids[1]);
        ASSERT_TRUE(processor.reorderChainBlocks(ids));
      }
    }
    if (pass.sweep)
      ASSERT_FALSE(processor.addEffect(ChainEffect::flanger).empty());
    if (pass.extra != ChainEffect::none) {
      const auto fx = processor.addEffect(pass.extra);
      ASSERT_FALSE(fx.empty());
      if (pass.extra == ChainEffect::harmonizer)
        ASSERT_TRUE(processor.setBlockParam(fx, "fxBlend", 0.5));
      if (pass.extra == ChainEffect::whammy)
        ASSERT_TRUE(processor.midiMapper.setCcMapping("block2Pedal", 11));
    }
    // Start each pass with the same silence to settle the rig, gain and filters.
    processStereo(processor, std::vector<float>(rate / 2), blockSize);
    std::vector<float> audio(2 * frames);
    std::vector<double> elapsed(frames / blockSize);
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    for (int offset = 0; offset < frames; offset += blockSize) {
      midi.clear();
      if (pass.extra == ChainEffect::whammy) {
        const double seconds = offset / double(rate);
        const auto position = std::clamp(std::min(seconds - 0.7, 3.6 - seconds), 0.0, 1.0);
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, int(position * 127 + 0.5)), 0);
      }
      for (int c = 0; c < 2; ++c)
        buffer.copyFrom(c, 0, phrase.data() + offset, blockSize);
      const auto start = std::chrono::steady_clock::now();
      processor.processBlock(buffer, midi);
      const auto duration = std::chrono::steady_clock::now() - start;
      elapsed[offset / blockSize] = std::chrono::duration<double, std::micro>(duration).count();
      for (int i = 0; i < blockSize; ++i)
        for (int c = 0; c < 2; ++c)
          audio[2 * (offset + i) + c] = buffer.getSample(c, i);
    }
    std::sort(elapsed.begin(), elapsed.end());
    const auto late = std::count_if(elapsed.begin(), elapsed.end(), [](double us) {
      return us > blockSize * 1.0e6 / rate;
    });
    timing << pass.filename << ',' << frames << ',' << elapsed.size() << ','
           << elapsed[elapsed.size() / 2] << ',' << elapsed[elapsed.size() * 99 / 100] << ','
           << elapsed.back() << ',' << late << ',' << processor.getLatencySamples() << '\n';
    std::ofstream out(folder / pass.filename, std::ios::binary);
    ASSERT_TRUE(out.good());
    out.write(reinterpret_cast<const char*>(audio.data()), audio.size() * sizeof(float));
    out.close();
    ASSERT_TRUE(out.good());
    ASSERT_EQ(std::filesystem::file_size(folder / pass.filename), audio.size() * sizeof(float));
  }
  timing.close();
  EXPECT_TRUE(timing.good());
}
}  // namespace
