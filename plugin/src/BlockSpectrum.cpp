#include "BlockSpectrum.h"
#include <algorithm>
#include <cmath>
#include <thread>

namespace {
// A reader whose window was overwritten (or reset) mid-copy retries this many
// times before skipping the analysis (the display then holds its last frame).
// A collision needs the audio thread to push more than kRingSize - kFftSize
// samples, or reset the ring, while the 2048-sample copy is in progress, so
// one retry almost always succeeds.
constexpr int kCaptureAttempts = 4;
}  // namespace

// ####################
// SHARED ANALYZER
// ####################
BlockSpectrum::Analyzer::Analyzer() {
  for (int i = 0; i < kRingSize; ++i) {
    ring0[static_cast<size_t>(i)].store(0.0f, std::memory_order_relaxed);
    ring1[static_cast<size_t>(i)].store(0.0f, std::memory_order_relaxed);
  }
  fftData.resize(kFftSize * 2, 0.0f);
  fftData1.resize(kFftSize * 2, 0.0f);
  smoothedDb.resize(kNumBins, kMinDb);

  windowTable.resize(kFftSize);
  for (int i = 0; i < kFftSize; ++i)
    windowTable[static_cast<size_t>(i)] =
        0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * static_cast<float>(i) /
                                static_cast<float>(kFftSize - 1)));
}

// Writer side. Seqlock: layoutSeq goes odd, the release fence orders that
// ahead of every store below, and the final even store publishes the cleared
// ring. A reader that copies any slot this reset wrote, or reads the new
// layout or rate, sees layoutSeq move and discards its copy, so no analysis
// ever pairs a new rate/layout with old samples (or the reverse).
void BlockSpectrum::Analyzer::resetRing(bool newIndependentLayout,
                                        double newSampleRate) noexcept {
  const std::uint32_t seq = layoutSeq.load(std::memory_order_relaxed);
  layoutSeq.store(seq + 1, std::memory_order_relaxed);
  std::atomic_thread_fence(std::memory_order_release);
  for (size_t i = 0; i < static_cast<size_t>(kRingSize); ++i) {
    ring0[i].store(0.0f, std::memory_order_relaxed);
    ring1[i].store(0.0f, std::memory_order_relaxed);
  }
  independentLayout.store(newIndependentLayout, std::memory_order_relaxed);
  sampleRate.store(newSampleRate, std::memory_order_relaxed);
  layoutSeq.store(seq + 2, std::memory_order_release);
}

void BlockSpectrum::Analyzer::prepare(double newSampleRate) noexcept {
  resetRing(independentLayout.load(std::memory_order_relaxed),
            newSampleRate > 0.0 ? newSampleRate : 48000.0);
}

void BlockSpectrum::Analyzer::setEnabled(bool shouldBeEnabled) noexcept {
  if (shouldBeEnabled) {
    // A fresh opening must not show the audio of the previous one: bump the
    // sequence *before* publishing `enabled`, so the first push the audio
    // thread makes for this opening already sees it and clears the ring.
    if (!enabled.load(std::memory_order_acquire))
      enableSeq.fetch_add(1, std::memory_order_release);
    enabled.store(true, std::memory_order_release);
  } else {
    enabled.store(false, std::memory_order_release);
  }
}

void BlockSpectrum::Analyzer::push(const float* ch0, const float* ch1OrNull, int numSamples,
                                   bool independent) noexcept {
  independent = independent && ch1OrNull != nullptr;

  // Rig or opening changed: what the ring holds no longer describes the
  // signal (a mono sum where channel 1 should be, a stale second channel,
  // the previous opening's audio). Start over from silence.
  const std::uint32_t seq = enableSeq.load(std::memory_order_acquire);
  if (seq != enableSeqSeen.load(std::memory_order_relaxed) ||
      independent != independentLayout.load(std::memory_order_relaxed)) {
    resetRing(independent, sampleRate.load(std::memory_order_relaxed));
    enableSeqSeen.store(seq, std::memory_order_release);
  }

  if (ch0 == nullptr || numSamples <= 0)
    return;
  // Only the newest kRingSize samples can survive a push; skip the rest
  // rather than write slots twice (oversampled chains at large host blocks
  // can exceed the ring).
  if (numSamples > kRingSize) {
    const int skip = numSamples - kRingSize;
    ch0 += skip;
    if (ch1OrNull != nullptr)
      ch1OrNull += skip;
    numSamples = kRingSize;
  }

  const std::uint32_t start = written.load(std::memory_order_relaxed);
  const std::uint32_t end = start + static_cast<std::uint32_t>(numSamples);
  // Claim before writing: a reader that copies one of these slots is then
  // guaranteed to see the claim (fence-to-fence) and discard its copy.
  claimed.store(end, std::memory_order_relaxed);
  std::atomic_thread_fence(std::memory_order_release);
  constexpr std::uint32_t mask = static_cast<std::uint32_t>(kRingSize - 1);
  for (int i = 0; i < numSamples; ++i) {
    const auto slot = static_cast<size_t>((start + static_cast<std::uint32_t>(i)) & mask);
    if (independent) {
      ring0[slot].store(ch0[i], std::memory_order_relaxed);
      ring1[slot].store(ch1OrNull[i], std::memory_order_relaxed);
    } else {
      ring0[slot].store(ch1OrNull != nullptr ? 0.5f * (ch0[i] + ch1OrNull[i]) : ch0[i],
                        std::memory_order_relaxed);
    }
  }
  written.store(end, std::memory_order_release);
}

