// Load the real VST3 factory in a single-purpose Windows host.
// No device is opened, and test profiles must be isolated at build time.
#define NOMINMAX
#include <windows.h>
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <filesystem>
#include <cmath>
#include <cstring>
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

// The component borrows each stream for a synchronous getState or setState.
class StateStream final : public IBStream {
  int64 cursor = 0;
  uint32 count = 1;
  static constexpr int64 maxBytes = 64000000;

public:
  std::string bytes;
  tresult PLUGIN_API queryInterface(const TUID id, void** result) override {
    *result = nullptr;
    if (memcmp(id, IBStream_iid, 16) && memcmp(id, FUnknown_iid, 16))
      return kNoInterface;
    *result = static_cast<IBStream*>(this);
    addRef();
    return kResultOk;
  }
  uint32 PLUGIN_API addRef() override { return ++count; }
  uint32 PLUGIN_API release() override { return --count; }

  tresult PLUGIN_API read(void* buf, int32 n, int32* done) override {
    if (n < 0 || cursor > int64(bytes.size()))
      return kInvalidArgument;
    const auto size = std::min<int64>(n, int64(bytes.size()) - cursor);
    if (size > 0) memcpy(buf, bytes.data() + cursor, static_cast<size_t>(size));
    if (done) *done = static_cast<int32>(size);
    cursor += size;
    return kResultOk;
  }

  tresult PLUGIN_API write(void* buf, int32 n, int32* done) override {
    if (n < 0 || n > maxBytes - cursor)
      return kResultFalse;
    if (cursor + n > int64(bytes.size())) bytes.resize(cursor + n);
    if (n > 0) memcpy(bytes.data() + cursor, buf, n);
    cursor += n;
    if (done) *done = n;
    return kResultOk;
  }

  tresult PLUGIN_API seek(int64 pos, int32 mode, int64* result) override {
    const auto base = mode == kIBSeekSet ? 0 : mode == kIBSeekCur ? cursor : int64(bytes.size());
    if (pos < -base || pos > maxBytes - base)
      return kResultFalse;
    cursor = base + pos;
    if (result) *result = cursor;
    return kResultOk;
  }

  tresult PLUGIN_API tell(int64* result) override {
    *result = cursor;
    return kResultOk;
  }
};

// A single host-supplied CC point at the beginning of the current block.
// The wrappers only read these stack-owned queues during process().
class PedalChange final : public IParameterChanges, public IParamValueQueue {
public:
  ParamID id{};
  ParamValue value{};

  tresult PLUGIN_API queryInterface(const TUID uid, void** result) override {
    if (!memcmp(uid, IParameterChanges_iid, 16) || !memcmp(uid, FUnknown_iid, 16))
      *result = static_cast<IParameterChanges*>(this);
    else if (!memcmp(uid, IParamValueQueue_iid, 16))
      *result = static_cast<IParamValueQueue*>(this);
    else {
      *result = nullptr;
      return kNoInterface;
    }
    addRef();
    return kResultOk;
  }
  uint32 PLUGIN_API addRef() override { return ++refs; }
  uint32 PLUGIN_API release() override { return --refs; }
  int32 PLUGIN_API getParameterCount() override { return 1; }
  IParamValueQueue* PLUGIN_API getParameterData(int32 i) override { return i == 0 ? this : nullptr; }
  IParamValueQueue* PLUGIN_API addParameterData(const ParamID&, int32&) override { return nullptr; }
  ParamID PLUGIN_API getParameterId() override { return id; }
  int32 PLUGIN_API getPointCount() override { return 1; }
  tresult PLUGIN_API getPoint(int32 i, int32& offset, ParamValue& v) override {
    if (i != 0) return kInvalidArgument;
    offset = 0;
    v = value;
    return kResultOk;
  }
  tresult PLUGIN_API addPoint(int32, ParamValue, int32&) override { return kNotImplemented; }

private:
  uint32 refs = 1;
};

