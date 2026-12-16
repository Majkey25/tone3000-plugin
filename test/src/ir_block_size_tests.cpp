// IR CPU vs the host's *promised* maximum block size (github issue #146).
//
// juce::dsp::Convolution sizes its FFT partition from the maximumBlockSize
// it is prepared with and runs a full FFT pair of that size on every
// process() call. Ardour promises 8192 to every LV2 plugin while running
// 64-sample cycles, so a convolver prepared from the host's promise makes
// one IR block cost ~85% of a core. The processor caps the convolver's
// prepared block at kIrConvolverMaxBlockSize and chunks larger blocks
// (ChainBlock.h), so an oversized promise can't inflate what a callback
// costs, while hosts at or below the cap get the partition of their own
// block size.
//
// Three guards:
//  - the sizing policy itself (irConvolverBlockSizeFor): identity up to the
//    cap, so honest small-buffer hosts are prepared at their own size;
//  - CPU: the partition size is invisible from outside the processor and
//    CPU is its only symptom. The pinned gap is ~45x uncapped (promise 8192
//    vs 64) against ~1.7x capped (a 256 partition fed 64 does a
//    512-point FFT pair per call where a 64 partition does 256-point), so a
//    3x bound leaves margin both ways, and taking the fastest of several
//    runs keeps a busy machine from inflating either side;
//  - sound: the whole processor (island, chunking, normalization) must
//    render the same audio whatever block size the host promises or
//    actually delivers.
#include "chain_test_helpers.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

namespace {

constexpr int kRealBlock = 64;

// A processor with one IR block loaded and ready, prepared as a host that
// promised `promisedBlock` would prepare it.
std::unique_ptr<ChainTestProcessor> makeIrProcessor(const char* irFile, const juce::String& gear,
                                                    int promisedBlock) {
  auto proc = std::make_unique<ChainTestProcessor>();
  proc->setPlayConfigDetails(2, 2, kFs, promisedBlock);
  proc->prepareToPlay(kFs, promisedBlock);

  juce::ValueTree state("ChainSnapshot");
  juce::ValueTree lane("ChainBlocks");
  lane.appendChild(makeIrBlockTree("blk-ir", 1, 100, irFile, gear), nullptr);
  state.appendChild(lane, nullptr);
  proc->restoreFromTree(state);
  EXPECT_TRUE(waitForChainLoaded(*proc)) << irFile << " never finished loading";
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
    std::copy(view.getReadPointer(0), view.getReadPointer(0) + frames,
              out.begin() + off);
  }
  return out;
}

std::vector<float> renderLeft(juce::dsp::Convolution& convolver, const std::vector<float>& in) {
  std::vector<float> out(in.size());
  juce::AudioBuffer<float> buffer(2, kRealBlock);
  for (size_t off = 0; off < in.size(); off += kRealBlock) {
    buffer.copyFrom(0, 0, in.data() + off, kRealBlock);
    buffer.copyFrom(1, 0, in.data() + off, kRealBlock);
    juce::dsp::AudioBlock<float> block(buffer);
    convolver.process(juce::dsp::ProcessContextReplacing<float>(block));
    std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + kRealBlock, out.begin() + off);
  }
  return out;
}

// Wall time for a fixed number of callbacks, excluding load and warm-up.
double secondsToProcess(TONE3000Processor& proc, int frames, int calls) {
  const auto noise = makeNoise(frames, 99, 0.25f);
  juce::AudioBuffer<float> buffer(2, frames);
  juce::MidiBuffer midi;
  auto pump = [&](int count) {
    for (int i = 0; i < count; ++i) {
      buffer.copyFrom(0, 0, noise.data(), frames);
      buffer.copyFrom(1, 0, noise.data(), frames);
      proc.processBlock(buffer, midi);
    }
  };

  pump(static_cast<int>(0.25 * kFs / frames));  // warm-up
  const auto start = std::chrono::steady_clock::now();
  pump(calls);
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_GT(buffer.getMagnitude(0, frames), 1e-4f) << "chain output is silent";
  return elapsed.count();
}

double fastestOf(int runs, const char* irFile, const juce::String& gear, int promisedBlock) {
  double best = 1e9;
  for (int i = 0; i < runs; ++i) {
    auto proc = makeIrProcessor(irFile, gear, promisedBlock);
    best = std::min(best, secondsToProcess(*proc, kRealBlock, static_cast<int>(kFs / kRealBlock)));
  }
  return best;
}

}  // namespace