// Copy the most recent kFftSize samples, windowed, into fftData (and
// fftData1 when independent). Valid only if no slot in the window was
// rewritten during the copy and no reset/prepare overlapped it.
bool BlockSpectrum::Analyzer::captureWindow(Capture& out) {
  constexpr std::uint32_t mask = static_cast<std::uint32_t>(kRingSize - 1);
  for (int attempt = 0; attempt < kCaptureAttempts; ++attempt) {
    const std::uint32_t seqBefore = layoutSeq.load(std::memory_order_acquire);
    if ((seqBefore & 1u) != 0u) {
      std::this_thread::yield();
      continue;
    }
    const std::uint32_t end = written.load(std::memory_order_acquire);
    const bool independent = independentLayout.load(std::memory_order_relaxed);
    const double rate = sampleRate.load(std::memory_order_relaxed);

    const std::uint32_t start = end - static_cast<std::uint32_t>(kFftSize);
    for (int i = 0; i < kFftSize; ++i) {
      const auto slot = static_cast<size_t>((start + static_cast<std::uint32_t>(i)) & mask);
      const float w = windowTable[static_cast<size_t>(i)];
      fftData[static_cast<size_t>(i)] = ring0[slot].load(std::memory_order_relaxed) * w;
      if (independent)
        fftData1[static_cast<size_t>(i)] = ring1[slot].load(std::memory_order_relaxed) * w;
    }

    std::atomic_thread_fence(std::memory_order_acquire);
    const std::uint32_t claim = claimed.load(std::memory_order_relaxed);
    const std::uint32_t seqAfter = layoutSeq.load(std::memory_order_relaxed);
    // The window is samples [end - kFftSize, end). A push that reached past
    // end + (kRingSize - kFftSize) wrapped onto its oldest slots.
    const bool overwritten =
        claim - end > static_cast<std::uint32_t>(kRingSize - kFftSize);
    if (seqBefore == seqAfter && !overwritten) {
      out.layoutSeq = seqBefore;
      out.independent = independent;
      out.sampleRate = rate;
      return true;
    }
  }
  tornWindows.fetch_add(1, std::memory_order_relaxed);
  return false;
}

