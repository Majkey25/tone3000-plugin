#pragma once
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

/**
 * Per-block spectrum analyzer for the EQ editor backdrop.
 *
 * Same threading pattern as TunerDetector: the audio thread copies the block's
 * post-EQ output into a lock-free ring buffer, but only while `enabled` is
 * set, i.e. only while a UI EQ view for this block is actually open. All FFT /
 * smoothing work happens lazily on the message thread inside getSpectrum()
 * (polled by the UI's SpectrumFeed), throttled by a small cache interval.
 *
 * getSpectrum() returns kNumBins floats in dB (clamped kMinDb..0),
 * log-spaced from kMinFreqHz to kMaxFreqHz, the exact frequency mapping the
 * EQ graph uses for its x axis, so the UI can plot bins at uniform x spacing.
 * Constants are mirrored in plugin/ui/services/SpectrumFeed.h.
 *
 * Threading and lifetime. Everything lives in a shared Analyzer, so the
 * analysis never has to run under the lock that keeps the owning ChainBlock
 * alive (the processor's chainMutex, which the audio thread also takes):
 * copy share() under that lock (one refcount increment, no allocation),
 * release the lock, then call Analyzer::getSpectrum(). A block deleted in the
 * meantime only drops its own reference; the analysis finishes on memory the
 * caller still owns.
 *
 *  - Writers: pushSamples (audio thread) and prepare (message thread). They
 *    must not run concurrently with each other; the processor serializes them
 *    with chainMutex (prepare runs under it, or before audio starts).
 *  - setEnabled / isEnabled: any thread, lock-free.
 *  - Readers (getSpectrum / analyzeNow): any thread, any number, lock-free
 *    with respect to the writers. The ring is atomic samples read through a
 *    sequence check, so a read never races a write: a window overwritten or
 *    reset while being copied is detected and retried, never analyzed.
 *    Readers serialize among themselves on the analyzer's own mutex, which
 *    the audio thread never touches.
 *
 * The ring is cleared (and the display's smoothing restarted from the floor)
 * whenever its contents would no longer describe the current signal: on
 * prepare (sample-rate change), when the channel layout flips between mono
 * sum and independent channels (stereo/dual-mono rig change), and when the
 * analyzer is re-enabled after being closed. Until the audio thread has
 * written to a re-enabled analyzer, readers report the floor rather than the
 * stale audio of its previous opening.
 */
class BlockSpectrum {
public:
  static constexpr int kNumBins = 64;
  static constexpr float kMinDb = -100.0f;
  static constexpr double kMinFreqHz = 20.0;
  static constexpr double kMaxFreqHz = 20000.0;

  static constexpr int kRingSize = 1 << 12;   // 4096 samples
  static constexpr int kFftOrder = 11;        // 2048-point FFT
  static constexpr int kFftSize = 1 << kFftOrder;
  static constexpr int kAnalysisIntervalMs = 30;

  /** The shared state: ring (written by the audio thread) and analysis
      (run by readers). See the class comment for the threading contract. */
  class Analyzer {
  public:
    Analyzer();
    Analyzer(const Analyzer&) = delete;
    Analyzer& operator=(const Analyzer&) = delete;

    /** Reader. Returns a var array of kNumBins dB values, re-analyzing at
        most every kAnalysisIntervalMs. Allocates (the var); never call it
        while holding a lock the audio thread takes. */
    juce::var getSpectrum();

    /** Reader. Like getSpectrum but analyzes unconditionally (no throttle).
        For tests and diagnostics. */
    juce::var analyzeNow();

    /** Reader. How many analyses were skipped because the audio thread
        overwrote or reset the window while it was being copied (each is
        retried a few times first). Diagnostics / tests. */
    std::uint32_t tornWindowCount() const { return tornWindows.load(std::memory_order_relaxed); }

  private:
    friend class BlockSpectrum;

    // Writer side (serialized: audio thread / prepare).
    void prepare(double newSampleRate) noexcept;
    void push(const float* ch0, const float* ch1OrNull, int numSamples, bool independent) noexcept;
    void resetRing(bool newIndependentLayout, double newSampleRate) noexcept;