// Compare release builds with the same test file, using DspTests
// --gtest_also_run_disabled_tests --gtest_filter=IrBlockSizeTest.DISABLED_CabCallbackBenchmark
TEST(IrBlockSizeTest, DISABLED_CabCallbackBenchmark) {
  for (const int frames : {64, 128, 512}) {
    auto proc = makeIrProcessor("cab-ir-test.wav", "cab", frames);
    const int calls = static_cast<int>(30 * kFs / frames);
    std::array<double, 7> times{};
    for (auto& t : times)
      t = 1e6 * secondsToProcess(*proc, frames, calls) / calls;
    std::sort(times.begin(), times.end());
    std::printf("Mono cab, 2 channels, %.0f Hz, %d frames, median %.3f us/callback\n",
                kFs, frames, times[times.size() / 2]);
  }
}

// Compare this same workload on both revisions. A real-time host rarely
// catches an FFT in progress, so include a second, deliberately busy reader.
// This is a measurement tool, with no machine-specific pass/fail threshold.
TEST(IrBlockSizeTest, DISABLED_EditorPollingBenchmark) {
  using Clock = std::chrono::steady_clock;
  for (int intervalMs : {-1, 33, 0}) {
    auto proc = makeIrProcessor("cab-ir-test.wav", "cab", kRealBlock);
    ASSERT_TRUE(proc->setBlockSpectrumEnabled("blk-ir", intervalMs >= 0));
    juce::AudioBuffer<float> audio(2, kRealBlock);
    juce::MidiBuffer midi;
    std::array<float, kRealBlock> signal{};
    for (int i = 0; i < kRealBlock; ++i)
      signal[i] = 0.1f * std::sin(i * 6.28318530718f / kRealBlock);
    auto render = [&] {
      for (int ch = 0; ch < 2; ++ch)
        audio.copyFrom(ch, 0, signal.data(), kRealBlock);
      const auto begin = Clock::now();
      proc->processBlock(audio, midi);
      return std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
    };
    for (int i = 0; i < 500; ++i)
      render();

    std::vector<double> samples(100000);
    int polls = 0;
    std::atomic<bool> done{false};
    std::thread reader([&] {
      if (intervalMs < 0)
        return;
      while (!done.load(std::memory_order_relaxed)) {
        proc->getMeterLevels();
        proc->getBlockSpectrum("blk-ir");
        ++polls;
        if (intervalMs)
          std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
      }
    });
    for (auto& sample : samples)
      sample = render();
    done.store(true, std::memory_order_relaxed);
    reader.join();
    std::sort(samples.begin(), samples.end());
    std::printf("Polling %d ms (%d polls), unpaced 64 frames, callback us "
                "p50 %.2f p99 %.2f p99.9 %.2f max %.2f\n",
                intervalMs, polls, samples[50000], samples[99000], samples[99900], samples.back());
  }
}

TEST(IrBlockSizeTest, InputGainAndPreEqMatchScalarDriveOnBothChannels) {
  // Drive the reference rig with the gain and PRE EQ already applied.
  // An odd callback length puts the end of each 50 ms glide inside a block.
  constexpr int frames = 127;
  auto actual = makeIrProcessor("cab-ir-test.wav", "cab", frames);
  auto reference = makeIrProcessor("cab-ir-test.wav", "cab", frames);
  for (auto* proc : {actual.get(), reference.get()}) {
    proc->setInputMode(TONE3000Processor::InputMode::DualMono);
    proc->parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
    processStereo(*proc, std::vector<float>(64 * frames), frames);  // settle the load fade
  }

  const auto band = eqBandVar("bell", 1500.0, 12.0, 1.2);
  ASSERT_TRUE(actual->setBlockEqBand("blk-ir", 2, band));
  ASSERT_TRUE(actual->setBlockEqPre("blk-ir", true));
  BlockEq eq;
  eq.prepare(kFs);
  ASSERT_TRUE(eq.setBandFromVar(2, band));

  juce::LinearSmoothedValue<float> drive(1.0f);
  drive.reset(kFs, 0.05);
  const auto left = makeNoise(frames, 91, 0.03f);
  const auto right = makeNoise(frames, 92, 0.15f);
  juce::AudioBuffer<float> in(2, frames), expected(2, frames);
  juce::MidiBuffer midi;
  for (float knob : {0.25f, 0.5f, 0.75f}) {
    SCOPED_TRACE(knob);
    ASSERT_TRUE(actual->setBlockParam("blk-ir", "inputGain", knob));
    drive.setTargetValue(juce::Decibels::decibelsToGain((knob - 0.5f) * 48.0f));
    for (int n = 0; n < 24; ++n) {
      in.copyFrom(0, 0, left.data(), frames);
      in.copyFrom(1, 0, right.data(), frames);
      for (int i = 0; i < frames; ++i) {
        const float gain = drive.getNextValue();
        expected.setSample(0, i, left[i] * gain);
        expected.setSample(1, i, right[i] * gain);
      }
      eq.process(expected);
      float peak = 0.0f;
      for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < frames; ++i)
          peak = std::max(peak, std::abs(expected.getSample(ch, i)));

      actual->processBlock(in, midi);
      reference->processBlock(expected, midi);
      const auto meter = actual->getMeterLevels()["blocks"]["blk-ir"]["in"];
      EXPECT_FLOAT_EQ(static_cast<float>(meter), juce::Decibels::gainToDecibels(peak));
      for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < frames; ++i)
          ASSERT_NEAR(in.getSample(ch, i), expected.getSample(ch, i), 1e-5f)
              << "callback " << n << ", channel " << ch << ", frame " << i;
    }
  }
}

