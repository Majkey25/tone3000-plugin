// Pins that a block's EQ and spectrum analyzer are designed for the *chain*
// rate (48 kHz × oversampling factor) no matter how the block entered the
// chain (issue #212). A block added mid-session (loadTone, i.e. every browser
// add and local file load) that kept BlockEq's default 48 kHz would land
// every band at freq × factor inside an oversampled chain: a bell dialed in
// at 250 Hz would boost 1 kHz at ×4, 500 Hz at ×2, and snap back to 250 Hz
// on the next prepareToPlay. Blocks also arrive through state restore
// (presets, undo, DAW state), the origin every other chain test seeds
// through; both origins are exercised here.
#include "BlockSpectrum.h"
#include "chain_test_helpers.h"

#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {
constexpr int kBlock = 512;

// The bell under test, and a probe two octaves above it: far enough that a
// Q 2 bell is flat there, and exactly where a 250 Hz design lands at ×4.
constexpr double kBellHz = 250.0;
constexpr double kBellGainDb = 15.0;
constexpr double kBellQ = 2.0;
constexpr double kFarHz = 1000.0;

// Integer cycles of both probe tones at kFs, so Goertzel reads them cleanly.
constexpr int kProbeBlocks = 48;

enum class BlockOrigin { Restore, LoadTone };

const char* name(BlockOrigin origin) {
  return origin == BlockOrigin::Restore ? "restore" : "loadTone";
}

// Oversampling as a host sets it: factor 1 = off; 2/4/8 = osFactor choice
// index 0/1/2 (normalized over the three choices).
void setOversampling(TONE3000Processor& proc, int factor) {
  const bool on = factor > 1;
  proc.parameters.getParameter("osEnabled")->setValueNotifyingHost(on ? 1.0f : 0.0f);
  if (on) {
    const int choiceIndex = factor == 2 ? 0 : factor == 4 ? 1 : 2;
    proc.parameters.getParameter("osFactor")->setValueNotifyingHost(choiceIndex / 2.0f);
  }
}

// A prepared processor with one fully-wet cab IR block. The oversampling
// factor is in force *before* the block arrives, so the block has to meet
// the chain rate on its own. Returns the block's id.
std::string rigWithOneBlock(ChainTestProcessor& proc, BlockOrigin origin, int osFactor) {
  proc.setPlayConfigDetails(2, 2, kFs, kBlock);
  setOversampling(proc, osFactor);
  proc.prepareToPlay(kFs, kBlock);

  std::string blockId;
  if (origin == BlockOrigin::Restore) {
    seedStereoChains(proc, {"blk-a"}, {});
    blockId = "blk-a";
  } else {
    const juce::var res =
        proc.loadLocalTone("cab-ir-test", filesOf({testFileEntry("cab-ir-test.wav")}));
    EXPECT_TRUE(res["error"].isVoid()) << res["error"].toString().toStdString();
    blockId = res["blockId"].toString().toStdString();
  }
  EXPECT_FALSE(blockId.empty());
  EXPECT_TRUE(waitForChainLoaded(proc)) << "block never finished loading from cache";
  EXPECT_TRUE(proc.setBlockParam(blockId, "mix", 1.0));  // the EQ shapes everything we hear
  return blockId;
}

// (`far`/`near` are legacy empty macros in <windows.h>; avoid them as names.)
std::vector<float> twoTone(int frames) {
  auto probe = makeSine(frames, kBellHz, 0.15f);
  const auto upper = makeSine(frames, kFarHz, 0.15f);
  for (size_t i = 0; i < probe.size(); ++i)
    probe[i] += upper[i];
  return probe;
}

struct ProbeLevels {
  double atBellHzDb, atFarHzDb;
};

// Output level at both probe frequencies, through a block whose band 2 is
// either flat (default) or the bell under test.
ProbeLevels measure(BlockOrigin origin, int osFactor, bool withBell) {
  ChainTestProcessor proc;
  const std::string blockId = rigWithOneBlock(proc, origin, osFactor);
  if (withBell)
    EXPECT_TRUE(proc.setBlockEqBand(blockId, 2, eqBandVar("bell", kBellHz, kBellGainDb, kBellQ)));
  letAudioGoIdle();

  // Smoothers and fades only advance on real audio: converge them first.
  processStereo(proc, twoTone(20 * kBlock));
  const auto [outL, outR] = processStereo(proc, twoTone(kProbeBlocks * kBlock));
  juce::ignoreUnused(outR);
  return {db(goertzelPower(outL, kBellHz)), db(goertzelPower(outL, kFarHz))};
}
}  // namespace

