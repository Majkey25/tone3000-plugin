#include "TrialTail.h"
#include <reverb_ffi.h>
#include "../benchmark.h"

#include <array>
#include <random>

namespace {
using Buffer = juce::AudioBuffer<float>;
using Block = juce::dsp::AudioBlock<float>;
using Conv = juce::dsp::Convolution;
constexpr double rate = 48000;
constexpr int head = 8192; // kIrNonUniformHeadSamples in ProcessorModelLoader.cpp
constexpr int frames = kIrTailChunk;
constexpr int delay = kIrTailSplit;
constexpr int partition = 2048;
static_assert(frames == 128 && delay == 1024);

void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Reverb check failed: %s\n", message);
        std::exit(1);
    }
}

void install(Conv& conv, Buffer tail) {
    const auto stereo = tail.getNumChannels() == 1 ? Conv::Stereo::no : Conv::Stereo::yes;
    const int length = tail.getNumSamples();
    conv.loadImpulseResponse(std::move(tail), rate, stereo, Conv::Trim::no, Conv::Normalise::no);
    conv.prepare({rate, frames, 2});
    Buffer silence(2, frames);
    silence.clear();
    Block block(silence);
    for (int i = 0; i < rate * 0.15; i += frames)
        conv.process(juce::dsp::ProcessContextReplacing<float>(block));
    require(conv.getLatency() == 0 && conv.getCurrentIRSize() == length, "unexpected JUCE kernel");
}

// Keep the first 2048 taps of the tail on JUCE. Blood's partition delay
// supplies the remaining offset, leaving the full worker deadline intact.
class Hybrid {
    Conv early;
    reverb_Plan plan{};
    std::vector<std::vector<float>> spectra;
    struct Channel {
        reverb_Channel state{};
        std::vector<float> history;
        std::array<float, frames> wet{};
    };
    std::array<Channel, 2> channels{};

public:
    explicit Hybrid(const Buffer& tail) : spectra(tail.getNumChannels()) {
        const int taps = tail.getNumSamples() - partition;
        require(taps > 0 && spectra.size() <= channels.size() && !spectra.empty(), "long tail shape");
        Buffer prefix(tail);
        prefix.setSize(tail.getNumChannels(), partition, true);
        install(early, std::move(prefix));
        require(reverb_plan(&plan) == 1, "Blood plan");
        const auto bins = 2 * partition * ((taps + partition - 1) / partition);
        for (int i = 0; i < tail.getNumChannels(); ++i) {
            spectra[i].resize(bins);
            require(reverb_prepare(&plan, tail.getReadPointer(i) + partition, taps,
                                   spectra[i].data(), bins) == 1, "Blood kernel");
        }
        for (auto& ch : channels)
            ch.history.resize(bins);
    }

    void reset() noexcept {
        early.reset();
        for (auto& ch : channels) {
            ch.state = {};
            std::fill(ch.history.begin(), ch.history.end(), 0.0f);
        }
    }

    void process(const juce::dsp::ProcessContextReplacing<float>& ctx) noexcept {
        const auto& input = ctx.getInputBlock();
        const auto n = input.getNumChannels();
        require(n <= channels.size() && input.getNumSamples() == frames, "worker chunk shape");
        for (size_t i = 0; i < n; ++i) {
            auto& ch = channels[i];
            auto& kernel = spectra[std::min(i, spectra.size() - 1)];
            std::copy_n(input.getChannelPointer(i), frames, ch.wet.begin());
            require(reverb_chunk(&plan, kernel.data(), kernel.size(), &ch.state, ch.history.data(),
                                 ch.history.size(), ch.wet.data(), frames) == 1, "Blood chunk");
        }
        early.process(ctx);
        for (size_t i = 0; i < n; ++i)
            juce::FloatVectorOperations::add(ctx.getOutputBlock().getChannelPointer(i),
                                             channels[i].wet.data(), frames);
    }
};