static IConnectionPoint* point(FUnknown* src) {
  IConnectionPoint* cp = nullptr;
  check(src->queryInterface(IConnectionPoint_iid, reinterpret_cast<void**>(&cp)) == kResultOk && cp,
        "no connection point");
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
  check(argc == 3 && std::string(argv[1]) == "--isolated-profile",
        "Run only with an isolated user profile. Pass --isolated-profile and the absolute module path.");
  const std::filesystem::path module(argv[2]);
  check(module.is_absolute() && module.filename() == "TONE3000.vst3", "wrong module path");
  check(SUCCEEDED(OleInitialize(nullptr)), "OLE");
  const auto dll = LoadLibraryW(module.c_str());
  check(dll, "cannot load VST3");
  auto init = reinterpret_cast<bool (PLUGIN_API*)()>(GetProcAddress(dll, "InitDll"));
  auto end = reinterpret_cast<bool (PLUGIN_API*)()>(GetProcAddress(dll, "ExitDll"));
  auto get = reinterpret_cast<IPluginFactory* (PLUGIN_API*)()>(GetProcAddress(dll, "GetPluginFactory"));
  check(init && end && get && init(), "exports");
  auto* factory = get();
  check(factory, "missing VST3 factory");
  IComponent* audio = nullptr;
  for (int i = 0; i < factory->countClasses(); ++i) {
    PClassInfo info{};
    if (factory->getClassInfo(i, &info) == kResultOk && strcmp(info.category, kVstAudioEffectClass) == 0) {
      check(std::string(info.name) == "TONE3000", "wrong effect");
      check(factory->createInstance(info.cid, IComponent_iid, reinterpret_cast<void**>(&audio)) == kResultOk,
            "create audio");
      break;
    }
  }
  check(audio && audio->initialize(nullptr) == kResultOk, "no audio component");
  TUID cid{};
  IEditController* ctrl = nullptr;
  check(audio->getControllerClassId(cid) == kResultOk &&
        factory->createInstance(cid, IEditController_iid, reinterpret_cast<void**>(&ctrl)) == kResultOk,
        "create controller");
  check(ctrl && ctrl->initialize(nullptr) == kResultOk, "controller init failed");
  auto* a = point(audio);
  auto* c = point(ctrl);
  check(a->connect(c) == kResultOk && c->connect(a) == kResultOk, "connect");
  IAudioProcessor* processor = nullptr;
  check(audio->queryInterface(IAudioProcessor_iid, reinterpret_cast<void**>(&processor)) == kResultOk &&
        processor, "processor");

  // Always reuse the same input frames, even when the host sample rate changes.
  constexpr int frames = 6 * 48000;
  const auto phrase = samples("phrase.f32", frames);
  const auto render = [&](const std::string& effect, int rate, int channels, int block, bool variable,
                          bool sweep = false) {
    SpeakerArrangement bus = channels == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
    check(processor->setBusArrangements(&bus, 1, &bus, 1) == kResultOk, "bus layout");
    check(audio->activateBus(kAudio, kInput, 0, true) == 0, "input");
    check(audio->activateBus(kAudio, kOutput, 0, true) == 0, "output");
    StateStream state;
    std::ifstream file(effect + ".state", std::ios::binary);
    state.bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    check(state.bytes.starts_with("T3KB"), "missing TONE3000 state");
    check(audio->setState(&state) == 0, "setState");
    StateStream saved;
    check(audio->getState(&saved) == 0 && saved.bytes.find("effectType") != std::string::npos &&
          saved.bytes.find(effect) != std::string::npos, "effect missing after state restore");
    PedalChange pedal;
    if (sweep) {
      IMidiMapping* mapping = nullptr;
      check(ctrl->queryInterface(IMidiMapping_iid, reinterpret_cast<void**>(&mapping)) == kResultOk &&
            mapping, "MIDI mapping");
      check(mapping->getMidiControllerAssignment(0, 0, 11, pedal.id) == kResultOk, "CC 11");
      mapping->release();
      check(audio->activateBus(kEvent, kInput, 0, true) == kResultOk, "event bus");
    }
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
    for (int i = -rate / 2; i < frames;) {
      constexpr int sizes[]{1, 17, 127, 3, 257, 64, 512};
      const int requested = variable ? sizes[idx++ % std::size(sizes)] : block;
      const int n = std::min(requested, i < 0 ? -i : frames - i);
      data.numSamples = n;
      for (int j = 0; j < n; ++j)
        l[j] = r[j] = i < 0 ? 0.0f : phrase[i + j];
      if (sweep && i >= 0) {
        const auto seconds = static_cast<double>(i) / rate;
        const auto position = std::clamp(std::min(seconds - 0.7, 3.6 - seconds), 0.0, 1.0);
        pedal.value = std::round(position * 127) / 127.0;
        data.inputParameterChanges = &pedal;
      }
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

  std::cout << "effect,rate,channels,buffer,reference,peak,max_delta" << std::endl;
  int failures = 0;
  for (const std::string effect : {"delay", "echo", "reverb", "chorus", "flanger", "phaser",
                                   "tremolo", "rotary", "octaver", "harmonizer", "whammy", "envelope"}) {
    for (const int rate : {48000, 44100, 96000}) {
      for (const int channels : {2, 1}) {
        const auto first = render(effect, rate, channels, 64, false);
        const auto compare = [&](const std::string& buffer, const std::string& basis,
                                const std::vector<float>& audio, const std::vector<float>& reference) {
          float peak = 0, diff = 0;
          check(audio.size() == reference.size(), "wrong frame count");
          for (size_t i = 0; i < audio.size(); ++i) {
            check(std::isfinite(audio[i]) && std::isfinite(reference[i]), "non-finite sample");
            peak = std::max(peak, std::abs(audio[i]));
            diff = std::max(diff, std::abs(audio[i] - reference[i]));
          }
          std::cout << effect << ',' << rate << ',' << channels << ',' << buffer << ',' << basis
                    << ',' << peak << ',' << diff << std::endl;
          if (peak <= 0.0001f || diff >= 0.00001f) ++failures;
        };
        if (rate == 48000 && channels == 2)
          compare("64", "processor", first, samples(effect + ".reference", frames * 2));
        if (rate == 48000 && channels == 2 && effect == "whammy")
          compare("64", "processor-cc11", render(effect, rate, channels, 64, false, true),
                  samples("pedal-cc.reference", frames * 2));
        for (const int block : {16, 257, 512})
          compare(std::to_string(block), "VST3-64", render(effect, rate, channels, block, false), first);
        // Keep the advertised maximum at 512 on consecutive activations.
        // This exercises fractional phase retention across a re-prepare.
        compare("variable", "VST3-64", render(effect, rate, channels, 512, true), first);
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