// Two full runs per rig, flat vs. bell, everything else identical, so the
// difference is the EQ's own response: +15 dB at the bell's frequency and
// nothing two octaves up. A stale 48 kHz design fails both at once (at ×4
// the two readings swap; at ×2 both sit on the skirt of a 500 Hz bell).
TEST(EqChainRateTest, BellLandsOnItsFrequencyHoweverTheBlockArrived) {
  for (const BlockOrigin origin : {BlockOrigin::Restore, BlockOrigin::LoadTone}) {
    for (const int osFactor : {1, 2, 4}) {
      SCOPED_TRACE(std::string(name(origin)) + " block, oversampling x" +
                   std::to_string(osFactor));
      const ProbeLevels flat = measure(origin, osFactor, /*withBell=*/false);
      const ProbeLevels bell = measure(origin, osFactor, /*withBell=*/true);

      EXPECT_NEAR(bell.atBellHzDb - flat.atBellHzDb, kBellGainDb, 1.0)
          << "the bell missed its own frequency";
      EXPECT_NEAR(bell.atFarHzDb - flat.atFarHzDb, 0.0, 1.0)
          << "the bell moved a frequency two octaves away";
    }
  }
}

// The analyzer backdrop maps FFT bins to Hz with the same rate (a stale
// 48 kHz mapping draws a 1 kHz tone at 250 Hz under ×4), so it has to meet
// the chain rate on the same paths. Checked on the mid-session origin, the
// one that does not pass through prepareToPlay.
TEST(EqChainRateTest, AnalyzerPeaksAtTheToneFrequencyForMidSessionBlock) {
  ChainTestProcessor proc;
  const std::string blockId = rigWithOneBlock(proc, BlockOrigin::LoadTone, 4);
  ASSERT_TRUE(proc.setBlockSpectrumEnabled(blockId, true));
  letAudioGoIdle();
  processStereo(proc, makeSine(kProbeBlocks * kBlock, kFarHz, 0.25f));

  // Analyzer ballistics: analyses are throttled to ~30 ms and the display
  // attacks from the floor over a few of them.
  juce::var spectrum;
  for (int poll = 0; poll < 8; ++poll) {
    juce::Thread::sleep(35);
    spectrum = proc.getBlockSpectrum(blockId);
  }
  const auto* bins = spectrum.getArray();
  ASSERT_NE(bins, nullptr);
  ASSERT_EQ(bins->size(), BlockSpectrum::kNumBins);

  int peakBin = 0;
  for (int i = 1; i < bins->size(); ++i)
    if (static_cast<double>((*bins)[i]) > static_cast<double>((*bins)[peakBin]))
      peakBin = i;

  // Centre of that bin on the analyzer's log axis (see BlockSpectrum).
  const double logRatio = std::log(BlockSpectrum::kMaxFreqHz / BlockSpectrum::kMinFreqHz);
  const double peakHz =
      BlockSpectrum::kMinFreqHz * std::exp(logRatio * (peakBin + 0.5) / BlockSpectrum::kNumBins);
  // One analyzer bin is ~0.16 octave wide; allow a neighbour.
  EXPECT_NEAR(std::log2(peakHz / kFarHz), 0.0, 0.25)
      << "analyzer peak drawn at " << peakHz << " Hz for a " << kFarHz << " Hz tone";
}

