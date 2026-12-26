#include "adapter.h"
#include "../benchmark.h"

#include <array>
#include <type_traits>

namespace {
using Buffer = juce::AudioBuffer<float>;
using Params = NoiseGate::Params;

enum class Mode { open, closed, bursts, sweep };

float signal(Mode mode, int channel, int sample, int rate) {
    const auto t = static_cast<double>(sample) / rate;
    const auto phase = juce::MathConstants<double>::twoPi * t;
    const auto carrier = std::sin(phase * (channel ? 617.0 : 1000.0) + 0.1);
    const auto floor = 0.0002 * (std::sin(phase * 50) + std::sin(phase * 17000)) + 0.0001 * carrier;
    if (mode == Mode::closed)
        return static_cast<float>(floor);
    if (mode == Mode::open)
        return static_cast<float>(0.6 * carrier);
    // Stagger attacks and retriggers. The low level remains audible while
    // the gain falls and makes even a one-frame hold error measurable.
    const auto ms = (1000LL * sample / rate + 97 * channel) % 400;
    const auto level = ms < 20 || (ms >= 75 && ms < 85) ? 0.4 : (ms >= 230 && ms < 265 ? 0.07 : 0.0);
    return static_cast<float>(level * carrier + floor);
}

Params settings(Mode mode, int block) {
    if (mode == Mode::sweep) {
        constexpr Params changes[] = {
            {-40, 500, 0, 80}, {-40, 5, 0, 80}, {-18, 5, 200, 20},
            {-18, 5, 0, 20}, {0, 10, 0, 40}, {-100, 25, 30, 60},
            {-95, 250, 45, 50}, {-25, 30, 12.35f, 35}, {}
        };
        return changes[(block / 7) % std::size(changes)];
    }
    return {-20, 10, 12.35f, 80};
}

template<class Gate>
void process(Gate& gate, Buffer& b, Params p) {
    gate.setParams(p);
    if constexpr (std::is_same_v<Gate, BloodGate>) {
        if (!gate.process(b)) {
            std::fprintf(stderr, "Gate FFI error (trap %d)\n", blood_last_trap_code());
            std::exit(1);
        }
    } else {
        gate.process(b);
    }
}

bool check(int rate) {
    NoiseGate cpp;
    BloodGate blood;
    cpp.prepare(rate);
    blood.prepare(rate);
    float worst = 0;
    int checked = 0;
    auto compare = [&](Buffer& a, Params p) {
        Buffer b(a);
        process(cpp, a, p);
        process(blood, b, p);
        for (int ch = 0; ch < a.getNumChannels(); ++ch) {
            for (int i = 0; i < a.getNumSamples(); ++i) {
                const auto error = std::abs(a.getSample(ch, i) - b.getSample(ch, i));
                if (!std::isfinite(error))
                    return false;
                worst = std::max(worst, error);
            }
        }
        checked += a.getNumSamples();
        return true;
    };

    // The first impulse must pass at frame zero. Reset and re-prepare must
    // clear the previous attack and reproduce exactly the same response.
    float initial = 0;
    for (int pass = 0; pass < 3; ++pass) {
        if (pass == 1) {
            cpp.reset();
            blood.reset();
        } else if (pass == 2) {
            cpp.prepare(rate);
            blood.prepare(rate);
        }
        Buffer impulse(3, 64);
        impulse.clear();
        impulse.setSample(0, 0, 1.0f);
        impulse.setSample(2, 0, 0.5f);
        if (!compare(impulse, {}))
            return false;
        if (pass == 0)
            initial = impulse.getSample(0, 0);
        if (initial <= 0 || impulse.getSample(0, 0) != initial || impulse.getSample(2, 0) != 0.5f ||
            impulse.getMagnitude(1, 0, 64) != 0 || impulse.getMagnitude(0, 1, 63) != 0)
            return false;
    }

    constexpr int sizes[] = {1, 2, 7, 31, 64, 127, 128, 255, 512, 1023, 8192};
    for (const auto p : {Params{-20, 5, 0, 80}, Params{-20, 50, 20, 40}, Params{-20, 500, 200, 20},
                         Params{-20, 12, 12.35f, 80}, Params{}}) {
        cpp.reset();
        blood.reset();
        const bool automate = p.thresholdDb == -80;
        int offset = 0;
        for (int block = 0; offset < rate; ++block) {
            const int frames = std::min(rate - offset, sizes[block % std::size(sizes)]);
            const int channels = automate ? 1 + block % 3 : 2;
            Buffer a(channels, frames);
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < frames; ++i)
                    a.setSample(ch, i, signal(Mode::bursts, ch, offset + i, rate));
            if (!compare(a, automate ? settings(Mode::sweep, block) : p))
                return false;
            offset += frames;
        }
    }
    std::printf("CHECK,gate,%d,frames=%d,latency=0,max_abs=%.9g\n", rate, checked, worst);
    return worst == 0;
}

void measure(int rate, int frames, int channels, Mode mode, const char* label) {
    NoiseGate cpp;
    BloodGate blood;
    // One fresh block per invocation. Both runs use the same storage, with
    // input restored outside the timer before each half of a pair.
    constexpr int blocks = 640; // 128 warm-up + 256 throughput + 256 callback samples
    Buffer source(channels, frames * blocks);
    Buffer working(channels, frames * blocks);
    std::vector<Buffer> views;
    views.reserve(blocks);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < source.getNumSamples(); ++i)
            source.setSample(ch, i, signal(mode, ch, i, rate));
    std::vector<Params> params;
    for (int i = 0; i < blocks; ++i) {
        views.emplace_back(working.getArrayOfWritePointers(), channels, i * frames, frames);
        params.push_back(settings(mode, i));
    }
    auto init = [&](auto& gate) {
        gate.prepare(rate);
        for (int ch = 0; ch < channels; ++ch)
            working.copyFrom(ch, 0, source, ch, 0, source.getNumSamples());
    };
    auto run = [&](auto& gate, int i) {
        auto& b = views.at(i);
        process(gate, b, params[i]);
        return b.getSample((channels - 1) & i, frames - 1);
    };
    bench::compare(std::string("gate/") + label, frames, rate,
                   [&] { init(cpp); }, [&] { init(blood); },
                   [&](int i) { return run(cpp, i); }, [&](int i) { return run(blood, i); });
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    for (int rate : {44100, 48000, 88200, 96000, 176400, 192000})
        if (!check(rate)) {
            std::fprintf(stderr, "Gate failed at %d Hz\n", rate);
            return 1;
        }
    std::printf("RESOURCE,gate,cpp_instance_bytes=%zu,blood_instance_bytes=%zu,blood_history_bytes=%zu\n",
                sizeof(NoiseGate), sizeof(BloodGate), sizeof(gate_History));
    for (int frames : {64, 128, 512}) {
        measure(48000, frames, 1, Mode::bursts, "mono");
        measure(48000, frames, 2, Mode::open, "open");
        measure(48000, frames, 2, Mode::closed, "closed");
        measure(48000, frames, 2, Mode::bursts, "stereo");
        measure(48000, frames, 2, Mode::sweep, "automation");
        measure(96000, frames, 2, Mode::bursts, "stereo");
    }
}
