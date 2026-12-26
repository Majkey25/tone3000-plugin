#pragma once

#include "NoiseGate.h"
#include "gate_ffi.h"

#include <algorithm>
#include <cmath>

class BloodGate {
public:
    using Params = NoiseGate::Params;

    void prepare(double newRate) {
        rate = newRate;
        c.rise = pole(0.2f);
        c.fall = pole(25.0f);
        const auto g = std::tan(juce::MathConstants<float>::pi * static_cast<float>(80.0 / rate));
        c.k = juce::MathConstants<float>::sqrt2;
        c.a1 = 1.0f / (1.0f + g * (g + c.k));
        c.a2 = g * c.a1;
        c.a3 = g * c.a2;
        c.lowpass = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * static_cast<float>(5000.0 / rate));
        apply(params, true);
        reset();
    }

    void reset() { history = {}; }
    void setParams(const Params& p) { apply(p, false); }

    // One exclusive, non-overlapping slice per active channel. A zero return
    // indicates an FFI error. The benchmark treats any such error as fatal.
    bool process(juce::AudioBuffer<float>& buffer) noexcept {
        const auto n = static_cast<std::size_t>(buffer.getNumSamples());
        if (!n || !buffer.getNumChannels())
            return true;
        const bool stereo = buffer.getNumChannels() >= 2;
        return t3k_gate_process(&c, &history, buffer.getWritePointer(0), n,
                                stereo ? buffer.getWritePointer(1) : nullptr, stereo ? n : 0) == 1;
    }

private:
    float pole(float ms) const {
        if (ms <= 0.0f || rate <= 0.0)
            return 1.0f;
        return 1.0f - std::exp(-1.0f / (0.001f * ms * static_cast<float>(rate)));
    }

    void apply(const Params& p, bool force) {
        if (force || p.thresholdDb != params.thresholdDb) {
            c.open_threshold = juce::Decibels::decibelsToGain(p.thresholdDb);
            c.close_threshold = juce::Decibels::decibelsToGain(p.thresholdDb - 5.0f);
            // At -100 dB the gate always opens. Avoid 0 * inf in the unused SIMD path.
            c.inverse = c.open_threshold > 0.0f ? 1.0f / c.open_threshold : 0.0f;
        }
        if (force || p.releaseMs != params.releaseMs)
            c.release = pole(p.releaseMs);
        if (force || p.holdMs != params.holdMs) {
            // Even hold=0 spends one frame in "holding". All supported hold
            // counts (up to 200 ms at 192 kHz) are exact in a float.
            c.hold = static_cast<float>(std::max(1, static_cast<int>(p.holdMs * 0.001 * rate)));
        }
        if (force || p.rangeDb != params.rangeDb)
            c.floor_gain = juce::Decibels::decibelsToGain(-p.rangeDb);
        params = p;
    }

    double rate = 48000.0;
    Params params;
    gate_Coefficients c{};
    gate_History history{};
};
