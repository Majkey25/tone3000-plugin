#pragma once

#include "tuner_ffi.h"
#include <span>
#include <stdexcept>

namespace tuner {
inline int bestLag(std::span<const float> window, std::span<float> yin,
                   int first, int last, double threshold) {
    const auto lag = t3k_yin(window.data(), window.size(), yin.data(), yin.size(),
                             first, last, threshold);
    if (lag == 0)
        throw std::runtime_error("Blood YIN failed");
    return lag == 1 ? -1 : static_cast<int>(lag);
}
} // namespace tuner
