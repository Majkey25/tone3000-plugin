#include "adapter.h"
#include "../benchmark.h"

namespace {
using Buffer = juce::AudioBuffer<float>;
using Params = StereoOffsetParams;
constexpr double rate = 48000;

void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Offset check failed: %s\n", message);
        std::exit(1);
    }
}

Buffer signal(double sampleRate) {
    Buffer data(2, 32768);
    for (int i = 0; i < data.getNumSamples(); ++i) {
        const double t = juce::MathConstants<double>::twoPi * i / sampleRate;
        data.setSample(0, i, static_cast<float>(0.4 * std::sin(113 * t) + 0.2 * std::cos(2337 * t)));
        data.setSample(1, i, static_cast<float>(0.3 * std::sin(317 * t) - 0.2 * std::cos(1711 * t)));
    }
    return data;
}

template<class Engine>
float run(Engine& engine, const Buffer& input, Buffer& work, int index, const Params& params, bool on) {
    const auto n = work.getNumSamples();
    const int start = (index % (input.getNumSamples() / n)) * n;
    for (int ch = 0; ch < 2; ++ch)
        work.copyFrom(ch, 0, input, ch, start, n);
    engine.setTarget(params, on);
    if (engine.isRunning())
        engine.process(work);
    return work.getSample(0, n - 1) + work.getSample(1, n - 1);
}

void verify(double sampleRate) {
    const auto input = signal(sampleRate);
    StereoOffset ref;
    BloodOffset blood;
    ref.prepare(sampleRate, 256);
    blood.prepare(sampleRate, 256);
    float samples = 0, meter = 0;
    int index = 0;
    // The production wobble generator chooses a private random seed. Compare
    // both engines with zero depth and test the active generator separately.
    const auto step = [&](int frames, Params p, bool on) {
        Buffer a(2, frames), b(2, frames);
        for (int elapsed = 0; elapsed < sampleRate * 0.12; elapsed += frames, ++index) {
            run(ref, input, a, index, p, on);
            run(blood, input, b, index, p, on);
            require(ref.isRunning() == blood.isRunning(), "glide lifecycle");
            const auto corr = std::abs(ref.correlation() - blood.correlation());
            require(std::isfinite(corr), "invalid correlation");
            meter = std::max(meter, corr);
            for (int ch = 0; ch < 2; ++ch)
                for (int j = 0; j < frames; ++j) {
                    const auto delta = std::abs(a.getSample(ch, j) - b.getSample(ch, j));
                    require(std::isfinite(delta), "invalid audio");
                    samples = std::max(samples, delta);
                }
        }
        require(ref.isRunning() == on, "transition has not settled");
    };
    step(64, Params{}, false);
    step(17, Params::fromNormalized(1.0f), true);
    step(64, Params::fromNormalized(0.637f), true);
    step(127, Params::fromNormalized(0.122f, 0, 0.34f, false, true, true), true);
    step(256, Params::fromNormalized(0.733f, 0, 0.74f, false, true, true), true);
    step(64, Params{}, false);
    step(31, Params::fromNormalized(0.5f), true);
    std::printf("CHECK,offset/transitions,%.0f,max_abs,%.9g,meter_max_abs,%.9g\n", sampleRate, samples, meter);
    require(samples < 2e-5f && meter < 2e-5f, "StereoOffset mismatch");
}

// Use the public production primitives with known initial values. This
// isolates the wobble and fractional read without changing StereoOffset.
void verifyWobble() {
    DeckWobble walk;
    walk.prepare(rate);
    walk.random.setSeed(25791);
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delay(1218);
    delay.prepare({rate, 64, 1});
    offset_State s{};
    s.seed = walk.random.getSeed();
    s.wobble_k = walk.coeff;
    s.wobble_norm = walk.norm;
    s.scale = 48;
    s.delay = {200.25f, 200.25f, 0, 0};
    s.depth = {0.6f, 0.6f, 0, 0};
    std::vector<float> line(1220);
    const auto input = signal(rate);
    float peak = 0;
    for (int i = 0; i < input.getNumSamples(); i += 64) {
        float actual[64], other[64]{};
        std::copy_n(input.getReadPointer(0, i), 64, actual);
        require(offset_process(&s, line.data(), line.size(), actual, 64, other, 64, 0) == 1, "wobble call");
        for (int j = 0; j < 64; ++j) {
            const float drift = kDeckWobbleMaxMs * 0.6f * walk.next();
            const auto limit = static_cast<float>(std::max(0, i + j - 2));
            delay.pushSample(0, input.getSample(0, i + j));
            const float ref = delay.popSample(0, std::min(limit, 200.25f + drift * 48.0f));
            const float delta = std::abs(ref - actual[j]);
            require(std::isfinite(delta), "invalid wobble");
            peak = std::max(peak, delta);
        }
    }
    std::printf("CHECK,offset/seeded-wobble,max_abs,%.9g\n", peak);
    require(peak < 2e-5f, "wobble mismatch");
}

void compare(int frames, const char* name, Params p, bool on) {
    StereoOffset ref;
    BloodOffset blood;
    ref.prepare(rate, frames);
    blood.prepare(rate, frames);
    const auto input = signal(rate);
    Buffer a(2, frames), b(2, frames);
    bench::compare(std::string("offset/") + name, frames, rate,
                   [&] { ref.forceIdle(); }, [&] { blood.forceIdle(); },
                   [&](int i) { return run(ref, input, a, i, p, on); },
                   [&](int i) { return run(blood, input, b, i, p, on); });
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    for (double sampleRate : {44100.0, 48000.0, 96000.0})
        verify(sampleRate);
    verifyWobble();
    for (int frames : {64, 256}) {
        compare(frames, "idle", Params{}, false);
        compare(frames, "fractional", Params::fromNormalized(0.637f), true);
        compare(frames, "crossover-diffuse", Params::fromNormalized(0.122f, 0, 0.34f, false, true, true), true);
    }
}