TEST(IrBlockSizeTest, MonoIrPreservesBothTailsAcrossDualMonoSwitches) {
  // Equal input samples do not imply equal convolution history. Skipping
  // the right channel also freezes its overlap and delayed tail, which
  // would surface on the next split. Compare with two independent takes
  // throughout, feeding identical audio whenever the tested rig folds.
  using Mode = TONE3000Processor::InputMode;
  auto actual = makeIrProcessor("reverb-ir-mono-test.wav", "space", kRealBlock);
  auto reference = makeIrProcessor("reverb-ir-mono-test.wav", "space", kRealBlock);
  reference->setInputMode(Mode::DualMono);
  for (auto* proc : {actual.get(), reference.get()}) {
    proc->setNonRealtime(true);
    proc->parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
  }

  const auto noise = makeNoise(128 * kRealBlock, 118, 0.1f);
  const std::vector<float> silence(noise.size());
  processStereo(*actual, noise, kRealBlock);
  processStereo(*reference, noise, kRealBlock);
  for (const auto mode : {Mode::DualMono, Mode::Stereo}) {
    letAudioGoIdle();
    actual->setInputMode(mode);
    const auto& left = mode == Mode::DualMono ? noise : silence;
    const auto [l, r] = processStereoLR(*actual, left, silence, kRealBlock);
    const auto [refL, refR] = processStereoLR(*reference, left, silence, kRealBlock);
    constexpr size_t settled = 2048;  // past the chain edit fade, still in the reverb
    ASSERT_GT(settledMaxChannelDiff(refL, refR, settled), 1e-3f);
    ASSERT_GT(settledMaxChannelDiff(refR, silence, settled), 1e-3f);
    EXPECT_LT(settledMaxChannelDiff(l, refL, settled), 1e-5f);
    EXPECT_LT(settledMaxChannelDiff(r, refR, settled), 1e-5f);
  }
}

TEST(IrBlockSizeTest, ConvolverBlockSizeIsHostBlockCappedAtMax) {
  // The promise for honest hosts: at or below the cap the convolver is
  // prepared at exactly the host's base block. Only above the cap does the
  // size change.
  for (int hostBlock : {1, 32, 64, 70, 128, 255, 256})
    EXPECT_EQ(irConvolverBlockSizeFor(hostBlock), hostBlock) << "host block " << hostBlock;
  for (int hostBlock : {257, 512, 1000, 1024, 4096, 8192})
    EXPECT_EQ(irConvolverBlockSizeFor(hostBlock), kIrConvolverMaxBlockSize)
        << "host block " << hostBlock;
  EXPECT_EQ(irConvolverBlockSizeFor(0), 1) << "never prepare(0)";
}

