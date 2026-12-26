#include "../benchmark.h"
#include "PitchShift.h"
#include "BloodPitchShift.h"

#include <array>
#include <cstdint>
#include <memory>
#include <numbers>

namespace {
using Buffer = juce::AudioBuffer<float>;

// Deterministic two-channel probe: independent sinusoids, noise bursts,
// attacks and quiet gaps. Nothing is read from or written to an audio device.
Buffer signal(int rate, int channels) {
    Buffer data(channels, rate);
    std::uint32_t seed = 0xa43d8e31;
    for (int i = 0; i < rate; ++i) {
        const double phase = 2.0 * std::numbers::pi * i / rate;
        const double t = (i % (rate / 8)) / double(rate);
        for (int ch = 0; ch < channels; ++ch) {
            seed = 1664525u * seed + 1013904223u;
            const double noise = double(seed >> 8) * 0x1p-24 - 0.5;
            const double s = std::sin((113 + 33 * ch) * phase) + 0.35 * std::sin(503 * phase);
            data.setSample(ch, i, t > .115 ? 0.f : float(.17 * s * std::exp(-21 * t)
                                                       + .23 * noise * std::exp(-510 * t)));
        }
    }
    return data;
}

struct Controls {
    float shift;
    int window = 1;
    float mix = 1;
    float limit = 0;
    bool enabled = true;
};

template<class Engine>
void configure(Engine& engine, Controls c) {
    engine.setParams({c.shift, c.limit, Engine::windowFromIndex(c.window), c.mix});
    engine.setEnabled(c.enabled);
}

void copyInput(Buffer& block, const Buffer& input, int offset) {
    for (int ch = 0; ch < block.getNumChannels(); ++ch)
        block.copyFrom(ch, 0, input, ch, offset, block.getNumSamples());
}

bool check(int rate, int channels) {
    PitchShift ref;
    cached::PitchShift cached;
    BloodPitchShift blood;
    ref.prepare(rate, 257);
    cached.prepare(rate, 257);
    blood.prepare(rate, 257);
    const auto input = signal(rate, channels);
    constexpr std::array sizes{1, 16, 63, 128, 31, 257, 47, 64};
    constexpr Controls cases[] = {
        {-2}, {24, 0}, {-24, 3, .6f, 3400}, {0, 2, 0}, {-4.25f, 0, .4f},
        {9, 3, 1, 5700}, {9, 3, 1, 5700, false}, {2, 1, .95f}
    };
    float maxBlood = 0, maxCache = 0;
    int minLatency = rate, maxLatency = 0;
    for (int start = 0, block = 0; start < rate; ++block) {
        const int n = std::min(rate - start, sizes[block % sizes.size()]);
        auto c = cases[start * 8 / rate];
        if (start >= rate * 7 / 8)
            c.shift = static_cast<float>(24.0 * (8.0 * start / rate - 7.0) - 12.0);
        configure(ref, c);
        configure(cached, c);
        configure(blood, c);
        Buffer a(channels, n), b(channels, n), d(channels, n);
        for (auto* p : {&a, &b, &d}) copyInput(*p, input, start);
        ref.process(a);
        cached.process(b);
        blood.process(d);
        const int expected = PitchShift::latencySamples(PitchShift::windowFromIndex(c.window), rate);
        minLatency = std::min(minLatency, expected);
        maxLatency = std::max(maxLatency, expected);
        if (ref.latencySamples() != expected || cached.latencySamples() != expected ||
            blood.latencySamples() != expected || cached.isRunning() != ref.isRunning() ||
            blood.isRunning() != ref.isRunning()) {
            std::fprintf(stderr, "Pitch latency or power mismatch at frame %d\n", start);
            return false;
        }
        for (int ch = 0; ch < channels; ++ch) {
            for (int i = 0; i < n; ++i) {
                const float y = a.getSample(ch, i);
                const float errCache = std::abs(y - b.getSample(ch, i));
                const float errBlood = std::abs(y - d.getSample(ch, i));
                if (!std::isfinite(errCache) || !std::isfinite(errBlood)) return false;
                maxCache = std::max(maxCache, errCache);
                maxBlood = std::max(maxBlood, errBlood);
            }
        }
        start += n;
    }
    std::printf("Pitch automation: rate=%d channels=%d latency=%d..%d samples "
                "max_abs_cached=%.9g max_abs_blood=%.9g\n", rate, channels,
                minLatency, maxLatency, maxCache, maxBlood);
    return maxBlood == 0 && maxCache == 0;
}

template<class Engine>
struct Stream {
    Buffer block;
    std::unique_ptr<Engine> processor;
    explicit Stream(int n) : block(2, n) {}
    void reset(int rate, float shift) {
        // prepare() alone retains the sample counter and filter state.
        processor = std::make_unique<Engine>();
        processor->prepare(rate, block.getNumSamples());
        configure(*processor, {shift});
    }
    float run(const Buffer& input, int i) {
        const int n = block.getNumSamples();
        copyInput(block, input, i * n % (input.getNumSamples() - n + 1));
        processor->process(block);
        return block.getSample(0, n - 1) + block.getSample(1, n - 1);
    }
};

template<class Reference>
void compare(const Buffer& input, int frames, float shift, const char* baseline) {
    Stream<Reference> ref(frames);
    Stream<BloodPitchShift> blood(frames);
    const int rate = input.getNumSamples();
    const auto name = std::string("Pitch-") + baseline + (shift < 0 ? "-down2" : "-up24");
    bench::compare(name, frames, rate, [&] { ref.reset(rate, shift); },
                   [&] { blood.reset(rate, shift); },
                   [&](int i) { return ref.run(input, i); },
                   [&](int i) { return blood.run(input, i); }, 11520);
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    for (int rate : {44100, 48000, 96000})
        for (int channels : {1, 2})
            if (!check(rate, channels)) return 1;
    const auto input = signal(48000, 2);
    for (int frames : {16, 64}) {
        for (float shift : {-2.f, 24.f}) {
            compare<PitchShift>(input, frames, shift, "stock");
            compare<cached::PitchShift>(input, frames, shift, "cached");
        }
    }
}
