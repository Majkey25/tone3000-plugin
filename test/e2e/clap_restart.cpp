// Minimal CLAP host for #251. Run via clap_restart.py so a stuck plugin cannot
// also block the timeout. Each phase is logged before entering the plugin.
#include <clap/clap.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <future>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
#endif

namespace {
constexpr int kRate = 48000;
constexpr int kBlock = 512;
constexpr int kLargeBlock = 2048;
constexpr double kUnity = 0.5;
constexpr double kMinusSix = 0.375;  // outputLevel covers +/-24 dB

void require(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

template <typename F>
struct OnExit {
  F fn;
  ~OnExit() { fn(); }
};

const auto mainThread = std::this_thread::get_id();
thread_local bool audioThread = false;
std::atomic<bool> pendingCallback{false};
std::atomic<int> restartRequests{0};
const clap_host_thread_check_t threads{
    [](const clap_host_t*) { return std::this_thread::get_id() == mainThread; },
    [](const clap_host_t*) { return audioThread; }};
const clap_host_latency_t latency{[](const clap_host_t*) {}};
const clap_host_t host{
    CLAP_VERSION, nullptr, "TONE3000 restart test", "TONE3000", "", "1",
    [](const clap_host_t*, const char* id) -> const void* {
      if (!std::strcmp(id, CLAP_EXT_THREAD_CHECK))
        return &threads;
      if (!std::strcmp(id, CLAP_EXT_LATENCY))
        return &latency;
      return nullptr;
    },
    // The test already schedules a full restart after each pair of passes.
    [](const clap_host_t*) { ++restartRequests; }, [](const clap_host_t*) {},
    [](const clap_host_t*) { pendingCallback = true; }};

void pump(const clap_plugin_t* p) {
#ifdef _WIN32
  MSG msg{};
  while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
#elif defined(__APPLE__)
  CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true);
#endif
  if (pendingCallback.exchange(false))
    p->on_main_thread(p);
}

template <typename T>
const T* extension(const clap_plugin_t* p, const char* id) {
  auto* ext = static_cast<const T*>(p->get_extension(p, id));
  require(ext != nullptr, id);
  return ext;
}

const clap_output_events_t outEvents{
    nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
const clap_input_events_t noEvents{
    nullptr, [](const clap_input_events_t*) { return 0u; },
    [](const clap_input_events_t*, uint32_t) -> const clap_event_header_t* { return nullptr; }};

struct Level {
  const clap_plugin_t* p;
  const clap_plugin_params_t* params;
  clap_param_info_t info{};

  explicit Level(const clap_plugin_t* plugin)
      : p(plugin), params(extension<clap_plugin_params_t>(p, CLAP_EXT_PARAMS)) {
    for (uint32_t i = 0; i < params->count(p); ++i) {
      if (params->get_info(p, i, &info) && !std::strcmp(info.name, "outputLevel"))
        return;
    }
    throw std::runtime_error("missing outputLevel");
  }

  void check(double expected) const {
    double value = 0;
    require(params->get_value(p, info.id, &value) && std::abs(value - expected) < 1e-5,
            "outputLevel readback");
  }

  void set(double value) const {
    clap_event_param_value_t event{{sizeof(event), 0, CLAP_CORE_EVENT_SPACE_ID,
                                    CLAP_EVENT_PARAM_VALUE, 0},
                                   info.id, info.cookie, -1, -1, -1, -1, value};
    const clap_input_events_t in{
        &event, [](const clap_input_events_t*) { return 1u; },
        [](const clap_input_events_t* e, uint32_t i) {
          return i ? nullptr : &static_cast<const clap_event_param_value_t*>(e->ctx)->header;
        }};
    params->flush(p, &in, &outEvents);
    check(value);
  }
};

void restoreLevel(const clap_plugin_t* p, const Level& level) {
  const auto* state = extension<clap_plugin_state_t>(p, CLAP_EXT_STATE);
  level.set(kMinusSix);
  std::string bytes;
  const clap_ostream_t sink{
      &bytes, [](const clap_ostream_t* s, const void* buf, uint64_t size) -> int64_t {
        static_cast<std::string*>(s->ctx)->append(static_cast<const char*>(buf), size);
        return static_cast<int64_t>(size);
      }};
  std::puts("state.save");
  require(state->save(p, &sink) && !bytes.empty(), "save state");
  level.set(kUnity);  // A no-op load must fail the readback below.
  std::string_view remaining(bytes);
  const clap_istream_t source{
      &remaining, [](const clap_istream_t* s, void* buf, uint64_t size) -> int64_t {
        auto& data = *static_cast<std::string_view*>(s->ctx);
        const auto n = std::min<uint64_t>(size, data.size());
        std::memcpy(buf, data.data(), n);
        data.remove_prefix(n);
        return static_cast<int64_t>(n);
      }};
  std::printf("state.load bytes=%zu\n", bytes.size());
  require(state->load(p, &source), "load state");
  pump(p);
  level.check(kMinusSix);
}

using Energy = std::array<double, 2>;

Energy process(const clap_plugin_t* p, int block) {
  audioThread = true;
  OnExit clearThread{[] { audioThread = false; }};
  std::puts("start_processing");
  require(p->start_processing(p), "start_processing");
  OnExit stop{[&] {
    std::puts("stop_processing");
    p->stop_processing(p);
  }};
  float data[4][kLargeBlock]{};
  float* src[]{data[0], data[1]};
  float* dst[]{data[2], data[3]};
  clap_audio_buffer_t input{src, nullptr, 2, 0, 0}, output{dst, nullptr, 2, 0, 0};
  clap_process_t job{-1, 0, nullptr, &input, &output, 1, 1, &noEvents, &outEvents};
  Energy energy{};
  std::puts("process");
  // 375 Hz at 48 kHz. Measure after settling and include a short final block.
  for (int pos = 0; pos < 16384 + 128; pos += block) {
    const int frames = std::min(block, 16384 + 128 - pos);
    job.frames_count = frames;
    for (int i = 0; i < frames; ++i) {
      src[0][i] = src[1][i] = 0.2f * std::sin(std::numbers::pi_v<float> * (i % 128) / 64);
      dst[0][i] = dst[1][i] = std::numeric_limits<float>::quiet_NaN();
    }
    require(p->process(p, &job) != CLAP_PROCESS_ERROR, "process error");
    for (int ch = 0; ch < 2; ++ch) {
      for (int i = 0; i < frames; ++i) {
        const double sample = dst[ch][i];
        require(std::isfinite(sample), "non-finite or unwritten audio");
        if (pos >= 8192)
          energy[ch] += sample * sample;
      }
    }
  }
  return energy;
}

void exercise(const clap_plugin_t* p) {
  const auto* ports = extension<clap_plugin_audio_ports_t>(p, CLAP_EXT_AUDIO_PORTS);
  for (bool input : {true, false}) {
    clap_audio_port_info_t info{};
    require(ports->count(p, input) == 1 && ports->get(p, 0, input, &info) &&
                info.channel_count == 2,
            "expected one stereo input and output");
  }
  const auto* render = extension<clap_plugin_render_t>(p, CLAP_EXT_RENDER);
  require(!render->has_hard_realtime_requirement(p), "offline render unavailable");
  const Level level(p);
  level.set(kUnity);
  Energy reference{};
  auto run = [&](clap_plugin_render_mode mode, int block, bool baseline = false) {
    std::printf("render.set %s block=%d\n", mode == CLAP_RENDER_OFFLINE ? "offline" : "realtime",
                block);
    require(render->set(p, mode), "render.set");
    std::puts("activate");
    require(p->activate(p, kRate, 1, block), "activate");
    OnExit deactivate{[&] {
      std::puts("deactivate");
      p->deactivate(p);
      pump(p);
    }};
    // Stop/start a second time without a prepare, then fully deactivate.
    for (int i = 0; i < 2; ++i) {
      auto audio = std::async(std::launch::async, process, p, block);
      while (audio.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        pump(p);
      const auto energy = audio.get();
      pump(p);
      level.check(baseline ? kUnity : kMinusSix);
      if (baseline && i == 0)
        reference = energy;
      for (int ch = 0; ch < 2; ++ch) {
        require(energy[ch] > 1e-6, "silent output");
        const auto db = 10 * std::log10(energy[ch] / reference[ch]);
        std::printf("pass=%d ch=%d relative_db=%.4f\n", i + 1, ch, db);
        require(std::abs(db - (baseline ? 0 : -6)) < 0.1, "wrong gain after restart");
      }
    }
  };
  run(CLAP_RENDER_REALTIME, kBlock, true);
  restoreLevel(p, level);
  run(CLAP_RENDER_REALTIME, kBlock);
  for (int i = 0; i < 8; ++i) {
    std::printf("cycle=%d\n", i + 1);
    run(CLAP_RENDER_OFFLINE, i % 2 ? kLargeBlock : kBlock);
    run(CLAP_RENDER_REALTIME, kBlock);
  }
  std::printf("request_restart=%d\n", restartRequests.load());
}

void test(const std::filesystem::path& path) {
#ifdef _WIN32
  auto lib = LoadLibraryExW(path.c_str(), nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  require(lib != nullptr, "LoadLibraryExW");
  OnExit unload{[&] { FreeLibrary(lib); }};
  auto* entry = reinterpret_cast<const clap_plugin_entry_t*>(GetProcAddress(lib, "clap_entry"));
#else
  auto binary = path;
#ifdef __APPLE__
  binary /= "Contents/MacOS/TONE3000";
#endif
  auto* lib = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!lib)
    throw std::runtime_error(dlerror());
  OnExit unload{[&] { dlclose(lib); }};
  auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
#endif
  const auto utf8 = path.u8string();
  require(entry && clap_version_is_compatible(entry->clap_version) &&
              entry->init(reinterpret_cast<const char*>(utf8.c_str())),
          "CLAP entry");
  OnExit deinit{[&] {
    std::puts("deinit");
    entry->deinit();
  }};
  auto* factory = static_cast<const clap_plugin_factory_t*>(
      entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  require(factory != nullptr, "CLAP factory");
  const auto* p = factory->create_plugin(factory, &host, "com.tone3000.plugin");
  require(p != nullptr, "create TONE3000");
  OnExit destroy{[&] {
    std::puts("destroy");
    p->destroy(p);
  }};
  require(p->init(p), "init");
  exercise(p);
}
}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  try {
    require(argc == 2, "usage: clap_restart <TONE3000.clap>");
    std::puts("load");
    test(std::filesystem::absolute(argv[1]));
    std::puts("PASS clap_restart");
    return 0;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
  }
}