float noise(std::mt19937& rng) {
    return static_cast<float>(rng() >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

void compare(int channels, int kernels, int taps) {
    const auto name = std::string(channels == 1 ? "reverb/mono/" :
                                  kernels == 1 ? "reverb/dual/" : "reverb/stereo/") + std::to_string(taps);
    const int warm = ((taps + delay + head - 1) / head) * head;
    Buffer tail(kernels, taps), signal(channels, warm + 512 * frames);
    std::mt19937 rng(1257);
    for (int ch = 0; ch < kernels; ++ch) {
        auto* h = tail.getWritePointer(ch);
        for (int i = 0; i < taps; ++i)
            h[i] = noise(rng) * std::exp(-6.907755f * i / taps) / std::sqrt(static_cast<float>(taps));
        h[0] = ch == 0 ? 0.1f : -0.08f;
        h[partition] = 0.02f;
        h[taps - 1] = 0.0001f;
    }
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < signal.getNumSamples(); ++i)
            signal.setSample(ch, i, noise(rng));

    auto conv = std::make_unique<Conv>(Conv::NonUniform{head});
    install(*conv, Buffer(tail));
    IrTail<Conv> ref(std::move(conv));
    IrTail<Hybrid> blood(std::make_unique<Hybrid>(tail));
    Buffer a(channels, 1024), b(channels, 1024);
    auto run = [&](auto& worker, Buffer& audio, int offset, int count, bool threaded, bool impulse) {
        for (int ch = 0; ch < channels; ++ch) {
            if (impulse) {
                audio.clear(ch, 0, count);
                if (offset == 0)
                    audio.setSample(ch, 0, 1.0f);
            } else {
                audio.copyFrom(ch, 0, signal, ch, offset, count);
            }
        }
        Block block(audio.getArrayOfWritePointers(), size_t(channels), size_t(count));
        worker.push(block, threaded);
        block.clear();
        worker.addTo(block);
        return audio.getSample(0, count - 1);
    };
    float peak = 0, impulseError = 0;
    for (bool threaded : {false, true}) {
        for (bool impulse : {true, false}) {
            ref.reset();
            blood.reset();
            constexpr std::array sizes{1, 257, 32, 63, 512, 127, 48, 128, 99};
            int step = 0;
            for (int i = 0; i < signal.getNumSamples();) {
                const int n = std::min(signal.getNumSamples() - i, sizes[step++ % sizes.size()]);
                run(ref, a, i, n, threaded, impulse);
                run(blood, b, i, n, threaded, impulse);
                for (int ch = 0; ch < channels; ++ch) {
                    for (int j = 0; j < n; ++j) {
                        const int tap = i + j - delay;
                        const float y = b.getSample(ch, j);
                        const float diff = y - a.getSample(ch, j);
                        require(std::isfinite(diff) && (tap >= 0 || y == 0), "invalid wet sample");
                        peak = std::max(peak, std::abs(diff));
                        if (impulse) {
                            const float expected = tap < 0 || tap >= taps ? 0.0f :
                                tail.getSample(std::min(ch, kernels - 1), tap);
                            impulseError = std::max(impulseError, std::abs(y - expected));
                        }
                    }
                }
                i += n;
            }
        }
    }
    std::printf("CHECK,%s,%d,delay,%d,impulse_max_abs,%.9g,juce_max_abs,%.9g\n",
                name.c_str(), frames, delay, impulseError, peak);
    require(impulseError <= 2e-6f && peak <= 2e-5f, "sample mismatch");
    // Charge all convolution, copies and mixing to the calling thread.
    bench::compare(name, frames, rate, [&] { ref.reset(); }, [&] { blood.reset(); },
                   [&](int i) { return run(ref, a, i * frames, frames, false, false); },
                   [&](int i) { return run(blood, b, i * frames, frames, false, false); }, warm);
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    for (int taps : {48000, 96000, 192000, 384000}) {
        compare(1, 1, taps);
        compare(2, 1, taps);
        compare(2, 2, taps);
    }
}