    // Any thread.
    void setEnabled(bool shouldBeEnabled) noexcept;

    // Reader side, under analysisMutex.
    struct Capture {
      std::uint32_t layoutSeq = 0;
      bool independent = false;
      double sampleRate = 48000.0;
    };
    bool captureWindow(Capture& out);
    void analyzeLocked();

    using Ring = std::array<std::atomic<float>, kRingSize>;
    static_assert(std::atomic<float>::is_always_lock_free, "ring samples must be lock-free");
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "counters must be lock-free");

    // ring0: the mono sum, or channel 0 when independent; ring1: channel 1,
    // only written when independent. `written` counts samples (mod 2^32) and
    // serves both rings (they always advance together); `claimed` is raised
    // to the end of a push *before* its slots are written, so a reader can
    // tell whether a slot it copied was overwritten under it. `layoutSeq` is
    // odd while the ring is being reset and bumps on every reset.
    Ring ring0, ring1;
    std::atomic<std::uint32_t> written{0};
    std::atomic<std::uint32_t> claimed{0};
    std::atomic<std::uint32_t> layoutSeq{0};
    std::atomic<bool> independentLayout{false};
    std::atomic<double> sampleRate{48000.0};
    std::atomic<bool> enabled{false};
    // Bumped by every false -> true enable; the audio thread acknowledges it
    // (with a ring reset) on its next push.
    std::atomic<std::uint32_t> enableSeq{0};
    std::atomic<std::uint32_t> enableSeqSeen{0};
    std::atomic<std::uint32_t> tornWindows{0};

    // Reader-only scratch + smoothed output.
    std::mutex analysisMutex;
    juce::dsp::FFT fft{kFftOrder};
    std::vector<float> windowTable;   // Hann
    std::vector<float> fftData;       // 2 * kFftSize
    std::vector<float> fftData1;      // 2 * kFftSize, channel 1 when independent
    std::vector<float> smoothedDb;    // kNumBins
    juce::int64 lastAnalysisMs = 0;
    bool hasAnalyzed = false;
    std::uint32_t smoothedLayoutSeq = 0;
  };

  BlockSpectrum();
  BlockSpectrum(const BlockSpectrum&) = delete;
  BlockSpectrum& operator=(const BlockSpectrum&) = delete;

  /** Writer (see the class comment). Clears the ring and restarts the
      display for the new rate. */
  void prepare(double sampleRate) { analyzer->prepare(sampleRate); }

  void setEnabled(bool shouldBeEnabled) { analyzer->setEnabled(shouldBeEnabled); }
  bool isEnabled() const { return analyzer->enabled.load(std::memory_order_relaxed); }

  /** Real-time thread; no allocation, no locks. Default: mono-sums up to two
      channels into one ring (the channels carry the same mono chain signal,
      or the stereo image of one). `independent` (dual mono: two different
      takes) keeps each channel in its own ring instead, and the analysis
      shows the per-bin maximum of the two spectra: whatever is in excess on
      either side, like the peak meters, rather than a sum that can hide one
      take's resonance behind the other or cancel out-of-phase content. A
      flip between the two layouts clears the ring, so a window never mixes
      the two (or analyzes a stale second channel). */
  void pushSamples(const float* ch0, const float* ch1OrNull, int numSamples,
                   bool independent = false) {
    analyzer->push(ch0, ch1OrNull, numSamples, independent);
  }

  /** The shared analyzer. Copy it under the lock that keeps this block alive
      (no allocation), then analyze after releasing that lock. */
  std::shared_ptr<Analyzer> share() const noexcept { return analyzer; }

  /** Reader. Shorthand for share()->getSpectrum(); only for callers that do
      not hold a lock the audio thread needs. */
  juce::var getSpectrum() { return analyzer->getSpectrum(); }

private:
  // Created once with the block (message thread), never reseated: the audio
  // thread dereferences it without synchronization.
  const std::shared_ptr<Analyzer> analyzer;
};
