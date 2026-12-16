// Append below render.cpp in a disposable Windows Release build.
// Run each configuration in a fresh process. See README.md.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <cstdio>

namespace {
size_t privateCommit() {
  PROCESS_MEMORY_COUNTERS_EX info{};
  if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),
                            sizeof(info)))
    return 0;
  return info.PrivateUsage;
}

TEST(TimeEffectsDemo, DISABLED_Profile) {
  const auto name = juce::SystemStats::getEnvironmentVariable("FX_NAME", "");
  const auto factor = juce::SystemStats::getEnvironmentVariable("FX_FACTOR", "").getIntValue();
  const auto kind = effectFromString(name);
  ASSERT_TRUE(name == "dry" || kind != ChainEffect::none);
  ASSERT_TRUE(factor == 1 || factor == 2 || factor == 4 || factor == 8);
  ChainTestProcessor processor;
  processor.setPlayConfigDetails(2, 2, rate, blockSize);
  processor.parameters.getParameter("gateEnabled")->setValueNotifyingHost(0);
  processor.parameters.getParameter("osFactor")->setValueNotifyingHost(
      factor == 8 ? 1.f : factor == 4 ? 0.5f : 0.f);
  processor.parameters.getParameter("osEnabled")->setValueNotifyingHost(factor > 1 ? 1.f : 0.f);
  processor.prepareToPlay(rate, blockSize);
  const auto phrase = makePhrase();
  const std::vector<float> silence(rate / 2);
  std::vector<double> elapsed(frames / blockSize);
  juce::AudioBuffer<float> buffer(2, blockSize);
  juce::MidiBuffer midi;
  processStereo(processor, silence, blockSize);
  const size_t initial = privateCommit();
  ASSERT_GT(initial, 0u);
  if (kind != ChainEffect::none) {
    const auto id = processor.addEffect(kind);
    ASSERT_FALSE(id.empty());
    if (kind == ChainEffect::whammy)
      ASSERT_TRUE(processor.setBlockParam(id, "fxPedal", 0.75));
    if (kind == ChainEffect::harmonizer)
      ASSERT_TRUE(processor.setBlockParam(id, "fxBlend", 0.5));
  }
  processStereo(processor, silence, blockSize);
  const size_t settled = privateCommit();
  ASSERT_GT(settled, 0u);
  double energy = 0;
  float peak = 0;
  for (int i = 0; i < frames; i += blockSize) {
    for (int ch = 0; ch < 2; ++ch)
      buffer.copyFrom(ch, 0, phrase.data() + i, blockSize);
    midi.clear();
    const auto start = std::chrono::steady_clock::now();
    processor.processBlock(buffer, midi);
    const auto duration = std::chrono::steady_clock::now() - start;
    elapsed[i / blockSize] = std::chrono::duration<double, std::micro>(duration).count();
    for (int ch = 0; ch < 2; ++ch) {
      const auto* samples = buffer.getReadPointer(ch);
      for (int j = 0; j < blockSize; ++j) {
        energy += double(samples[j]) * samples[j];
        peak = std::max(peak, std::abs(samples[j]));
      }
    }
  }
  const size_t end = privateCommit();
  ASSERT_GT(end, 0u);
  ASSERT_TRUE(std::isfinite(energy));
  ASSERT_GT(energy, 0.0001);
  ASSERT_EQ(processor.getLatencySamples(), 0);
  std::sort(elapsed.begin(), elapsed.end());
  const auto late = std::count_if(elapsed.begin(), elapsed.end(), [](double us) {
    return us > blockSize * 1.0e6 / rate;
  });
  std::printf("PROFILE,%s,%d,%zu,%zu,%zu,%zu,%.3f,%.3f,%.3f,%zu,%.7f,%d\n",
              name.toRawUTF8(), factor, initial, settled, end, elapsed.size(),
              elapsed[elapsed.size() / 2], elapsed[elapsed.size() * 99 / 100], elapsed.back(),
              static_cast<size_t>(late), peak, processor.getLatencySamples());
}
}  // namespace
#endif
