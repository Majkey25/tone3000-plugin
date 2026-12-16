// Load the real VST3 factory in a single-purpose Windows host.
// No device is opened, and test profiles must be isolated at build time.
#define NOMINMAX
#include <windows.h>
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
static void check(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

static IConnectionPoint* point(FUnknown* src) {
  IConnectionPoint* cp = nullptr;
  check(src->queryInterface(IConnectionPoint_iid, reinterpret_cast<void**>(&cp)) == 0 && cp, "no connection point");
  return cp;
}
static std::vector<float> samples(const std::string& path, size_t count) {
  std::ifstream in(path, std::ios::binary);
  std::vector<float> result(count);
  in.read(reinterpret_cast<char*>(result.data()), count * sizeof(float));
  check(in.good(), "short or missing audio file");
  return result;
}

int main(int argc, char** argv) try {
  check(argc == 2, "Pass the path to the test build inside the VST3 bundle");
  check(std::filesystem::path(argv[1]).is_absolute(), "Use an absolute module path");
  check(SUCCEEDED(OleInitialize(nullptr)), "OLE");
  const auto dll = LoadLibraryExA(argv[1], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  check(dll != nullptr, "cannot load VST3");
  auto init = (bool(PLUGIN_API*)()) GetProcAddress(dll, "InitDll");
  auto end = (bool(PLUGIN_API*)()) GetProcAddress(dll, "ExitDll");
  auto get = (IPluginFactory*(PLUGIN_API*)()) GetProcAddress(dll, "GetPluginFactory");
  check(init && end && get && init(), "exports");
  auto* factory = get();
  IComponent* audio = nullptr;
  for (int i = 0; i < factory->countClasses(); ++i) {
    PClassInfo info{};
    if (factory->getClassInfo(i, &info) == kResultOk && strcmp(info.category, kVstAudioEffectClass) == 0) {
      check(std::string(info.name) == "TONE3000", "wrong effect");
      check(factory->createInstance(info.cid, IComponent_iid, reinterpret_cast<void**>(&audio)) == 0, "create audio");
      break;
    }
  }
  check(audio && audio->initialize(nullptr) == 0, "no audio component");
  TUID cid{};
  IEditController* ctrl = nullptr;
  check(audio->getControllerClassId(cid) == 0 && factory->createInstance(cid, IEditController_iid, reinterpret_cast<void**>(&ctrl)) == 0, "create edit");
  check(ctrl && ctrl->initialize(nullptr) == 0, "edit init failed");
  auto* a = point(audio);
  auto* c = point(ctrl);
  check(a->connect(c) == 0 && c->connect(a) == 0, "connect");
  IAudioProcessor* processor = nullptr;
  check(audio->queryInterface(IAudioProcessor_iid, (void**)&processor) == kResultOk && processor, "processor");
  constexpr int frames = 49157;
  const auto phrase = samples("phrase.f32", frames);
  const auto render = [&](int rate, int channels, int block, bool variable) {
    SpeakerArrangement bus = channels == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
    check(processor->setBusArrangements(&bus, 1, &bus, 1) == kResultOk, "bus layout");
    check(audio->activateBus(kAudio, kInput, 0, true) == 0, "input");
    check(audio->activateBus(kAudio, kOutput, 0, true) == 0, "output");
    ProcessSetup setup{kRealtime, kSample32, block, static_cast<double>(rate)};
    check(processor->setupProcessing(setup) == kResultOk, "setupProcessing");
    check(audio->setActive(true) == kResultOk, "setActive");
    check(processor->setProcessing(true) == kResultOk, "start");
    float l[512], r[512], outL[512], outR[512];
    float* src[]{l, r};
    float* dst[]{outL, outR};
    AudioBusBuffers input, output;
    input.numChannels = output.numChannels = channels;
    input.channelBuffers32 = src;
    output.channelBuffers32 = dst;
    ProcessData data;
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;

    data.numInputs = data.numOutputs = 1;
    data.inputs = &input;
    data.outputs = &output;
    std::vector<float> result(channels * frames);
    int idx = 0;
    // Feed the same silence before each phrase, including after reactivation.
    for (int i = -8192; i < frames;) {
      constexpr int sizes[]{1, 17, 127, 3, 257, 64, 512};
      const int requested = variable ? sizes[idx++ % std::size(sizes)] : block;
      const int n = std::min(requested, i < 0 ? -i : frames - i);
      data.numSamples = n;
      for (int j = 0; j < n; ++j)
        l[j] = r[j] = i < 0 ? 0.0f : phrase[i + j];
      input.silenceFlags = output.silenceFlags = 0;
      check(processor->process(data) == kResultOk, "process");
      if (i >= 0)
        for (int ch = 0; ch < channels; ++ch)
          std::copy_n(dst[ch], n, result.begin() + ch * frames + i);
      i += n;
    }
    check(processor->setProcessing(false) == kResultOk, "stop");
    check(audio->setActive(false) == kResultOk, "deactivate");
    return result;
  };

  std::cout << "rate_hz,channels,buffer,reported_delay_samples,frames_per_channel,peak,max_delta" << std::endl;
  int failures = 0;
  for (const int rate : {22050, 32000, 44100, 48000, 88200, 96000, 192000}) {
    for (const int channels : {1, 2}) {
      for (int hint : {16, 64, 127, 512, 0}) {
        // Zero in the CSV denotes irregular callbacks under a 512-frame maximum.
        const int block = hint ? hint : 512;
        const auto first = render(rate, channels, block, !hint);
        const auto latency = processor->getLatencySamples();
        const auto replay = render(rate, channels, block, !hint);
        check(processor->getLatencySamples() == latency, "latency changed across prepares");
        float peak = 0, diff = 0;
        for (size_t i = 0; i < first.size(); ++i) {
          check(std::isfinite(first[i]) && std::isfinite(replay[i]), "non-finite sample");
          peak = std::max(peak, std::abs(first[i]));
          diff = std::max(diff, std::abs(first[i] - replay[i]));
        }
        if (peak < .0001f || diff != 0 || (rate == 96000 && latency != 45) || (rate == 48000 && latency != 0))
          ++failures;
        std::cout << rate << ',' << channels << ',' << hint << ',' << latency << ','
                  << frames << ',' << peak << ',' << diff << std::endl;
      }
    }
  }
  processor->release();
  a->disconnect(c);
  c->disconnect(a);
  a->release();
  c->release();
  ctrl->terminate();
  ctrl->release();
  audio->terminate();
  audio->release();
  factory->release();
  end();
  FreeLibrary(dll);
  OleUninitialize();
  check(failures == 0, "VST3 audio mismatch");
  std::cerr << "Clean shutdown PASS" << std::endl;
  return 0;
} catch (const std::exception& e) {
  std::cerr << "FAIL " << e.what() << std::endl;
  return 1;
}