// ####################
// ANALYZER THREADING / LIFETIME / RESETS
// ####################
// The analysis (FFT + the var it returns) runs outside chainMutex on a
// shared analyzer that outlives its block, over a ring the audio thread
// writes lock-free. These pin what that design must still guarantee: a
// read never analyzes a torn, stale or mixed-layout window, the display
// restarts on rate / rig / re-open, and a poll racing a block removal is
// safe. Run under TSan/ASan for the full value of the concurrency tests.
namespace {
using Analyzer = BlockSpectrum::Analyzer;

// The analyzer bin (log axis, see BlockSpectrum) that `hz` falls in.
int analyzerBinOf(double hz) {
  const double logRatio = std::log(BlockSpectrum::kMaxFreqHz / BlockSpectrum::kMinFreqHz);
  const int bin = static_cast<int>(std::floor(std::log(hz / BlockSpectrum::kMinFreqHz) /
                                              logRatio * BlockSpectrum::kNumBins));
  return juce::jlimit(0, BlockSpectrum::kNumBins - 1, bin);
}

std::vector<float> binsOf(const juce::var& spectrum) {
  std::vector<float> out;
  if (const auto* arr = spectrum.getArray())
    for (const auto& v : *arr)
      out.push_back(static_cast<float>(static_cast<double>(v)));
  return out;
}

// Several unthrottled analyses, so the fast-attack ballistics settle.
std::vector<float> settle(Analyzer& analyzer, int polls = 8) {
  juce::var spectrum;
  for (int i = 0; i < polls; ++i)
    spectrum = analyzer.analyzeNow();
  return binsOf(spectrum);
}

float levelAt(const std::vector<float>& bins, double hz) {
  return bins.at(static_cast<size_t>(analyzerBinOf(hz)));
}

bool allAtFloor(const std::vector<float>& bins) {
  if (bins.size() != static_cast<size_t>(BlockSpectrum::kNumBins))
    return false;
  for (const float v : bins)
    if (v != BlockSpectrum::kMinDb)
      return false;
  return true;
}

// Push `in0` / `in1` (in1 may be empty: one channel) in host-like blocks.
void pushBlocks(BlockSpectrum& spectrum, const std::vector<float>& in0,
                const std::vector<float>& in1, bool independent, int blockSize = 512) {
  const int total = static_cast<int>(in0.size());
  for (int off = 0; off < total; off += blockSize) {
    const int n = std::min(blockSize, total - off);
    spectrum.pushSamples(in0.data() + off, in1.empty() ? nullptr : in1.data() + off, n,
                         independent);
  }
}

std::vector<float> silence(int frames) { return std::vector<float>(static_cast<size_t>(frames)); }

constexpr double kLowHz = 200.0;
constexpr double kHighHz = 3000.0;
constexpr double kToneHz = 1000.0;
constexpr float kLoudDb = -40.0f;   // a 0.25..0.5 amplitude tone reads well above this
constexpr float kGoneDb = -80.0f;   // what is not in the window must read below this
}  // namespace

// The handle taken under the chain lock keeps the analysis valid after the
// block (and its BlockSpectrum) is destroyed: no dangling pointer.
TEST(BlockSpectrumTest, SharedAnalyzerOutlivesItsBlock) {
  auto spectrum = std::make_unique<BlockSpectrum>();
  spectrum->prepare(kFs);
  spectrum->setEnabled(true);
  pushBlocks(*spectrum, makeSine(8192, kToneHz, 0.5f), {}, false);

  std::shared_ptr<Analyzer> analyzer = spectrum->share();
  ASSERT_EQ(analyzer.use_count(), 2);
  spectrum.reset();  // the block goes away mid-poll
  ASSERT_EQ(analyzer.use_count(), 1);

  const auto bins = settle(*analyzer);
  ASSERT_EQ(bins.size(), static_cast<size_t>(BlockSpectrum::kNumBins));
  EXPECT_GT(levelAt(bins, kToneHz), kLoudDb);
}

// Sample-rate change: the ring and the display restart, and the new rate
// maps bins (a stale 48 kHz mapping draws a 1 kHz tone at 500 Hz at 96 kHz).
TEST(BlockSpectrumTest, PrepareClearsRingAndDisplayAndAdoptsTheNewRate) {
  BlockSpectrum spectrum;
  spectrum.prepare(kFs);
  spectrum.setEnabled(true);
  pushBlocks(spectrum, makeSine(8192, kToneHz, 0.5f), {}, false);
  auto analyzer = spectrum.share();
  ASSERT_GT(levelAt(settle(*analyzer), kToneHz), kLoudDb);

  spectrum.prepare(2.0 * kFs);
  EXPECT_TRUE(allAtFloor(binsOf(analyzer->analyzeNow())))
      << "the previous rate's audio (or smoothing) survived prepare";

  pushBlocks(spectrum, makeSine(8192, kToneHz, 0.5f, 2.0 * kFs), {}, false);
  const auto bins = settle(*analyzer);
  EXPECT_GT(levelAt(bins, kToneHz), kLoudDb);
  EXPECT_LT(levelAt(bins, kToneHz / 2.0), levelAt(bins, kToneHz) - 20.0f)
      << "bins still mapped at the old rate";
}