TEST(IrBlockSizeTest, IrCpuDoesNotScaleWithPromisedMaxBlockSize) {
  struct Ir {
    const char* file;
    const char* gear;
  };
  // Both engines the loader builds: uniform (cab) and NonUniform (reverb).
  for (const Ir ir : {Ir{"cab-ir-test.wav", "cab"}, Ir{"reverb-ir-mono-test.wav", "space"}}) {
    const double honest = fastestOf(3, ir.file, ir.gear, kRealBlock);
    const double ardour = fastestOf(3, ir.file, ir.gear, 8192);
    EXPECT_LT(ardour, honest * 3.0)
        << ir.file << ": 64-sample callbacks took " << ardour << " s when the host promised 8192 vs "
        << honest << " s when it promised 64; convolvers are being sized from the promise again";
  }
}

TEST(IrBlockSizeTest, IrSoundIsIndependentOfPromisedAndDeliveredBlockSize) {
  // The sound-side half of the capped partition. Through the *whole*
  // processor (the IR block's base-rate island, processConvolverInChunks,
  // unit-energy normalization), the rendered audio must not depend on the
  // block size the host promised at prepare, nor on how many frames each
  // callback actually carries. Reference: a host that promises 64 and
  // delivers 64 (Reaper-style). Against it: Ardour's 8192 promise with 64
  // delivered; a 512 host (two 256 chunks per call); a 1000 host (chunks
  // straddle the 256 partition, the awkward case); and an 8192 host that
  // really delivers 8192 (32 chunks per call).
  //
  // Bound: -80 dB relative to peak. A different partition or delivered block
  // size changes the order float FFT convolution accumulates in, and that
  // alone measures ~1.5e-5 relative here (the same spread uncapped
  // convolvers show between hosts of different block sizes). A real bug (a
  // dropped chunk, a wrong partition, a misaligned overlap) is at the 1e-1
  // level.
  struct Host {
    int promised;
    int delivered;
  };
  const Host reference{kRealBlock, kRealBlock};
  const Host others[] = {{8192, kRealBlock}, {512, 512}, {1000, 1000}, {8192, 8192}};

  const int total = 2 * static_cast<int>(kFs);
  const auto in = makeNoise(total, 2026, 0.25f);
  // Skip the block's install wet-fade and the normalization smoother.
  const size_t settled = 16384;

  for (const char* irFile : {"cab-ir-test.wav", "reverb-ir-mono-test.wav"}) {
    const juce::String gear = juce::String(irFile).startsWith("cab") ? "cab" : "space";
    auto refProc = makeIrProcessor(irFile, gear, reference.promised);
    const auto expected = renderLeft(*refProc, in, reference.delivered);

    float peak = 0.0f;
    for (size_t i = settled; i < expected.size(); ++i)
      peak = std::max(peak, std::abs(expected[i]));
    ASSERT_GT(peak, 1e-3f) << irFile << ": reference render is silent";

    for (const Host host : others) {
      auto proc = makeIrProcessor(irFile, gear, host.promised);
      const auto actual = renderLeft(*proc, in, host.delivered);
      ASSERT_EQ(actual.size(), expected.size());

      float maxDiff = 0.0f;
      for (size_t i = settled; i < expected.size(); ++i)
        maxDiff = std::max(maxDiff, std::abs(actual[i] - expected[i]));
      EXPECT_LT(maxDiff, peak * 1e-4f)
          << irFile << ": host promising " << host.promised << " and delivering "
          << host.delivered << " frames renders differently from 64/64 (max diff " << maxDiff
          << ", peak " << peak << ")";
    }
  }
}

TEST(IrBlockSizeTest, ReverbIrTailDoesNotSpikeOneCallback) {
  // With the tail on the audio thread its FFTs land in single callbacks: ~40
  // a second take over 10x the median, the worst ~65x (#246). On its own
  // thread a handful at most do. Counted, in the quietest of five passes,
  // because a shared CI runner stalls the odd callback whatever the code does:
  // the worst one there has come out 47x and 78x the median with nothing wrong.
  constexpr int kBlock = 64;
  auto proc = makeIrProcessor("reverb-ir-mono-test.wav", "space", kBlock);
  const auto noise = makeNoise(kBlock, 7, 0.25f);
  juce::AudioBuffer<float> buffer(2, kBlock);
  juce::MidiBuffer midi;
  std::vector<double> took(static_cast<size_t>(kFs) / kBlock);  // 1 s per pass
  auto spikes = std::ssize(took);
  std::vector<float> in, out;
  auto due = std::chrono::steady_clock::now();  // a host's pace: faster runs the tail inline
  for (int pass = 0; pass < 5; ++pass) {
    for (auto& t : took) {
      std::this_thread::sleep_until(due += std::chrono::microseconds(1333));
      buffer.copyFrom(0, 0, noise.data(), kBlock);
      buffer.copyFrom(1, 0, noise.data(), kBlock);
      const auto start = std::chrono::steady_clock::now();
      proc->processBlock(buffer, midi);
      t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
      in.insert(in.end(), noise.begin(), noise.end());
      out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + kBlock);
    }
    std::nth_element(took.begin(), took.begin() + took.size() / 2, took.end());
    const double slow = 10.0 * took[took.size() / 2];
    spikes = std::min(spikes, std::count_if(took.begin(), took.end(),
                                            [slow](double t) { return t > slow; }));
  }
  EXPECT_LT(spikes, 15) << "of " << took.size() << " 64-frame callbacks, " << spikes
                        << " took over 10x the median";
  auto offline = makeIrProcessor("reverb-ir-mono-test.wav", "space", kBlock);
  offline->setNonRealtime(true);
  EXPECT_EQ(renderLeft(*offline, in, kBlock), out) << "the tail thread lost or moved samples";
}

