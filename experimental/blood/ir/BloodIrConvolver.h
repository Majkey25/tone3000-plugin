#pragma once

#include <juce_dsp/juce_dsp.h>
#include <ir_ffi.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <vector>

// The host owns the storage. The exported functions borrow it only for the call.
// Use a fixed mono or stereo stream between resets. Supply taps at the stream rate.
class BloodIrConvolver {
public:
    static constexpr std::size_t kBlock = 256;

    explicit BloodIrConvolver(const juce::AudioBuffer<float>& ir) {
        if (ir.getNumChannels() < 1 || ir.getNumChannels() > 2 || ir.getNumSamples() < 1)
            throw std::invalid_argument("Expected a nonempty mono or stereo impulse response");
        const auto taps = static_cast<std::size_t>(ir.getNumSamples());
        const auto partitions = (taps - 1) / kBlock;
        const auto bins = partitions * 2 * kBlock;
        memory = (partitions + 4) * kBlock;
        mono = ir.getNumChannels() == 1;
        if (ir_plan(&plan) != 1)
            throw std::runtime_error("Blood IR transform setup failed");
        for (int i = 0; i < ir.getNumChannels(); ++i) {
            auto& k = kernels[i];
            k.spectra.resize(bins);
            if (ir_prepare(&plan, ir.getReadPointer(i), taps, k.head.data(), k.head.size(),
                           k.spectra.data(), bins) != 1)
                throw std::runtime_error("Blood IR preparation failed");
        }
        for (auto& ch : channels)
            ch.history.resize(bins);
    }

    void reset() noexcept {
        for (auto& ch : channels) {
            ch.state = {};
            std::fill(ch.history.begin(), ch.history.end(), 0.0f);
        }
        equalFrames = 0;
        shared = true;
    }

    // Reject invalid blocks and propagate Blood's zero sentinel on a runtime trap.
    // After a trap, discard this block and reset before resuming.
    [[nodiscard]] bool process(const juce::dsp::AudioBlock<float>& block) noexcept {
        const auto frames = block.getNumSamples();
        if (block.getNumChannels() < 1 || block.getNumChannels() > 2)
            return false;
        if (frames == 0)
            return true;
        auto* left = block.getChannelPointer(0);
        if (block.getNumChannels() == 1)
            return processChannel(0, left, frames);
        auto* right = block.getChannelPointer(1);
        const bool same = mono && std::memcmp(left, right, frames * sizeof(float)) == 0;

        // A shared mono history must split before processing the first unequal block.
        // Rejoin only after input, spectra and both pending outputs have aged out.
        if (shared && !same) {
            if (mono) {
                channels[1].state = channels[0].state;
                std::copy(channels[0].history.begin(), channels[0].history.end(),
                          channels[1].history.begin());
            }
            shared = false;
        }
        if (!shared) {
            shared = same && equalFrames == memory;
            equalFrames = same ? std::min(memory, equalFrames + frames) : 0;
        }
        if (!processChannel(0, left, frames))
            return false;
        if (!shared)
            return processChannel(1, right, frames);
        if (left != right)
            std::copy_n(left, frames, right);
        return true;
    }

private:
    struct Kernel {
        std::array<float, kBlock> head;
        std::vector<float> spectra;
    };
    struct Channel {
        ir_Channel state{};
        std::vector<float> history;
    };

    bool processChannel(std::size_t i, float* data, std::size_t frames) noexcept {
        const auto& k = kernels[mono ? 0 : i];
        auto& ch = channels[i];
        return ir_process(&plan, k.head.data(), k.head.size(), k.spectra.data(), k.spectra.size(),
                          &ch.state, ch.history.data(), ch.history.size(), data, frames) == 1;
    }

    ir_Plan plan{};
    std::array<Kernel, 2> kernels{};
    std::array<Channel, 2> channels{};
    std::size_t memory, equalFrames = 0;
    bool mono, shared = true;
};