// Mono -> dual mono: channel 1's ring was last written during an earlier
// dual-mono stretch. Without a reset the window would max() that stale take
// into today's spectrum.
TEST(BlockSpectrumTest, SwitchingToIndependentChannelsDropsTheStaleSecondChannel) {
  BlockSpectrum spectrum;
  spectrum.prepare(kFs);
  spectrum.setEnabled(true);
  auto analyzer = spectrum.share();

  // An earlier dual-mono stretch: channel 1 carries a loud high tone.
  pushBlocks(spectrum, silence(4096), makeSine(4096, kHighHz, 0.5f), true);
  // Back to mono for a while (channel 1's ring untouched).
  const auto low = makeSine(4096, kLowHz, 0.5f);
  pushBlocks(spectrum, low, low, false);
  ASSERT_LT(levelAt(settle(*analyzer), kHighHz), kGoneDb);
  // Dual mono again, for less than one FFT window.
  // A half-filled FFT window contains the onset of the low tone, which
  // leaks into other bins. Compare to exactly that onset in a fresh ring.
  BlockSpectrum fresh;
  fresh.prepare(kFs);
  fresh.setEnabled(true);
  for (auto* subject : {&spectrum, &fresh})
    pushBlocks(*subject, makeSine(1024, kLowHz, 0.5f), silence(1024), true);

  const auto bins = settle(*analyzer);
  EXPECT_EQ(bins, settle(*fresh.share()))
      << "a stale take from an earlier dual-mono stretch reappeared";
  EXPECT_GT(levelAt(bins, kLowHz), kLoudDb);
}

// Dual mono -> mono: the ring held channel 0 alone, not the mono sum; the
// flip restarts it so the window never mixes the two layouts.
TEST(BlockSpectrumTest, SwitchingToMonoSumRestartsTheRing) {
  BlockSpectrum spectrum;
  spectrum.prepare(kFs);
  spectrum.setEnabled(true);
  auto analyzer = spectrum.share();

  const auto high = makeSine(4096, kHighHz, 0.5f);
  pushBlocks(spectrum, high, high, true);
  ASSERT_GT(levelAt(settle(*analyzer), kHighHz), kLoudDb);

  pushBlocks(spectrum, silence(1024), silence(1024), false);
  EXPECT_TRUE(allAtFloor(settle(*analyzer)))
      << "audio from the other channel layout leaked across the switch";
}

// Independent channels: the louder channel per bin, and no cancellation of
// opposite-polarity takes (which the mono sum does by design).
TEST(BlockSpectrumTest, IndependentChannelsShowEachTakeMonoSumCancels) {
  {
    BlockSpectrum spectrum;
    spectrum.prepare(kFs);
    spectrum.setEnabled(true);
    pushBlocks(spectrum, makeSine(8192, kLowHz, 0.5f), makeSine(8192, kHighHz, 0.5f), true);
    const auto bins = settle(*spectrum.share());
    EXPECT_GT(levelAt(bins, kLowHz), kLoudDb) << "channel 0's take is missing";
    EXPECT_GT(levelAt(bins, kHighHz), kLoudDb) << "channel 1's take is missing";
  }

  auto tone = makeSine(8192, kToneHz, 0.5f);
  auto inverted = tone;
  for (auto& s : inverted)
    s = -s;
  {
    BlockSpectrum spectrum;
    spectrum.prepare(kFs);
    spectrum.setEnabled(true);
    pushBlocks(spectrum, tone, inverted, false);
    EXPECT_TRUE(allAtFloor(settle(*spectrum.share())));
  }
  {
    BlockSpectrum spectrum;
    spectrum.prepare(kFs);
    spectrum.setEnabled(true);
    pushBlocks(spectrum, tone, inverted, true);
    EXPECT_GT(levelAt(settle(*spectrum.share()), kToneHz), kLoudDb);
  }
}