void BlockSpectrum::Analyzer::analyzeLocked() {
  // Re-enabled, but the audio thread has not acknowledged it yet: the ring
  // still holds the previous opening's audio. Show the floor meanwhile.
  if (enableSeq.load(std::memory_order_acquire) !=
      enableSeqSeen.load(std::memory_order_acquire)) {
    std::fill(smoothedDb.begin(), smoothedDb.end(), kMinDb);
    hasAnalyzed = false;
    return;
  }

  Capture cap;
  if (!captureWindow(cap))
    return;  // hold the last frame; the next poll tries again

  // A reset (prepare / rig change / re-open) since the last analysis: the
  // smoothed display described a signal that is gone. Restart at the floor.
  if (!hasAnalyzed || cap.layoutSeq != smoothedLayoutSeq) {
    std::fill(smoothedDb.begin(), smoothedDb.end(), kMinDb);
    smoothedLayoutSeq = cap.layoutSeq;
    hasAnalyzed = true;
  }

  std::fill(fftData.begin() + kFftSize, fftData.end(), 0.0f);
  fft.performRealOnlyForwardTransform(fftData.data());
  if (cap.independent) {
    std::fill(fftData1.begin() + kFftSize, fftData1.end(), 0.0f);
    fft.performRealOnlyForwardTransform(fftData1.data());
  }

  // Hann coherent gain is 0.5; 2/N for single-sided amplitude → 4/N overall.
  const float ampScale = 4.0f / static_cast<float>(kFftSize);
  const double binHz = cap.sampleRate / static_cast<double>(kFftSize);
  const double logRatio = std::log(kMaxFreqHz / kMinFreqHz);
  const bool independent = cap.independent;

  // Per FFT bin: the one spectrum, or the louder of the two channels'
  // (dual mono shows whatever is in excess on either side).
  auto magnitudeAt = [&](int fftBin) -> float {
    fftBin = juce::jlimit(0, kFftSize / 2 - 1, fftBin);
    auto magnitude = [fftBin](const std::vector<float>& data) {
      const float re = data[static_cast<size_t>(fftBin * 2)];
      const float im = data[static_cast<size_t>(fftBin * 2 + 1)];
      return std::sqrt(re * re + im * im);
    };
    const float m = magnitude(fftData);
    return independent ? std::max(m, magnitude(fftData1)) : m;
  };

  for (int i = 0; i < kNumBins; ++i) {
    // Log-spaced bin edges matching the EQ graph's x axis.
    const double f0 = kMinFreqHz * std::exp(logRatio * static_cast<double>(i) / kNumBins);
    const double f1 = kMinFreqHz * std::exp(logRatio * static_cast<double>(i + 1) / kNumBins);
    const int b0 = static_cast<int>(std::ceil(f0 / binHz));
    const int b1 = static_cast<int>(std::floor(f1 / binHz));

    float magnitude;
    if (b1 >= b0) {
      // Peak across the covered FFT bins reads better than the average for
      // narrow-band content (a plain average buries resonances).
      magnitude = 0.0f;
      for (int b = b0; b <= b1; ++b)
        magnitude = std::max(magnitude, magnitudeAt(b));
    } else {
      // Output bin narrower than one FFT bin (low frequencies): interpolate.
      const double exact = (f0 + f1) * 0.5 / binHz;
      const int lower = static_cast<int>(exact);
      const float frac = static_cast<float>(exact - lower);
      magnitude = magnitudeAt(lower) * (1.0f - frac) + magnitudeAt(lower + 1) * frac;
    }

    const float amplitude = magnitude * ampScale;
    const float db = amplitude > 1.0e-9f
                         ? juce::jlimit(kMinDb, 0.0f, 20.0f * std::log10(amplitude))
                         : kMinDb;

    // Fast attack, slow release: classic analyzer ballistics at ~30 Hz polling.
    float& smoothed = smoothedDb[static_cast<size_t>(i)];
    const float coeff = db > smoothed ? 0.7f : 0.18f;
    smoothed += (db - smoothed) * coeff;
  }
}

namespace {
juce::var binsToVar(const std::array<float, BlockSpectrum::kNumBins>& db) {
  juce::Array<juce::var> bins;
  bins.ensureStorageAllocated(BlockSpectrum::kNumBins);
  for (const float v : db)
    bins.add(static_cast<double>(v));
  return juce::var(bins);
}
}  // namespace

juce::var BlockSpectrum::Analyzer::getSpectrum() {
  std::array<float, kNumBins> out{};
  {
    std::lock_guard<std::mutex> lock(analysisMutex);
    const auto now = static_cast<juce::int64>(juce::Time::getMillisecondCounter());
    // A cached frame only describes the same opening, rate and layout.
    const bool reset = enableSeq.load(std::memory_order_acquire) !=
                           enableSeqSeen.load(std::memory_order_acquire) ||
                       layoutSeq.load(std::memory_order_acquire) != smoothedLayoutSeq;
    if (reset || !hasAnalyzed || now - lastAnalysisMs >= kAnalysisIntervalMs) {
      lastAnalysisMs = now;
      analyzeLocked();
    }
    std::copy(smoothedDb.begin(), smoothedDb.end(), out.begin());
  }
  return binsToVar(out);
}

juce::var BlockSpectrum::Analyzer::analyzeNow() {
  std::array<float, kNumBins> out{};
  {
    std::lock_guard<std::mutex> lock(analysisMutex);
    lastAnalysisMs = static_cast<juce::int64>(juce::Time::getMillisecondCounter());
    analyzeLocked();
    std::copy(smoothedDb.begin(), smoothedDb.end(), out.begin());
  }
  return binsToVar(out);
}

// ####################
// BLOCK FACADE
// ####################
BlockSpectrum::BlockSpectrum() : analyzer(std::make_shared<Analyzer>()) {}
