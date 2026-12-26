#pragma once

#include "oversampling_ffi.h"

#include <array>
#include <limits>
#include <stdexcept>
#include <vector>

// Standalone benchmark adapter. As in ChainOversampler, each instance is
// dedicated to either the chain or one base-rate island. The callback runs
// outside Blood so the plugin's in-place callback can never alias an FFI slice.
class BloodOversampler {
 public:
  static constexpr int kMaxFactor = 8;

  void prepare(int factor, int maxBaseFrames) {
    if ((factor != 1 && factor != 2 && factor != 4 && factor != 8) || maxBaseFrames <= 0 ||
        maxBaseFrames > std::numeric_limits<int>::max() / factor)
      throw std::invalid_argument("Invalid oversampling configuration");

    factor_ = factor;
    capacity_ = maxBaseFrames * factor;
    for (auto& samples : inner_)
      samples.resize(capacity_);

    first_.resize(factor >= 4 ? maxBaseFrames * 4 : 0);
    second_.resize(factor == 8 ? maxBaseFrames * 8 : 0);
    reset();
  }

  void reset() {
    up_ = {};
    down_ = {};
  }

  int getFactor() const { return factor_; }
  bool isActive() const { return factor_ > 1; }
  int getLatencySamples() const { return 0; }
  size_t audioBytes() const {
    return sizeof(float) * (inner_[0].size() + inner_[1].size() + first_.size() + second_.size());
  }

  template <typename Fn>
  void process(float** input, float** output, int frames, Fn&& chainFn) {
    if (frames < 0 || frames > capacity_ / factor_)
      throw std::invalid_argument("Invalid chain block size");
    if (!isActive()) {
      chainFn(input, output, frames);
      return;
    }
    float* inner[] = {inner_[0].data(), inner_[1].data()};
    run<t3k_interpolate>(input, frames, inner, frames * factor_, up_, 2);
    chainFn(inner, inner, frames * factor_);
    run<t3k_decimate>(inner, frames * factor_, output, frames, down_, 2);
  }

  template <typename Fn>
  void processBaseRateIsland(float* const* channels, int count, int frames, Fn&& baseFn) {
    if (count < 1 || count > 2 || frames < 0 || frames > capacity_ || frames % factor_ != 0)
      throw std::invalid_argument("Invalid island block size");
    if (!isActive()) {
      baseFn(channels, frames);
      return;
    }
    float* inner[] = {inner_[0].data(), inner_[1].data()};
    run<t3k_decimate>(channels, frames, inner, frames / factor_, down_, count);
    baseFn(inner, frames / factor_);
    run<t3k_interpolate>(inner, frames / factor_, channels, frames, up_, count);
  }

 private:
  // Per direction and channel, each stage keeps seven pairs of delays.
  using State = std::array<float, 3 * 7 * 4>;

  template <auto Kernel>
  void run(float* const* input, int inFrames, float* const* output, int outFrames,
           State& state, int count) {
    // Duplicate the read-only input for mono. Its unused internal right
    // buffer accepts the discarded result, while Blood keeps right history.
    const auto m = first_.size() / 2;
    const auto n = second_.size() / 2;
    if (!Kernel(input[0], inFrames, count == 2 ? input[1] : input[0], inFrames,
                output[0], outFrames, count == 2 ? output[1] : inner_[1].data(), outFrames,
                state.data(), state.size(), first_.data(), m, first_.data() + m, m,
                second_.data(), n, second_.data() + n, n, factor_, count))
      throw std::runtime_error(blood_last_trap_code() ? blood_last_trap_msg()
                                                      : "Blood rejected the oversampling call");
  }

  int factor_ = 1;
  int capacity_ = 0;
  State up_{}, down_{};
  std::array<std::vector<float>, 2> inner_;
  std::vector<float> first_, second_;
};