// Re-opening the EQ view must not flash the previous opening's spectrum:
// floor until the audio thread has written fresh audio. A redundant enable
// while open restarts nothing.
TEST(BlockSpectrumTest, ReopeningShowsTheFloorUntilFreshAudio) {
  BlockSpectrum spectrum;
  spectrum.prepare(kFs);
  spectrum.setEnabled(true);
  auto analyzer = spectrum.share();
  pushBlocks(spectrum, makeSine(8192, kHighHz, 0.5f), {}, false);
  ASSERT_GT(levelAt(settle(*analyzer), kHighHz), kLoudDb);

  spectrum.setEnabled(true);  // already open: no reset
  EXPECT_GT(levelAt(binsOf(analyzer->analyzeNow()), kHighHz), kLoudDb);

  spectrum.setEnabled(false);
  spectrum.setEnabled(true);
  EXPECT_TRUE(allAtFloor(binsOf(analyzer->getSpectrum())))
      << "a cached display frame survived closing the EQ";
  EXPECT_TRUE(allAtFloor(binsOf(analyzer->analyzeNow())))
      << "the previous opening's audio showed before any new audio arrived";

  pushBlocks(spectrum, makeSine(2048, kLowHz, 0.5f), {}, false);
  const auto bins = settle(*analyzer);
  EXPECT_GT(levelAt(bins, kLowHz), kLoudDb);
  EXPECT_LT(levelAt(bins, kHighHz), kGoneDb) << "stale audio from the previous opening";
}

// An oversampled chain at a large host block can push more than the ring
// holds in one call: only the newest samples count.
TEST(BlockSpectrumTest, OversizedPushKeepsTheNewestSamples) {
  BlockSpectrum spectrum;
  spectrum.prepare(kFs);
  spectrum.setEnabled(true);

  const int frames = 3 * BlockSpectrum::kRingSize + 123;
  std::vector<float> in = makeSine(frames, kHighHz, 0.5f);
  const auto tail = makeSine(BlockSpectrum::kRingSize, kToneHz, 0.5f);
  std::copy(tail.begin(), tail.end(), in.end() - BlockSpectrum::kRingSize);
  spectrum.pushSamples(in.data(), nullptr, frames);

  const auto bins = settle(*spectrum.share());
  EXPECT_GT(levelAt(bins, kToneHz), kLoudDb);
  EXPECT_LT(levelAt(bins, kHighHz), kGoneDb) << "samples older than the ring were analyzed";
}

