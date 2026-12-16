// NAM CPU vs the host's *promised* maximum block size (github issue #328).
//
// An A2 model copies a prepared-size stretch of every layer's history on
// each process() call, however few frames the call carries. An AUv3 host
// promises 4096 (maximumFramesToRender) while running 64-sample callbacks,
// so an engine prepared from the promise makes one NAM block cost ~3x what
// it costs in the app at the same buffer. NamEngine caps what an instance
// is prepared for at kMaxInstanceBlockSize and feeds it larger blocks in
// slices. Same shape as ir_block_size_tests.cpp:
//  - CPU: the pinned gap is ~2.7x uncapped (promise 4096 vs 64) against
//    ~1.2x capped, so a 2x bound leaves margin both ways. Pair the
//    measurements and take the median ratio to limit scheduling noise.
//  - sound: the processor must render the same audio whatever block size
//    the host promises or actually delivers.
#include "chain_test_helpers.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace {

constexpr int kRealBlock = 64;

// A processor with one NAM block loaded and ready, prepared as a host that
// promised `promisedBlock` would prepare it.
std::unique_ptr<ChainTestProcessor> makeNamProcessor(int promisedBlock) {
  auto proc = std::make_unique<ChainTestProcessor>();
  proc->setPlayConfigDetails(2, 2, kFs, promisedBlock);
  proc->prepareToPlay(kFs, promisedBlock);

  juce::ValueTree state("ChainSnapshot");
  juce::ValueTree lane("ChainBlocks");
  lane.appendChild(makeNamBlockTree("blk-amp", 1, 100), nullptr);
  state.appendChild(lane, nullptr);
  proc->restoreFromTree(state);
  EXPECT_TRUE(waitForChainLoaded(*proc)) << "the NAM block never finished loading";
  return proc;
}

// Left-channel output of `proc` fed `in` on both channels in `callbackBlock`
// frame callbacks (the last one partial if the length doesn't divide).
std::vector<float> renderLeft(TONE3000Processor& proc, const std::vector<float>& in,
                              int callbackBlock) {
  const int total = static_cast<int>(in.size());
  std::vector<float> out(in.size(), 0.0f);
  juce::AudioBuffer<float> buffer(2, callbackBlock);
  juce::MidiBuffer midi;
  for (int off = 0; off < total; off += callbackBlock) {
    const int frames = std::min(callbackBlock, total - off);
    juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(), 2, frames);
    view.copyFrom(0, 0, in.data() + off, frames);
    view.copyFrom(1, 0, in.data() + off, frames);
    proc.processBlock(view, midi);
    std::copy(view.getReadPointer(0), view.getReadPointer(0) + frames, out.begin() + off);
  }
  return out;
}

// Wall time to push `seconds` of audio through the chain in kRealBlock callbacks.
double secondsToProcess(TONE3000Processor& proc, double seconds) {
  const auto noise = makeNoise(kRealBlock, 99, 0.25f);
  juce::AudioBuffer<float> buffer(2, kRealBlock);
  juce::MidiBuffer midi;
  const int calls = static_cast<int>(seconds * kFs / kRealBlock);
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < calls; ++i) {
    buffer.copyFrom(0, 0, noise.data(), kRealBlock);
    buffer.copyFrom(1, 0, noise.data(), kRealBlock);
    proc.processBlock(buffer, midi);
  }
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_GT(buffer.getMagnitude(0, 0, kRealBlock), 1e-4f)
      << "chain output is silent with promised block size " << proc.getBlockSize();
  return elapsed.count();
}

}  // namespace

TEST(NamBlockSizeTest, NamCpuDoesNotScaleWithPromisedMaxBlockSize) {
  auto honest = makeNamProcessor(kRealBlock);
  auto auv3 = makeNamProcessor(4096);
  secondsToProcess(*honest, 0.25);  // warm up both before measuring either
  secondsToProcess(*auv3, 0.25);

  // Keep three seconds of measured audio per host. Alternate which host goes
  // first so a change in CPU speed doesn't consistently favour one promise.
  std::array<double, 6> ratios{};
  testing::Message timings;
  for (size_t i = 0; i < ratios.size(); ++i) {
    const bool honestFirst = i % 2 == 0;
    const double first = secondsToProcess(honestFirst ? *honest : *auv3, 0.5);
    const double second = secondsToProcess(honestFirst ? *auv3 : *honest, 0.5);
    const double t64 = honestFirst ? first : second;
    const double t4096 = honestFirst ? second : first;
    ASSERT_GT(t64, 0.0);
    ASSERT_GT(t4096, 0.0);
    ratios[i] = t4096 / t64;
    timings << "\n  " << (honestFirst ? "64 first" : "4096 first") << ", 4096 took " << t4096
            << " s vs 64 taking " << t64 << " s (" << ratios[i] << "x)";
  }
  std::sort(ratios.begin(), ratios.end());
  const double median = (ratios[2] + ratios[3]) / 2.0;
  EXPECT_LT(median, 2.0) << "median 4096/64 cost ratio for 64-sample callbacks was " << median
                         << "x" << timings.GetString();
}

TEST(NamBlockSizeTest, NamSoundIsIndependentOfPromisedAndDeliveredBlockSize) {
  // Reference: a host that promises 64 and delivers 64. Against it: an
  // AUv3 host's 4096 promise with 64 delivered; a 512 host (two 256 slices
  // per call); a 1000 host (slices straddle the cap); and a 4096 host that
  // really delivers 4096 (16 slices per call). Models stream statefully, so
  // slicing is exact (the diff measures 0 on arm64); the bound is
  // NamEngineTest's slicing tolerance.
  struct Host {
    int promised;
    int delivered;
  };
  const Host reference{kRealBlock, kRealBlock};
  const Host others[] = {{4096, kRealBlock}, {512, 512}, {1000, 1000}, {4096, 4096}};

  const int total = 2 * static_cast<int>(kFs);
  const auto in = makeNoise(total, 2026, 0.25f);
  // Skip the block's install wet-fade and the normalization smoother.
  const size_t settled = 16384;

  auto refProc = makeNamProcessor(reference.promised);
  const auto expected = renderLeft(*refProc, in, reference.delivered);

  float peak = 0.0f;
  for (size_t i = settled; i < expected.size(); ++i)
    peak = std::max(peak, std::abs(expected[i]));
  ASSERT_GT(peak, 1e-3f) << "reference render is silent";

  for (const Host host : others) {
    auto proc = makeNamProcessor(host.promised);
    const auto actual = renderLeft(*proc, in, host.delivered);
    ASSERT_EQ(actual.size(), expected.size());

    float maxDiff = 0.0f;
    for (size_t i = settled; i < expected.size(); ++i)
      maxDiff = std::max(maxDiff, std::abs(actual[i] - expected[i]));
    EXPECT_LT(maxDiff, peak * 1e-5f)
        << "host promising " << host.promised << " and delivering " << host.delivered
        << " frames renders differently from 64/64 (max diff " << maxDiff << ", peak " << peak
        << ")";
  }
}
