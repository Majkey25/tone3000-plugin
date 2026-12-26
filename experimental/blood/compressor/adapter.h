#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>
#include "compressor_ffi.h"

class BloodCompressor {
public:
    // The host supplies finite parameters, dB > -200, ratio >= 1, and rate > 0.
    void configure(double rate, float db, float ratio, float attackMs, float releaseMs) {
        const double scale = -2.0 * std::numbers::pi * 1000.0 / rate;
        const auto coefficient = [scale](float ms) {
            return ms < 0.001f ? 0.0f : static_cast<float>(std::exp(scale / ms));
        };
        state.attack = coefficient(attackMs);
        state.release = coefficient(releaseMs);
        state.threshold = std::pow(10.0f, db * 0.05f);
        state.inverse = 1.0f / state.threshold;
        state.exponent = 1.0f / ratio - 1.0f;
    }

    void reset() noexcept { state.left = state.right = 0.0f; }

    // Stereo, non-replacing. Outputs must be disjoint from all other buffers.
    [[nodiscard]] bool process(const float* left, const float* right,
                               float* outL, float* outR, std::size_t n) noexcept {
        return t3k_compress(&state, left, n, right, n, outL, n, outR, n) == 1;
    }

private:
    compressor_State state{};
};