// A writer (the audio thread's role) pushing a continuous pure tone in
// ragged block sizes, some larger than the ring, while readers analyze
// without any lock. Every reading must be well-formed, and no reading may
// show the broadband splatter a torn window (samples from two different
// moments spliced mid-window) produces. Then the block dies while a reader
// still holds its analyzer.
TEST(BlockSpectrumTest, ConcurrentReadersNeverAnalyzeATornWindow) {
  auto spectrum = std::make_unique<BlockSpectrum>();
  spectrum->prepare(kFs);
  spectrum->setEnabled(true);
  auto analyzer = spectrum->share();

  constexpr float kAmp = 0.5f;
  constexpr double kSplatterHz = 12000.0;  // far from the tone: Hann leakage is negligible
  std::atomic<bool> stop{false};
  std::atomic<int> badReadings{0}, readings{0}, detected{0};

  // Prime one full window so every reading sees the tone.
  double phase = 0.0;
  const double step = 2.0 * kPi * kToneHz / kFs;
  std::vector<float> block(static_cast<size_t>(3 * BlockSpectrum::kRingSize));
  auto fill = [&](int n) {
    for (int i = 0; i < n; ++i) {
      block[static_cast<size_t>(i)] = kAmp * static_cast<float>(std::sin(phase));
      phase += step;
    }
    if (phase > 2.0 * kPi * 1.0e6)
      phase = std::fmod(phase, 2.0 * kPi);
  };
  fill(BlockSpectrum::kRingSize);
  spectrum->pushSamples(block.data(), nullptr, BlockSpectrum::kRingSize);

  std::thread writer([&] {
    const int sizes[] = {32, 64, 333, 512, 1024, 2047, 2049, 4096, 9000};
    size_t k = 0;
    while (!stop.load()) {
      const int n = sizes[k++ % (sizeof(sizes) / sizeof(sizes[0]))];
      fill(n);
      spectrum->pushSamples(block.data(), nullptr, n);
    }
  });

  auto reader = [&](bool throttled) {
    while (!stop.load()) {
      const auto bins = binsOf(throttled ? analyzer->getSpectrum() : analyzer->analyzeNow());
      readings.fetch_add(1);
      bool ok = bins.size() == static_cast<size_t>(BlockSpectrum::kNumBins);
      for (const float v : bins)
        ok = ok && std::isfinite(v) && v >= BlockSpectrum::kMinDb && v <= 0.0f;
      if (ok && levelAt(bins, kToneHz) > kLoudDb)
        detected.fetch_add(1);
      // A spliced window splatters energy across the spectrum.
      ok = ok && levelAt(bins, kSplatterHz) < -60.0f;
      if (!ok)
        badReadings.fetch_add(1);
    }
  };
  std::thread readerA(reader, false), readerB(reader, true);

  juce::Thread::sleep(400);
  stop.store(true);
  writer.join();
  readerA.join();
  readerB.join();

  EXPECT_GT(readings.load(), 10);
  EXPECT_GT(detected.load(), 0) << "no reader ever saw the tone";
  EXPECT_EQ(badReadings.load(), 0) << "of " << readings.load() << " readings";

  // The block dies (writer gone first, as the chain guarantees) while a
  // reader still analyzes through its handle.
  std::atomic<bool> readerDone{false};
  std::thread lateReader([&, held = analyzer] {
    for (int i = 0; i < 50; ++i)
      held->analyzeNow();
    readerDone.store(true);
  });
  spectrum.reset();
  lateReader.join();
  EXPECT_TRUE(readerDone.load());
  EXPECT_GT(levelAt(settle(*analyzer), kToneHz), kLoudDb);
}

// Through the processor: polling a block's spectrum (and the meters) from
// another thread while the block is removed is safe, and the removed block
// then reads as gone. The analysis runs outside chainMutex on a handle that
// survives the removal; ASan flags any dangling access.
TEST(EqChainRateTest, SpectrumPollRacingBlockRemovalIsSafe) {
  ChainTestProcessor proc;
  const std::string blockId = rigWithOneBlock(proc, BlockOrigin::Restore, 2);
  ASSERT_TRUE(proc.setBlockSpectrumEnabled(blockId, true));
  letAudioGoIdle();
  processStereo(proc, makeSine(8 * kBlock, kFarHz, 0.25f));

  std::atomic<bool> stop{false};
  std::atomic<int> polls{0}, malformed{0};
  std::thread poller([&] {
    while (!stop.load()) {
      const juce::var spectrum = proc.getBlockSpectrum(blockId);
      if (!spectrum.isVoid() &&
          (spectrum.getArray() == nullptr || spectrum.getArray()->size() != BlockSpectrum::kNumBins))
        malformed.fetch_add(1);
      const juce::var meters = proc.getMeterLevels();
      if (meters["blocks"].getDynamicObject() == nullptr)
        malformed.fetch_add(1);
      polls.fetch_add(1);
    }
  });

  processStereo(proc, makeSine(16 * kBlock, kFarHz, 0.25f));
  letAudioGoIdle();  // skip the removal's bounded fade wait (no callbacks run meanwhile)
  const auto removed = proc.removeChainBlock(blockId);
  processStereo(proc, makeSine(16 * kBlock, kFarHz, 0.25f));
  juce::Thread::sleep(50);
  stop.store(true);
  poller.join();

  ASSERT_TRUE(removed);
  EXPECT_GT(polls.load(), 0);
  EXPECT_EQ(malformed.load(), 0);
  EXPECT_TRUE(proc.getBlockSpectrum(blockId).isVoid()) << "a removed block still has an analyzer";
  EXPECT_FALSE(proc.setBlockSpectrumEnabled(blockId, true));
}
