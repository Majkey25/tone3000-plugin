// Standalone headless host for the TONE3000 processor. Run via run.py in a fresh directory.
#include "AppData.h"
#include "NAM/get_dsp.h"
#include "NamEngine.h"
#include "NAM/standard/a2/model.h"
#include "chain_test_helpers.h"

extern "C" {
#include "a2full/nam_a2full.h"
#include "a2lite/nam_a2lite.h"
}

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_LINUX
#include <sched.h>
#endif

// Keep the processor's settings, preset and local-model housekeeping in the
// run directory. This translation unit takes the place of AppData.cpp.
namespace t3k::appdata {
juce::File root() { return juce::File::getCurrentWorkingDirectory().getChildFile("appdata"); }
juce::String adoptionReport() { return {}; }
}  // namespace t3k::appdata

namespace {
using Clock = std::chrono::steady_clock;
static_assert(sizeof(float) == 4 && std::endian::native == std::endian::little);

void require(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

void pinAudioThread(int core) {
  if (core == -1)
    return;
#if JUCE_WINDOWS
  require(core >= 0 && core < static_cast<int>(sizeof(DWORD_PTR) * 8) &&
              SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << core) != 0,
          "cannot pin the callback thread to this logical processor");
#elif JUCE_LINUX
  require(core >= 0 && core < CPU_SETSIZE, "invalid logical processor");
  cpu_set_t mask;
  CPU_ZERO(&mask);
  CPU_SET(core, &mask);
  require(sched_setaffinity(0, sizeof(mask), &mask) == 0, "cannot pin the callback thread");
#else
  throw std::runtime_error("hard affinity is unavailable here, use --core -1");
#endif
}

std::vector<float> readFixture(const char* path) {
  std::ifstream stream(path, std::ios::binary | std::ios::ate);
  std::vector<float> data(96000);
  const auto bytes = static_cast<std::streamsize>(data.size() * sizeof(float));
  require(stream && stream.tellg() == bytes, "expected 96,000 mono float32 input samples");
  stream.seekg(0);
  require(stream.read(reinterpret_cast<char*>(data.data()), bytes).good(), "cannot read fixture");
  require(std::all_of(data.begin(), data.end(), [](float x) { return std::isfinite(x); }),
          "non-finite input");
  return data;
}

void checkRig(ChainTestProcessor& proc, int factor, double size) {
  const auto state = proc.getChainState(-1);
  require(!proc.getMultiCoreEnabled() && !proc.isChainEditFadeHeld() &&
              !static_cast<bool>(state["stereoEnabled"]) &&
              static_cast<double>(state["sampleRate"]) == 48000.0 * factor &&
              proc.namEngineVoiceCount("amp") == 1, "incorrect processor configuration");
  const auto* lane = state["chain"].getArray();
  require(lane != nullptr, "missing lane");
  int count = 0;
  for (const auto& item : *lane) {
    if (item["kind"].toString() == "insert")
      continue;
    const auto& params = item["params"];
    require(count < 2 && item["blockId"].toString() == (count == 0 ? "amp" : "cab") &&
                static_cast<bool>(item["loaded"]) && !static_cast<bool>(item["loadFailed"]) &&
                !static_cast<bool>(item["modelLoading"]) && static_cast<bool>(params["enabled"]) &&
                static_cast<float>(params["mix"]) == 1.0f, "amp or cab is not fully loaded and wet");
    if (count == 0)
      require(static_cast<double>(params["slimSize"]) == size, "incorrect A2 tier");
    ++count;
  }
  require(count == 2, "expected an amp followed by a cab");
}

void prepare(ChainTestProcessor& proc, int rate, int block, int factor, double size) {
  proc.setMultiCoreEnabled(false, false);
  proc.setPlayConfigDetails(1, 1, rate, block);
  proc.parameters.getParameter("osEnabled")->setValueNotifyingHost(factor > 1 ? 1.0f : 0.0f);
  proc.parameters.getParameter("osFactor")->setValueNotifyingHost(factor == 4 ? 0.5f : 0.0f);
  proc.parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
  proc.prepareToPlay(rate, block);

  juce::ValueTree snapshot("ChainSnapshot"), lane("ChainBlocks");
  auto amp = makeNamBlockTree("amp", 1, 100, "a2-amp-test.nam");
  amp.setProperty("slimSize", size, nullptr);
  lane.appendChild(amp, nullptr);
  lane.appendChild(makeIrBlockTree("cab", 2, 200, "cab-ir-test.wav", "cab"), nullptr);
  require(!::testing::Test::HasFailure(), "cannot embed the test fixtures");
  snapshot.appendChild(lane, nullptr);
  proc.restoreFromTree(snapshot);
  require(waitForChainLoaded(proc), "timeout waiting for the amp, cab and edit fade");
  proc.prepareToPlay(rate, block);
  require(waitForChainLoaded(proc), "timeout after host re-prepare");
  checkRig(proc, factor, size);
}

// Time the model path separately from asynchronous rig recall. Keep file I/O
// out of the samples. A single mono phase is exactly one NamEngine instance.
void timeModel(const std::vector<float>& di, double size, int trials) {
  constexpr int frames = 64;
  const auto file = testFile("a2-amp-test.nam").loadFileAsString().toStdString();
  juce::AudioBuffer<float> block(1, frames);
  std::ofstream timing("model.csv");
  timing << "parse,construct,prepare,first,ready,reset\n";
  auto us = [](auto a, auto b) { return std::chrono::duration<double, std::micro>(b-a).count(); };
  std::ofstream audio("model.f32", std::ios::binary);
  for (int i = -2; i < trials; ++i) {
    block.copyFrom(0, 0, di.data(), frames);
    block.setSample(0, 0, 0.25f);
    const auto start = Clock::now();
    const auto config = nlohmann::json::parse(file.begin(), file.end());
    const auto parsed = Clock::now();
    std::vector<std::unique_ptr<nam::DSP>> instances;
    instances.push_back(nam::get_dsp(config));
    NamEngine engine(std::move(instances), 1);
    engine.setSlimmableSize(size);
    const auto created = Clock::now();
    engine.prepare(frames);
    const auto prepared = Clock::now();
    engine.process(block);
    const auto end = Clock::now();
    require(block.getMagnitude(0, frames) > 1e-6f, "empty first model block");
    if (i >= 0)
      audio.write(reinterpret_cast<const char*>(block.getReadPointer(0)), frames * sizeof(float));
    // The requested tier is now active. Keep previous nonzero history.
    const auto resetStart = Clock::now();
    engine.prepare(frames);
    const auto resetEnd = Clock::now();
    block.copyFrom(0, 0, di.data(), frames);
    block.setSample(0, 0, 0.25f);
    engine.process(block);
    if (i >= 0) {
      audio.write(reinterpret_cast<const char*>(block.getReadPointer(0)), frames * sizeof(float));
      timing << std::setprecision(12) << us(start,parsed) << ',' << us(parsed,created) << ','
             << us(created,prepared) << ',' << us(prepared,end) << ',' << us(start,end) << ','
             << us(resetStart,resetEnd) << '\n';
    }
  }
  audio.close();
  timing.close();
  require(audio.good() && timing.good(), "model capture failed");
}

enum class Input { di, zeros, dc };
struct Phase {
  const char* name;
  Input input;
  int blocks;
};

void render(ChainTestProcessor& proc, const std::vector<float>& di, int rate, int block, int count) {
  const auto blocksForMs = [=](int ms) { return (rate * ms + 1000 * block - 1) / (1000 * block); };
  // No resets between phases. The decay covers both the IR and the output DC blocker.
  const Phase phases[] = {
      {"warmup", Input::di, blocksForMs(1000)}, {"active", Input::di, count},
      {"decay", Input::zeros, blocksForMs(2250)}, {"silence", Input::zeros, count},
      {"resume", Input::di, blocksForMs(250)}, {"dc", Input::dc, blocksForMs(1000)},
      {"dc_resume", Input::di, blocksForMs(250)},
  };
  size_t total = 0;
  for (const auto& phase : phases)
    total += phase.blocks;
  std::vector<float> output(total * block);
  std::vector<int64_t> times(total);
  juce::AudioBuffer<float> buffer(1, block);
  juce::MidiBuffer midi;
  size_t callback = 0, pos = 0;
  for (const auto& phase : phases) {
    for (int n = 0; n < phase.blocks; ++n) {
      auto* in = buffer.getWritePointer(0);
      if (phase.input == Input::di) {
        // Both supported block sizes divide the two-second input exactly.
        std::copy_n(di.data() + pos, block, in);
        pos = (pos + block) % di.size();
      } else {
        std::fill_n(in, block, phase.input == Input::zeros ? 0.0f : 0.125f);
      }
      const auto begin = Clock::now();
      proc.processBlock(buffer, midi);
      const auto end = Clock::now();
      times[callback] = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
      std::copy_n(buffer.getReadPointer(0), block, output.data() + callback * block);
      ++callback;
    }
  }

  std::ofstream raw("output.f32", std::ios::binary);
  raw.write(reinterpret_cast<const char*>(output.data()),
            static_cast<std::streamsize>(output.size() * sizeof(float)));
  raw.close();
  require(raw.good(), "could not save output.f32");

  std::ofstream timing("callbacks.csv");
  timing << "phase,ns,min,max,sum,squares\n" << std::setprecision(17);
  callback = 0;
  for (const auto& phase : phases) {
    for (int n = 0; n < phase.blocks; ++n) {
      const auto* start = output.data() + callback * block;
      double sum = 0.0, squares = 0.0;
      for (int i = 0; i < block; ++i) {
        const double x = start[i];
        require(std::isfinite(x), "non-finite processor output");
        sum += x;
        squares += x * x;
      }
      const auto [low, high] = std::minmax_element(start, start + block);
      timing << phase.name << ',' << times[callback] << ',' << *low << ',' << *high << ','
             << sum << ',' << squares << '\n';
      ++callback;
    }
  }
  timing.close();
  require(timing.good(), "could not save callbacks.csv");
}
}  // namespace

