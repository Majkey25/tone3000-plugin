#include "../benchmark.h"
#include "BloodOversampler.h"
#include "ChainOversampler.h"

#include <complex>
#include <numbers>
#include <random>

namespace {
constexpr int kMaxFrames = 512;
constexpr double kRate = 48000;
constexpr double kTau = 2 * std::numbers::pi;

void require(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

struct Stereo {
  explicit Stereo(int n) : left(n), right(n) {}
  std::array<float*, 2> at(int offset = 0) {
    return {left.data() + offset, right.data() + offset};
  }
  std::vector<float> left, right;
};

Stereo noise(int n) {
  Stereo block(n);
  std::mt19937 rng(42);
  for (auto* ch : block.at())
    for (int i = 0; i < n; ++i)
      ch[i] = static_cast<float>(rng()) / 2147483648.0f - 1.0f;
  return block;
}

void compareSamples(Stereo& ref, Stereo& candidate, float& maxError) {
  for (int ch = 0; ch < 2; ++ch) {
    auto* a = ref.at()[ch];
    auto* b = candidate.at()[ch];
    for (size_t i = 0; i < ref.left.size(); ++i) {
      require(std::isfinite(a[i]) && std::isfinite(b[i]), "Non-finite output");
      maxError = std::max(maxError, std::abs(a[i] - b[i]));
    }
  }
}

// Compare both sides of each callback, including frames outside the active
// block and the untouched right channel of a mono island.
void verifyBlocks(int factor, int islandChannels, float& innerError, float& outerError) {
  ChainOversampler reference;
  BloodOversampler candidate;
  reference.prepare(factor, kMaxFrames);
  candidate.prepare(factor, kMaxFrames);
  require(candidate.getFactor() == reference.getFactor() &&
              candidate.isActive() == reference.isActive() &&
              candidate.getLatencySamples() == reference.getLatencySamples(),
          "Oversampling configuration mismatch");

  const int capacity = kMaxFrames * factor;
  auto input = noise(capacity);
  for (int frames : {1, 63, 512, 0, 257, 32, 127, 2, 511}) {
    // Drop and restore the right channel without advancing its filters.
    const int activeChannels = (islandChannels == 2 && frames == 63) ? 1 : islandChannels;
    if (frames == 32) {
      reference.reset();
      candidate.reset();
    }
    const auto run = [&](auto& os, Stereo& inner, Stereo& output) {
      auto in = input.at();
      auto out = output.at();
      int calls = 0;
      const auto capture = [&](float* const* src, float* const* dst, int n) {
        ++calls;
        require(n == (islandChannels ? frames : frames * factor), "Wrong callback size");
        for (int ch = 0; ch < (activeChannels ? activeChannels : 2); ++ch) {
          std::copy_n(src[ch], n, inner.at()[ch]);
          for (int i = 0; i < n; ++i)
            dst[ch][i] = src[ch][i] * (ch ? -0.5f : 0.75f);
        }
      };
      if (islandChannels) {
        os.processBaseRateIsland(out.data(), activeChannels, frames * factor,
                                 [&](float* const* p, int n) { capture(p, p, n); });
      } else {
        os.process(in.data(), out.data(), frames, capture);
      }
      require(calls == 1, "Wrong callback count");
    };
    Stereo refInner(capacity), bloodInner(capacity);
    Stereo refOut = input, bloodOut = input;
    run(reference, refInner, refOut);
    run(candidate, bloodInner, bloodOut);
    compareSamples(refInner, bloodInner, innerError);
    compareSamples(refOut, bloodOut, outerError);
  }
}

// The same hard clip and odd harmonics used in ChainOversamplerTest. Measure
// a coherent 16384-sample window after the startup transient. Real samples
// give equal power at a folded frequency and its original harmonic.
double aliasDb(const std::vector<float>& samples) {
  const auto power = [&](int harmonic) {
    std::complex<double> sum{};
    for (int i = 0; i < 16384; ++i)
      sum += double(samples[8192 + i]) * std::polar(1.0, kTau * harmonic * 1706 * i / 16384);
    return std::norm(sum);
  };
  double folded = 0;
  for (int harmonic = 5; harmonic <= 15; harmonic += 2)
    folded += power(harmonic);
  return 10 * std::log10(folded / power(1));
}

int peakIndex(const std::vector<float>& samples) {
  const auto peak = std::max_element(samples.begin(), samples.end(), [](float a, float b) {
    return std::abs(a) < std::abs(b);
  });
  return static_cast<int>(peak - samples.begin());
}

double verify(int factor) {
  float innerError = 0, outerError = 0;
  for (int channels : {0, 1, 2})
    verifyBlocks(factor, channels, innerError, outerError);

  // The left channel exercises nonlinear alias rejection. The right channel
  // carries a unit impulse to measure physical delay independently of PDC.
  constexpr int total = 8192 + 16384;
  const auto render = [=](auto& os) {
    os.prepare(factor, kMaxFrames);
    Stereo audio(total);
    for (int i = 0; i < total; ++i)
      audio.left[i] = 2.5f * static_cast<float>(std::sin(kTau * 4998.046875 * i / kRate));
    audio.right.front() = 1;
    for (int i = 0; i < total; i += kMaxFrames) {
      auto p = audio.at(i);
      os.process(p.data(), p.data(), kMaxFrames, [](float** in, float** out, int n) {
        for (int j = 0; j < n; ++j)
          out[0][j] = std::clamp(in[0][j], -1.0f, 1.0f);
      });
    }
    return audio;
  };
  ChainOversampler reference;
  BloodOversampler candidate;
  auto ref = render(reference);
  auto blood = render(candidate);
  compareSamples(ref, blood, outerError);
  const int lag = peakIndex(blood.right);
  const auto alias = aliasDb(blood.left);
  std::printf("CHECK,oversampling/%dx,inner_max=%.9g,output_max=%.9g,pdc=%d,"
              "impulse_peak=%d,alias_db=%.3f\n",
              factor, innerError, outerError, candidate.getLatencySamples(), lag, alias);
  require(std::max(innerError, outerError) <= (factor == 1 ? 0.0f : 1e-5f),
          "Oversampling sample mismatch");
  require(lag == peakIndex(ref.right), "Impulse alignment mismatch");
  require(std::isfinite(alias), "Invalid alias ratio");
  return alias;
}

void measure(int factor, int frames) {
  ChainOversampler reference;
  BloodOversampler candidate;
  reference.prepare(factor, frames);
  candidate.prepare(factor, frames);
  // ChainOversampler::prepare sizes each of its three vectors for stereo at
  // the top rate. Count the object and active audio storage for each fresh
  // instance. This excludes allocator overhead, spare capacity and runtime.
  const size_t refAudio = 3 * 2 * sizeof(float) * frames * factor;
  const size_t bloodAudio = candidate.audioBytes();
  std::printf("RESOURCE,oversampling/stereo/%dx,%d,cpp_object_bytes=%zu,blood_object_bytes=%zu,"
              "cpp_audio_bytes=%zu,blood_audio_bytes=%zu,cpp_total_bytes=%zu,blood_total_bytes=%zu\n",
              factor, frames, sizeof(reference), sizeof(candidate), refAudio, bloodAudio,
              sizeof(reference) + refAudio, sizeof(candidate) + bloodAudio);
  auto input = noise(32 * frames);
  Stereo output(frames);
  const auto run = [&](auto& os, int block) {
    auto in = input.at((block % 32) * frames);
    auto out = output.at();
    os.process(in.data(), out.data(), frames, [](float**, float**, int) {});
    return out[0][frames - 1] + out[1][frames - 1];
  };
  bench::compare("oversampling/stereo/" + std::to_string(factor) + "x", frames, kRate,
                 [&] { reference.reset(); }, [&] { candidate.reset(); },
                 [&](int block) { return run(reference, block); },
                 [&](int block) { return run(candidate, block); });
}
}  // namespace

int main() try {
  const auto baseline = verify(1);
  auto previous = baseline;
  for (int factor : {2, 4, 8}) {
    const auto alias = verify(factor);
    require(alias < previous - 3 || alias < -110, "Aliasing did not decrease");
    previous = alias;
  }
  require(previous < baseline - 20, "Insufficient alias rejection at 8x");
  for (int factor : {2, 4, 8})
    for (int frames : {32, 64, 128, 512})
      measure(factor, frames);
  return 0;
} catch (const std::exception& e) {
  std::fprintf(stderr, "Oversampling failed: %s\n", e.what());
  return 1;
}
