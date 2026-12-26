#pragma once

#include "MergeMixer.h"
#include "merge_ffi.h"

#include <array>
#include <cmath>
#include <stdexcept>

// Share the production pan, trim, solo and polarity law and the corrective
// delay. Only the four independent ramps and matrix application move to Blood.
class BloodMerge {
 public:
  void prepare(double rate, int maxFrames) {
    aligner_.prepare(rate, maxFrames);
    steps_ = static_cast<int>(std::floor(rate * 0.02));
    snapTo({});
  }

  void snapTo(const MergeMixerParams& params) {
    const auto target = gainsFor(params);
    for (size_t i = 0; i < gains_.size(); ++i)
      gains_[i] = {target[i], target[i], 0, 0};
    aligner_.forceIdle();
  }

  void process(float* left, float* right, int frames, const MergeMixerParams& params) {
    aligner_.setTarget(StereoOffsetParams::fromNormalized(params.alignOffset), params.alignEnabled);
    if (aligner_.isRunning()) {
      float* channels[] = {left, right};
      juce::AudioBuffer<float> pair(channels, 2, frames);
      aligner_.process(pair);
    }
    const auto target = gainsFor(params);
    if (!t3k_merge(left, frames, right, frames, gains_.data(), gains_.size(), target.data(),
                   target.size(), steps_))
      throw std::runtime_error("Blood merge processing failed");
  }

  float correlation() const { return aligner_.correlation(); }

 private:
  static std::array<float, 4> gainsFor(const MergeMixerParams& p) {
    const auto g = imageMatrixGains(p.stereoBus, !p.stereoBus, p.balance, p.panLeft, p.panRight,
                                    p.soloLeft, p.soloRight, p.invertLeft, p.invertRight);
    return {g.lToL, g.lToR, g.rToL, g.rToR};
  }

  StereoOffset aligner_;
  std::array<merge_Ramp, 4> gains_{};
  int steps_ = 0;
};