int main(int argc, char** argv) try {
  require((argc == 8 || argc == 9), "usage: ProcessorBench INPUT RATE BLOCK FACTOR lite|full BLOCKS CORE [MODEL_TRIALS]");
  const auto di = readFixture(argv[1]);
  const int rate = std::stoi(argv[2]), block = std::stoi(argv[3]), factor = std::stoi(argv[4]);
  const std::string tier = argv[5];
  const int count = std::stoi(argv[6]), core = std::stoi(argv[7]);
  require((rate == 48000 || rate == 44100) && (block == 64 || block == 128) &&
              (factor == 1 || factor == 2 || factor == 4) && (tier == "lite" || tier == "full") &&
              count > 0 && count <= 100000 && core >= -1, "unsupported case");
  const double size = tier == "lite" ? 0.0 : 1.0;
  juce::ScopedJuceInitialiser_GUI juceInit;
  ::testing::InitGoogleTest(&argc, argv);
  TONE3000Processor::disableMachineDefaultParametersForTesting();
  const auto factory = nam::a2::set_factory(nullptr);
  require(factory != nullptr, "A2 factory not registered, link the entire NAM archive");
  nam::a2::set_factory(factory);
  juce::FileLogger log(juce::File::getCurrentWorkingDirectory().getChildFile("processor.log"),
                       "TONE3000 processor benchmark");
  juce::Logger::setCurrentLogger(&log);
  auto proc = std::make_unique<ChainTestProcessor>();
  prepare(*proc, rate, block, factor, size);
  pinAudioThread(core);
  std::cout << "kernel=" << (size == 0 ? nam_a2lite_instruction_set() : nam_a2full_instruction_set())
            << '\n';
  render(*proc, di, rate, block, count);
  if (argc == 9)
    timeModel(di, size, std::stoi(argv[8]));
  checkRig(*proc, factor, size);
  return 0;
} catch (const std::exception& e) {
  std::cerr << "ProcessorBench failed: " << e.what() << '\n';
  return 1;
}
