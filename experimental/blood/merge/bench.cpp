#include "../benchmark.h"
#include "BloodMerge.h"

#include <random>

namespace {
using Params = MergeMixerParams;
constexpr int kMax = 512;

void require(bool ok, const char* text) {
  if (!ok)
    throw std::runtime_error(text);
}

std::vector<float> noise(int n) {
  std::mt19937 rng(31);
  std::vector<float> samples(n);
  for (auto& sample : samples)
    sample = static_cast<float>(rng()) / 8589934592.0f - 0.25f;
  return samples;
}

void verify(double rate) {
  MergeMixer reference;
  BloodMerge candidate;
  reference.prepare(rate, kMax);
  candidate.prepare(rate, kMax);
  float maxError = 0;
  auto source = noise(2 * kMax);
  auto a = source, b = source;
  const auto compare = [&](const Params& params, int n, bool snap = false) {
    if (snap) {
      reference.snapTo(params);
      candidate.snapTo(params);
    }
    a = source;
    b = source;
    reference.process(a.data(), a.data() + kMax, n, params);
    candidate.process(b.data(), b.data() + kMax, n, params);
    require(reference.correlation() == candidate.correlation(), "Alignment meter mismatch");
    for (size_t i = 0; i < a.size(); ++i) {
      require(std::isfinite(a[i]) && std::isfinite(b[i]), "Non-finite merge sample");
      maxError = std::max(maxError, std::abs(a[i] - b[i]));
    }
  };

  compare({.stereoBus = true}, kMax, true);
  require(b == source, "Default hard pans must preserve both inputs");
  std::copy_n(source.begin(), kMax, source.begin() + kMax);
  compare({}, kMax, true);
  require(b == source, "Identical lanes must survive the mono sum");
  compare({.invertRight = true}, kMax, true);
  require(std::all_of(b.begin(), b.end(), [](float v) { return v == 0; }), "Polarity null failed");

  // A DC step should land on its exact target after 20 ms, even when
  // repeated across block boundaries. Exercise both sides of the endpoint.
  std::fill_n(source.begin(), kMax, 1.0f);
  std::fill_n(source.begin() + kMax, kMax, 0.0f);
  compare({}, 1, true);
  int remaining = static_cast<int>(std::floor(0.02 * rate));
  while (remaining > 1) {
    const int n = std::min(remaining - 1, 127);
    compare({.soloRight = true}, n);
    remaining -= n;
    require(b[n - 1] > 0 && b[n - 1] == b[kMax + n - 1], "Early ramp completion");
  }
  compare({.soloRight = true}, 17);
  require(b[0] == 0 && b[kMax] == 0, "Ramp missed its final sample");

  source = noise(2 * kMax);
  Params p{.balance = 0.21f, .panLeft = 0.34f, .panRight = 0.9f, .stereoBus = true};
  compare(p, kMax, true);
  // Overlapping retargets leave each entry with its own remaining duration.
  for (int i = 0; i < 128; ++i) {
    if (i % 5 == 0)
      p.panLeft = (i % 17) / 16.0f;
    if (i % 7 == 0)
      p.panRight = (i % 11) / 10.0f;
    if (i % 9 == 0)
      p.balance = (i % 13) / 12.0f;
    p.invertLeft = i % 23 < 7;
    p.invertRight = i % 31 < 3;
    p.soloLeft = i % 17 < 4;
    p.soloRight = i % 29 < 5;
    p.stereoBus = i % 13 < 9;
    p.alignEnabled = i >= 10 && i < 70;
    p.alignOffset = i < 35 ? 0.35f : 0.77f;
    constexpr int sizes[] = {1, 32, 127, 257, 512};
    compare(p, sizes[i % 5], i == 84);
  }
  std::printf("CHECK,merge,%.0f,max_error=%.9g,ramp_frames=%d\n", rate, maxError,
              static_cast<int>(std::floor(0.02 * rate)));
  require(maxError == 0, "Merge output differs from production");
}

void measure(const std::string& name, Params initial, bool automate, int frames) {
  constexpr double rate = 48000;
  MergeMixer reference;
  BloodMerge candidate;
  reference.prepare(rate, frames);
  candidate.prepare(rate, frames);
  // In-place mixers receive fresh, identical blocks. Refill outside timing.
  constexpr int blocks = 1024;
  const auto input = noise(blocks * frames * 2);
  auto work = input;
  std::array<Params, blocks> params;
  params.fill(initial);
  if (automate) {
    for (int i = 0; i < blocks; ++i) {
      const auto seconds = i * frames / rate;
      params[i].balance = static_cast<float>(0.5 + 0.2 * std::sin(5 * seconds));
      params[i].panLeft = static_cast<float>(0.3 + 0.25 * std::sin(7 * seconds));
    }
  }
  const auto reset = [&](auto& mixer) {
    work = input;
    mixer.snapTo(initial);
  };
  const auto run = [&](auto& mixer, int i) {
    const auto& p = params.at(static_cast<size_t>(i));
    auto* left = work.data() + 2 * frames * i;
    auto* right = left + frames;
    mixer.process(left, right, frames, p);
    return left[frames - 1] + right[frames - 1];
  };
  bench::compare("merge/" + name, frames, rate, [&] { reset(reference); },
                 [&] { reset(candidate); }, [&](int i) { return run(reference, i); },
                 [&](int i) { return run(candidate, i); });
}
} // namespace

int main() try {
  for (double rate : {48000., 96000., 192000., 384000.})
    verify(rate);
  std::printf("RESOURCE,merge,cpp_object_bytes=%zu,blood_object_bytes=%zu\n",
              sizeof(MergeMixer), sizeof(BloodMerge));
  Params pan{.balance = 0.45f, .panLeft = 0.2f, .panRight = 0.83f, .stereoBus = true};
  auto aligned = pan;
  aligned.alignEnabled = true;
  aligned.alignOffset = 0.62f;
  for (int frames : {32, 64, 128, 512}) {
    measure("mono", {}, false, frames);
    measure("stereo", {.stereoBus = true}, false, frames);
    measure("panned", pan, false, frames);
    measure("automated", pan, true, frames);
    measure("aligned", aligned, false, frames);
  }
  return 0;
} catch (const std::exception& e) {
  std::fprintf(stderr, "Merge failed: %s\n", e.what());
  return 1;
}
