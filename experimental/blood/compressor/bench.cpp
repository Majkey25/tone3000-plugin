// Adjacent-library comparison only. TONE3000 has no production compressor.
#include <juce_dsp/juce_dsp.h>
#include "adapter.h"
#include "../benchmark.h"

namespace {
using Reference = juce::dsp::Compressor<float>;
constexpr int maxBlock = 512;
constexpr int length = 32768;

struct Stereo {
    explicit Stereo(int n) : left(n), right(n) {}
    std::vector<float> left, right;
};

struct Settings {
    const char* name;
    float db, ratio, attackMs, releaseMs;
};

constexpr Settings cases[] = {
    {"below", 0, 4, 5, 100},
    {"active-2", -24, 2, 5, 100},
    {"active-4", -24, 4, 5, 100},
    {"active-8", -24, 8, 5, 100},
    {"active-3.5", -24, 3.5f, 5, 100},
    {"crossing", -12, 4, 1, 15},
};

void configure(Reference& ref, BloodCompressor& blood, double rate, Settings p) {
    ref.setThreshold(p.db);
    ref.setRatio(p.ratio);
    ref.setAttack(p.attackMs);
    ref.setRelease(p.releaseMs);
    blood.configure(rate, p.db, p.ratio, p.attackMs, p.releaseMs);
}

Stereo signal(double rate) {
    Stereo x(length);
    for (int i = 0; i < length; ++i) {
        const double t = 2.0 * std::numbers::pi * i / rate;
        const double amplitude = i % 4096 < 2048 ? 0.83 : 0.15;
        x.left[i] = static_cast<float>(amplitude * (0.8 * std::sin(110 * t) + 0.2 * std::sin(613 * t)));
        x.right[i] = static_cast<float>((0.97 - amplitude) * std::cos(223 * t));
    }
    return x;
}

void process(Reference& ref, const Stereo& x, int offset, Stereo& y, int n) {
    const float* in[]{x.left.data() + offset, x.right.data() + offset};
    float* out[]{y.left.data(), y.right.data()};
    const juce::dsp::AudioBlock<const float> source(in, 2, n);
    juce::dsp::AudioBlock<float> dest(out, 2, n);
    ref.process(juce::dsp::ProcessContextNonReplacing<float>(source, dest));
}

void process(BloodCompressor& blood, const Stereo& x, int offset, Stereo& y, int n) {
    if (!blood.process(x.left.data() + offset, x.right.data() + offset, y.left.data(), y.right.data(), n)) {
        std::fprintf(stderr, "Compressor ABI error %d\n", blood_last_trap_code());
        std::exit(1);
    }
}

bool verify(double rate) {
    Reference ref;
    ref.prepare({rate, maxBlock, 2});
    BloodCompressor blood;
    Stereo a(maxBlock), b(maxBlock);
    float maxError = 0;
    int samples = 0;
    const auto check = [&](const Stereo& input) {
        int offset = 0;
        while (offset < length) {
            for (int size : {1, 31, 64, 127, 512}) {
                const int n = std::min(length - offset, size);
                process(ref, input, offset, a, n);
                process(blood, input, offset, b, n);
                for (int i = 0; i < n; ++i) {
                    const float dl = std::abs(a.left[i] - b.left[i]);
                    const float dr = std::abs(a.right[i] - b.right[i]);
                    if (!std::isfinite(dl) || !std::isfinite(dr)) return false;
                    maxError = std::max({maxError, dl, dr});
                    samples += 2;
                }
                offset += n;
                if (offset == length) break;
            }
        }
        return true;
    };

    // Parameter changes preserve the detector history.
    const auto tones = signal(rate);
    for (auto p : cases) {
        configure(ref, blood, rate, p);
        if (!check(tones)) return false;
    }

    // First-frame impulse, silent right, sustained overload, then release.
    Stereo steps(length);
    steps.left[0] = 1;
    std::fill(steps.left.begin() + 1024, steps.left.begin() + 8192, -1.0f);
    std::fill(steps.left.begin() + 8192, steps.left.end(), 0.125f);
    std::fill(steps.right.begin() + 8192, steps.right.end(), 0.125f);
    for (auto p : {Settings{"instant", -12, 4, 0, 0}, Settings{"unity", -24, 1, 0, 10},
                   Settings{"attack-release", -12, 4, 10, 100}}) {
        configure(ref, blood, rate, p);
        process(ref, steps, 1024, a, maxBlock);
        process(blood, steps, 1024, b, maxBlock);
        ref.reset();
        blood.reset();
        process(ref, steps, 0, a, 1);
        process(blood, steps, 0, b, 1);
        if (!(a.left[0] > 0 && b.left[0] > 0 && b.right[0] == 0)) return false;
        ref.reset();
        blood.reset();
        if (!check(steps)) return false;
    }
    std::printf("CHECK,compressor,%.0f,samples=%d,max_abs=%.9g,first_frame=0\n", rate, samples, maxError);
    return maxError <= 1.0e-6f;
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        if (!verify(rate)) {
            std::fprintf(stderr, "Compressor parity failed at %.0f Hz\n", rate);
            return 1;
        }
    }

    // Excludes allocator overhead, the runtime, and shared I/O buffers.
    std::printf("STORAGE,compressor,juce_object=%zu,juce_envelopes=%zu,blood_object=%zu\n",
                sizeof(Reference), 2 * sizeof(float), sizeof(BloodCompressor));
    constexpr double rate = 48000;
    const auto x = signal(rate);
    Reference ref;
    ref.prepare({rate, maxBlock, 2});
    BloodCompressor blood;
    Stereo a(maxBlock), b(maxBlock);
    for (auto p : cases) {
        configure(ref, blood, rate, p);
        for (int n : {32, 128, 512}) {
            const auto run = [&](auto& processor, Stereo& y, int i) {
                process(processor, x, i * n % length, y, n);
                return y.left[n - 1] + y.right[n - 1];
            };
            bench::compare(std::string("compressor-") + p.name, n, rate,
                           [&] { ref.reset(); }, [&] { blood.reset(); },
                           [&](int i) { return run(ref, a, i); },
                           [&](int i) { return run(blood, b, i); });
        }
    }
}
