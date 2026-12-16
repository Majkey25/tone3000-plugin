// Append to test/src/time_effects_processor_tests.cpp in a disposable checkout.
// Use a fresh working directory and set FX_BASS_PRESET to the shipped Ampeg Bass Drive file.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <numbers>

namespace {
std::vector<float> makeBassPhrase(int hz) {
  std::vector<float> samples(6 * hz);
  const auto pluck = [&](double start, double frequency, double duration, double level) {
    for (int i = 0; i < duration * hz; ++i) {
      const auto t = double(i) / hz;
      const double env = std::min({1.0, t * 500, (duration - t) * 80}) * std::exp(-2.2 * t);
      double value = 0;
      for (int h = 1; h <= 24; ++h) {
        const double phase = 2 * std::numbers::pi * frequency * h * (1 + h * h * 0.000018) * t;
        value += std::sin(0.35 * h) * std::sin(phase) / h;
      }
      samples[int(start * hz) + i] += float(level * env * value);
    }
  };
  pluck(0.125, 30.8677, 0.56, 0.25);
  pluck(0.75, 41.2034, 0.20, 0.33);
  pluck(1.0, 55, 0.24, 0.14);
  pluck(1.375, 73.4162, 0.58, 0.23);
  pluck(2, 41.2034, 1.25, 0.18);
  pluck(2.012, 61.7354, 1.24, 0.13);
  pluck(3.50, 82.4069, 0.17, 0.27);
  return samples;
}

TEST(TimeEffectsDemo, DISABLED_BassRig) {
  const auto stock = juce::File(juce::SystemStats::getEnvironmentVariable("FX_BASS_PRESET", ""));
  ASSERT_TRUE(stock.existsAsFile());
  const auto store = juce::File::getCurrentWorkingDirectory().getChildFile("Presets");
  ASSERT_FALSE(store.exists());
  const auto factory = store.getChildFile("Factory");
  ASSERT_TRUE(factory.createDirectory().wasOk());
  ASSERT_TRUE(stock.copyFileTo(factory.getChildFile(stock.getFileName())));
  const auto entries = PresetManager(store).list();
  ASSERT_EQ(entries.size(), 1u);
  ASSERT_EQ(entries[0].name, "Ampeg Bass Drive");
  juce::String id;
  LaneIds saved;
  {
    ChainTestProcessor editor;
    editor.setPresetStoreForTesting(store);
    prepare(editor);
    ASSERT_TRUE(editor.loadPreset(entries[0].id));
    ASSERT_TRUE(waitForChainLoaded(editor));
    const auto pedal = editor.addEffect(ChainEffect::whammy);
    const auto chorus = editor.addEffect(ChainEffect::chorus);
    const auto tap = editor.addEffect(ChainEffect::delay);
    const auto verb = editor.addEffect(ChainEffect::reverb);
    ASSERT_TRUE(editor.setBlockParam(pedal, "fxTo", 7));
    ASSERT_TRUE(editor.setBlockParam(chorus, "fxStereo", 90));
    ASSERT_TRUE(editor.setBlockParam(tap, "fxDuck", 0.4));
    ASSERT_TRUE(editor.setBlockParam(verb, "fxDecay", 1.9));
    auto order = slots(editor);
    ASSERT_GE(order.size(), 7u);
    ASSERT_EQ(order.at(3), pedal);
    std::rotate(order.begin(), order.begin() + 3, order.begin() + 4);
    ASSERT_TRUE(editor.reorderChainBlocks(order));
    saved = slots(editor);
    ASSERT_EQ(saved, order);
    id = editor.savePreset("Bass rig")["id"].toString();
    ASSERT_TRUE(id.isNotEmpty());
  }
  std::ofstream csv("bass.csv");
  csv << "hz,channels,buffer,condition,frames,callbacks,cc_events,peak,tail_rms,p99_us,max_us,"
         "full_blocks_over_budget,max_change_from_heel\n";
  for (int hz : {44100, 48000, 96000}) {
    const auto phrase = makeBassPhrase(hz);
    for (int channels : {1, 2}) {
      for (int block : {64, 256, 0}) {
        const int maximum = block ? block : 512;
        std::vector<float> control(phrase.size());
        for (bool sweep : {false, true}) {
          ChainTestProcessor proc;
          proc.setPresetStoreForTesting(store);
          prepare(proc, maximum, channels, hz);
          ASSERT_TRUE(proc.loadPreset(id));
          ASSERT_TRUE(waitForChainLoaded(proc));
          ASSERT_EQ(slots(proc), saved);
          ASSERT_TRUE(proc.midiMapper.setCcMapping("block1Pedal", 11));
          juce::AudioBuffer<float> audio(channels, maximum);
          juce::MidiBuffer midi;
          midi.ensureSize(64);
          for (int i = 0; i < hz / 2; i += maximum) {
            audio.clear();
            proc.processBlock(audio, midi);
          }
          std::vector<double> times;
          std::vector<float> output(phrase.size());
          const bool capture = hz == 48000 && channels == 2 && block == 64;
          std::vector<float> stereo(capture ? 2 * phrase.size() : 0);
          double tail = 0;
          float peak = 0;
          int count = 0, events = 0, late = 0, lastCC = -1;
          constexpr int sizes[]{1, 17, 127, 3, 257, 64, 512};
          for (int pos = 0; pos < int(phrase.size());) {
            const int n = std::min(block ? block : sizes[count % 7], int(phrase.size()) - pos);
            audio.setSize(channels, n, false, false, true);
            for (int c = 0; c < channels; ++c)
              audio.copyFrom(c, 0, phrase.data() + pos, n);
            midi.clear();
            const auto time = double(pos) / hz;
            const auto travel = std::clamp(std::min(time - 0.4, 3.30 - time), 0.0, 1.0);
            const int cc = sweep ? int(127 * travel + 0.5) : 0;
            if (cc != lastCC) {
              midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, cc), 0);
              ++events;
              lastCC = cc;
            }
            const auto start = std::chrono::steady_clock::now();
            proc.processBlock(audio, midi);
            const double us = std::chrono::duration<double, std::micro>(
                std::chrono::steady_clock::now() - start).count();
            times.push_back(us);
            if (block && n == block && us > 1e6 * block / hz)
              ++late;
            for (int c = 0; c < channels; ++c) {
              const auto* samples = audio.getReadPointer(c);
              for (int i = 0; i < n; ++i) {
                if (!std::isfinite(samples[i])) FAIL() << "Non-finite audio at " << pos + i;
                if (capture) stereo[2 * (pos + i) + c] = samples[i];
                peak = std::max(peak, std::abs(samples[i]));
                if (pos + i >= 4 * hz)
                  tail += double(samples[i]) * samples[i];
              }
            }
            std::copy_n(audio.getReadPointer(0), n, output.data() + pos);
            pos += n;
            ++count;
          }
          if (capture) {
            std::ofstream file(sweep ? "bass-sweep.f32" : "bass-heel.f32", std::ios::binary);
            file.write(reinterpret_cast<const char*>(stereo.data()), stereo.size() * sizeof(float));
            file.close();
            ASSERT_TRUE(file.good());
          }
          if (!sweep)
            control = output;
          const float delta = settledMaxChannelDiff(control, output, 0);
          const double rms = std::sqrt(tail / (2 * hz * channels));
          ASSERT_GT(peak, 0.001f);
          ASSERT_LT(peak, 1.f);
          ASSERT_GT(rms, 1e-6);
          if (sweep) {
            EXPECT_GT(events, 200);
            EXPECT_GT(delta, 0.001f);
            EXPECT_LT(settledMaxChannelDiff(
                std::vector<float>(output.begin(), output.begin() + hz / 3),
                std::vector<float>(control.begin(), control.begin() + hz / 3), 0), 0.0001f);
          }
          std::sort(times.begin(), times.end());
          csv << hz << ',' << channels << ',' << (block ? std::to_string(block) : "variable")
              << ',' << (sweep ? "sweep" : "heel") << ',' << output.size() << ',' << count
              << ',' << events << ',' << peak << ',' << rms << ',' << times[times.size() * 99 / 100]
              << ',' << times.back() << ',' << (block ? std::to_string(late) : "") << ',' << delta << '\n';
          csv.flush();
          ASSERT_TRUE(csv.good());
        }
      }
    }
  }
}
}  // namespace