TEST(IrBlockSizeTest, ReverbRenderEqualsOneJuceConvolution) {
  constexpr const char* kIr = "reverb-ir-stereo-test.wav";
  auto in = makeNoise(2 * static_cast<int>(kFs), 2027, 0.25f);
  in.insert(in.begin(), static_cast<size_t>(kFs), 0.0f);
  auto proc = makeIrProcessor(kIr, "space", kRealBlock);
  proc->parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
  proc->setNonRealtime(true);
  const auto actual = renderLeft(*proc, in, kRealBlock);

  juce::dsp::Convolution convolver;
  convolver.loadImpulseResponse(testFile(kIr), juce::dsp::Convolution::Stereo::yes,
                                juce::dsp::Convolution::Trim::yes, 0,
                                juce::dsp::Convolution::Normalise::no);
  convolver.prepare({kFs, static_cast<juce::uint32>(kRealBlock), 2});
  auto expected = renderLeft(convolver, in);
  juce::dsp::IIR::Filter<float> dcBlocker(  // the processor's output stage
      juce::dsp::IIR::Coefficients<float>::makeFirstOrderHighPass(kFs, 5.0f));
  for (auto& sample : expected)
    sample = dcBlocker.processSample(sample);

  const size_t settled = static_cast<size_t>(kFs);
  double cross = 0.0, energy = 0.0;
  for (size_t i = settled; i < in.size(); ++i) {
    cross += double(actual[i]) * expected[i];
    energy += double(expected[i]) * expected[i];
  }
  const auto gain = static_cast<float>(cross / energy);
  float peak = 0.0f, maxDiff = 0.0f;
  for (size_t i = settled; i < in.size(); ++i) {
    peak = std::max(peak, std::abs(actual[i]));
    maxDiff = std::max(maxDiff, std::abs(actual[i] - gain * expected[i]));
  }
  ASSERT_GT(peak, 1e-3f);
  EXPECT_LT(maxDiff, peak * 1e-4f) << "the split IR renders differently from one convolution";
}

TEST(IrBlockSizeTest, ReverbTailSurvivesASplitDeviceBuffer) {
  // Hosts hand a device buffer over in pieces (#218): 1024 frames as 2 x 512, back to back.
  constexpr int kDevice = 1024, kPiece = 512;
  const auto in = makeNoise(2 * static_cast<int>(kFs) / kDevice * kDevice, 7, 0.25f);
  auto proc = makeIrProcessor("reverb-ir-mono-test.wav", "space", kDevice);
  std::vector<float> out;
  juce::AudioBuffer<float> buffer(2, kPiece);
  juce::MidiBuffer midi;
  auto due = std::chrono::steady_clock::now();
  for (size_t off = 0; off < in.size(); off += kPiece) {
    if (off % kDevice == 0)
      std::this_thread::sleep_until(due += std::chrono::microseconds(21333));
    buffer.copyFrom(0, 0, in.data() + off, kPiece);
    buffer.copyFrom(1, 0, in.data() + off, kPiece);
    proc->processBlock(buffer, midi);
    out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + kPiece);
  }
  auto offline = makeIrProcessor("reverb-ir-mono-test.wav", "space", kDevice);
  offline->setNonRealtime(true);
  EXPECT_TRUE(renderLeft(*offline, in, kPiece) == out) << "the tail thread lost or moved samples";
}
