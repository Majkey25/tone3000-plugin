#include "IrTail.h"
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
static_assert(frames == 128 && delay == 1024);

void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Reverb check failed: %s\n", message);
        std::exit(1);
    }
}

// Input IR starts at the split. Blood's partition delay places this wet
// contribution at the correct offset without a second output delay line.
class BloodTail {
    struct Channel {
        reverb_Channel state{};
        std::vector<float> kernel, history;
    };
    reverb_Plan plan{};
    std::vector<Channel> channels;

public:
    explicit BloodTail(const Buffer& tail) : channels(tail.getNumChannels()) {
        require(reverb_plan(&plan) == 1, "Blood plan");
        const auto taps = tail.getNumSamples();
        const auto bins = 2 * delay * ((taps + delay - 1) / delay);
        for (int i = 0; i < tail.getNumChannels(); ++i) {
            auto& ch = channels[i];
            ch.kernel.resize(bins);
            ch.history.resize(bins);
            require(reverb_prepare(&plan, tail.getReadPointer(i), taps, ch.kernel.data(), bins) == 1,
                    "Blood kernel");
        }
    }

    void reset() noexcept {
        for (auto& ch : channels) {
            ch.state = {};
            std::fill(ch.history.begin(), ch.history.end(), 0.0f);
        }
    }

    void process(Buffer& audio) noexcept {
        for (int i = 0; i < audio.getNumChannels(); ++i) {
            auto& ch = channels[i];
            require(reverb_chunk(&plan, ch.kernel.data(), ch.kernel.size(), &ch.state,
                                 ch.history.data(), ch.history.size(), audio.getWritePointer(i),
                                 audio.getNumSamples()) == 1, "Blood process");
        }
    }
};

// Match the tail convolver and processChunk() in the plugin. Run the entire
// DSP workload synchronously on both sides. Neither side starts an IrTail worker.
struct Reference {
    Conv conv{Conv::NonUniform{head}};

    explicit Reference(const Buffer& tail) {
        const auto stereo = tail.getNumChannels() == 1 ? Conv::Stereo::no : Conv::Stereo::yes;
        conv.loadImpulseResponse(Buffer(tail), rate, stereo, Conv::Trim::no, Conv::Normalise::no);
        conv.prepare({rate, frames, 2});
        Buffer silence(2, frames);
        silence.clear();
        for (int i = 0; i < rate * 0.15; i += frames)
            process(silence);
        require(conv.getLatency() == 0 && conv.getCurrentIRSize() == tail.getNumSamples(),
                "unexpected JUCE latency or kernel length");
    }

    void process(Buffer& audio) noexcept {
        Block block(audio);
        conv.process(juce::dsp::ProcessContextReplacing<float>(block));
    }
};

float noise(std::mt19937& rng) {
    return static_cast<float>(rng() >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

void compare(int channels, int taps) {
    const auto name = std::string(channels == 1 ? "reverb/mono/" : "reverb/stereo/") + std::to_string(taps);
    const int warm = ((taps + delay + head - 1) / head) * head;
    Buffer tail(channels, taps), signal(channels, warm + 512 * frames);
    std::mt19937 rng(1257);
    for (int ch = 0; ch < channels; ++ch) {
        auto* h = tail.getWritePointer(ch);
        // Dense synthetic tail with a 60 dB decay and explicit boundary markers.
        for (int i = 0; i < taps; ++i)
            h[i] = noise(rng) * std::exp(-6.907755f * i / taps) / std::sqrt(static_cast<float>(taps));
        h[0] = ch == 0 ? 0.1f : -0.08f;
        h[taps - 1] = 0.0001f;
        for (int i = 0; i < signal.getNumSamples(); ++i)
            signal.setSample(ch, i, noise(rng));
    }

    Reference ref(tail);
    BloodTail blood(tail);
    Buffer a(channels, frames), b(channels, frames);
    const auto load = [&](Buffer& dest, int index) {
        const int offset = (index % (signal.getNumSamples() / frames)) * frames;
        for (int ch = 0; ch < channels; ++ch)
            dest.copyFrom(ch, 0, signal, ch, offset, frames);
    };

    // An impulse must recover every tail tap, including the last partial
    // partition. Exercise a reset and the history wrap with dense input too.
    float impulse = 0, peak = 0;
    for (int i = 0; i * frames < taps + 2 * delay; ++i) {
        b.clear();
        if (i == 0)
            for (int ch = 0; ch < channels; ++ch)
                b.setSample(ch, 0, 1.0f);
        blood.process(b);
        for (int ch = 0; ch < channels; ++ch)
            for (int j = 0; j < frames; ++j) {
                const int tap = i * frames + j - delay;
                const auto y = b.getSample(ch, j);
                const auto expected = tap < 0 || tap >= taps ? 0.0f : tail.getSample(ch, tap);
                require(std::isfinite(y) && (tap >= 0 || y == 0.0f), "early or non-finite wet output");
                impulse = std::max(impulse, std::abs(y - expected));
            }
    }
    blood.reset();
    Buffer pending(channels, delay);
    pending.clear();
    for (int i = 0; i * frames < 2 * taps + 2 * delay; ++i) {
        load(a, i);
        load(b, i);
        ref.process(a);
        blood.process(b);
        const int offset = i * frames % delay;
        for (int ch = 0; ch < channels; ++ch) {
            for (int j = 0; j < frames; ++j) {
                const auto delta = b.getSample(ch, j) - pending.getSample(ch, offset + j);
                require(std::isfinite(delta), "non-finite output");
                peak = std::max(peak, std::abs(delta));
            }
            pending.copyFrom(ch, offset, a, ch, 0, frames);
        }
    }
    std::printf("CHECK,%s,%d,delay,%d,impulse_max_abs,%.9g,juce_max_abs,%.9g\n",
                name.c_str(), frames, delay, impulse, peak);
    require(impulse <= 2e-6f && peak <= 2e-5f, "sample mismatch");

    // Time only the in-place DSP and identical input copies. Delay just the
    // JUCE checksum sample to compare the same point in both wet streams.
    std::array<float, delay / frames> checksum{};
    const auto runRef = [&](int i) {
        load(a, i);
        ref.process(a);
        const auto previous = checksum[i % checksum.size()];
        checksum[i % checksum.size()] = a.getSample(0, frames - 1);
        return previous;
    };
    const auto runBlood = [&](int i) {
        load(b, i);
        blood.process(b);
        return b.getSample(0, frames - 1);
    };
    bench::compare(name, frames, rate, [&] { ref.conv.reset(); checksum.fill(0); },
                   [&] { blood.reset(); }, runRef, runBlood, warm);
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    for (int taps : {96000, 192000})
        for (int channels : {1, 2})
            compare(channels, taps);
}
