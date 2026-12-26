#include "BloodIrConvolver.h"
#include "../benchmark.h"

#include <random>

namespace {
using Buffer = juce::AudioBuffer<float>;
using Block = juce::dsp::AudioBlock<float>;
using Conv = juce::dsp::Convolution;
constexpr double rate = 48000;
constexpr float tolerance = 2.0e-5f;

void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "IR check failed: %s\n", message);
        std::exit(1);
    }
}

float noise(std::mt19937& rng) {
    return static_cast<float>(rng() >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

Buffer makeIR(int channels, int taps) {
    Buffer ir(channels, taps);
    std::mt19937 rng(914);
    for (int ch = 0; ch < channels; ++ch) {
        auto* h = ir.getWritePointer(ch);
        for (int i = 0; i < taps; ++i)
            h[i] = noise(rng) * std::exp(-4.0f * i / taps) / std::sqrt(static_cast<float>(taps));
        h[0] = ch == 0 ? 0.6f : -0.5f;
        if (taps > 1)
            h[taps - 1] = 0.1f;
    }
    return ir;
}

Buffer makeSignal(int channels, int samples, bool duplicate) {
    Buffer signal(channels, samples);
    std::mt19937 rng(735);
    for (int i = 0; i < samples; ++i) {
        const auto left = noise(rng);
        signal.setSample(0, i, left);
        if (channels == 2)
            signal.setSample(1, i, duplicate ? left : noise(rng));
    }
    return signal;
}

float difference(const Buffer& a, const Buffer& b) {
    float peak = 0;
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i) {
            const float delta = std::abs(a.getSample(ch, i) - b.getSample(ch, i));
            require(std::isfinite(delta), "non-finite output");
            peak = std::max(peak, delta);
        }
    return peak;
}

// Match the plugin's zero-latency JUCE head. Both engines get the same
// base-rate samples, with no trimming, gain change or sample-rate conversion.
struct Reference {
    Conv conv;
    const std::size_t chunk;

    Reference(const Buffer& ir, int channels, int frames)
        : chunk(std::min(frames, 256)) {
        conv.loadImpulseResponse(Buffer(ir), rate,
                                 ir.getNumChannels() == 1 ? Conv::Stereo::no : Conv::Stereo::yes,
                                 Conv::Trim::no, Conv::Normalise::no);
        conv.prepare({rate, static_cast<juce::uint32>(chunk), static_cast<juce::uint32>(channels)});
        // Let the same 150 ms install window elapse as in ProcessorModelLoader.
        Buffer silence(channels, static_cast<int>(chunk));
        silence.clear();
        for (std::size_t i = 0; i < rate * 0.15; i += chunk)
            process(Block(silence));
        require(conv.getLatency() == 0 && conv.getCurrentIRSize() == ir.getNumSamples(),
                "unexpected JUCE latency or kernel length");
    }

    void process(Block block) noexcept {
        for (std::size_t i = 0; i < block.getNumSamples(); i += chunk) {
            auto sub = block.getSubBlock(i, std::min(chunk, block.getNumSamples() - i));
            conv.process(juce::dsp::ProcessContextReplacing<float>(sub));
        }
    }
};

void checkBoundaries() {
    float impulseError = 0;
    for (int taps : {1, 255, 256, 257, 511, 512, 513, 1539, 48000}) {
        const auto ir = makeIR(2, taps);
        BloodIrConvolver engine(ir);
        Buffer expected(2, taps + 512), input(2, taps + 512);
        expected.clear();
        input.clear();
        for (int ch = 0; ch < 2; ++ch) {
            expected.copyFrom(ch, 0, ir, ch, 0, taps);
            input.setSample(ch, 0, 1.0f);
        }
        require(engine.process(Block(input)), "impulse");
        impulseError = std::max(impulseError, difference(input, expected));
    }

    // Split a shared history, wait for the full tail, then split it again.
    // The result must be independent of callback boundaries, even after reset.
    const auto ir = makeIR(1, 1539);
    auto input = makeSignal(2, 8195, true);
    for (int i : {769, 6147})
        input.setSample(1, i, -0.77f);
    Buffer whole(input), pieces(input), expected(input);
    BloodIrConvolver engine(ir);
    require(engine.process(Block(whole)), "whole stream");
    engine.reset();
    constexpr int sizes[] = {1, 15, 16, 63, 255, 256, 257, 513};
    for (int i = 0, j = 0; i < input.getNumSamples(); ++j) {
        const auto count = std::min(sizes[j % std::size(sizes)], input.getNumSamples() - i);
        require(engine.process(Block(pieces).getSubBlock(i, count)), "split stream");
        i += count;
    }
    require(difference(whole, pieces) == 0, "chunking or reset changed output");
    for (int ch = 0; ch < 2; ++ch) {
        const auto* x = input.getReadPointer(ch);
        const auto* h = ir.getReadPointer(0);
        for (int n = 0; n < input.getNumSamples(); ++n) {
            double sum = 0;
            for (int j = 0; j < std::min(n + 1, ir.getNumSamples()); ++j)
                sum += static_cast<double>(h[j]) * x[n - j];
            expected.setSample(ch, n, static_cast<float>(sum));
        }
    }
    const auto directError = difference(pieces, expected);
    std::printf("CHECK,ir/impulse,max_abs,%.9g\nCHECK,ir/direct,max_abs,%.9g\n", impulseError, directError);
    require(impulseError <= tolerance && directError <= tolerance, "direct convolution mismatch");
}

void compare(int frames, int taps, int channels, bool duplicate) {
    const auto name = std::string("ir/") + (duplicate ? "dual-mono/" : channels == 1 ? "mono/" : "stereo/")
                      + std::to_string(taps);
    const auto ir = makeIR(duplicate ? 1 : channels, taps);
    Reference ref(ir, channels, frames);
    BloodIrConvolver candidate(ir);
    const auto signal = makeSignal(channels, frames * 128, duplicate);
    Buffer a(channels, frames), b(channels, frames);
    const auto load = [&](Buffer& dest, int index) {
        for (int ch = 0; ch < channels; ++ch)
            dest.copyFrom(ch, 0, signal, ch, (index % 128) * frames, frames);
    };
    const auto runRef = [&](int index) {
        load(a, index);
        ref.process(Block(a));
        return a.getSample(0, frames - 1);
    };
    const auto runBlood = [&](int index) {
        load(b, index);
        require(candidate.process(Block(b)), "Blood process");
        return b.getSample(0, frames - 1);
    };
    float peak = 0;
    for (int i = 0; i * frames < 2 * taps + 4096; ++i) {
        runRef(i);
        runBlood(i);
        peak = std::max(peak, difference(a, b));
    }
    std::printf("CHECK,%s,%d,max_abs,%.9g\n", name.c_str(), frames, peak);
    require(peak <= tolerance, "JUCE mismatch");
    bench::compare(name, frames, rate, [&] { ref.conv.reset(); }, [&] { candidate.reset(); },
                   runRef, runBlood, std::max(8192, taps + 512));
}
} // namespace

int main() {
    juce::ScopedNoDenormals noDenormals;
    checkBoundaries();
    for (int taps : {2048, 48000})
        for (int frames : {64, 256}) {
            compare(frames, taps, 1, false);
            compare(frames, taps, 2, false);
            compare(frames, taps, 2, true);
        }
}
