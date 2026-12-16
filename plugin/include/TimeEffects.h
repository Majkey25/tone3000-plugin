#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

// Host-rate post-rig effects. The channels have separate histories, but share
// the modulation and all ramps so duplicated mono stays mono. Only prepare()
// allocates. The caller supplies the same denormal guard as for the chain.
class TimeEffects {
public:
  struct Settings {
    bool flangerEnabled = false;
    float flangerRate = 0.25f;  // Hz
    float flangerDepth = 0.5f;
    float flangerFeedback = 0.25f;
    float flangerMix = 0.35f;
    bool delayEnabled = false;
    float delayTime = 375.0f;  // ms
    float delayFeedback = 0.35f;
    float delayMix = 0.25f;
  };

  void prepare(double newSampleRate) {
    reset();
    // Include the unusually low rates used by host validators. Don't let an
    // invalid rate reach the allocation size or the LFO phase increment.
    sampleRate = 0.0;
    if (!(newSampleRate >= 10.0 && newSampleRate <= 768000.0))
      return;
    sampleRate = newSampleRate;
    flanger.prepare(sampleRate, kCentreMs + kSweepMs);
    delay.prepare(sampleRate, kMaxDelayMs);
    rate.reset(sampleRate, kFadeSeconds);
    depth.reset(sampleRate, kFadeSeconds);
    tapBlend.reset(sampleRate, kFadeSeconds);
  }

  // Audio thread, at a silent boundary. A transport reset must not replay
  // old echoes or spend the callback clearing two seconds of stereo audio.
  void reset() noexcept {
    flanger.reset();
    delay.reset();
    channels = 0;
  }

  void process(juce::AudioBuffer<float>& buffer, const Settings& s) noexcept {
    const int count = juce::jmin(buffer.getNumChannels(), 2);
    if (sampleRate == 0.0 || count == 0 || buffer.getNumSamples() == 0)
      return;
    const bool first = channels != count;
    if (first) {
      reset();
      channels = count;
    }

    if (s.flangerEnabled || !flanger.empty())
      processFlanger(buffer, s, first);
    if (s.delayEnabled || !delay.empty())
      processDelay(buffer, s, first);
  }

private:
  static constexpr double kFadeSeconds = 0.025;
  static constexpr double kCentreMs = 3.0;
  static constexpr double kSweepMs = 2.5;
  static constexpr float kMaxDelayMs = 2000.0f;

  static float bounded(float value, float low, float high) noexcept {
    return std::isfinite(value) ? juce::jlimit(low, high, value) : low;
  }

  struct Line {
    juce::AudioBuffer<float> history;
    juce::LinearSmoothedValue<float> mix, feedback;
    int head = 0;
    int valid = 0;

    void prepare(double sampleRate, double maxMs) {
      // Leave space for the outer interpolation taps, including the minimum
      // two-sample centre delay at very low rates.
      history.setSize(2, static_cast<int>(std::ceil(sampleRate * maxMs * 0.001)) + 4);
      history.clear();
      mix.reset(sampleRate, kFadeSeconds);
      feedback.reset(sampleRate, kFadeSeconds);
    }

    void reset() noexcept {
      head = valid = 0;
      mix.setCurrentAndTargetValue(0.0f);
    }

    bool empty() const noexcept { return valid == 0; }

    void target(bool first, bool enabled, float wet, float gain) noexcept {
      wet = enabled ? bounded(wet, 0.0f, 1.0f) : 0.0f;
      if (first)
        mix.setCurrentAndTargetValue(wet);
      mix.setTargetValue(wet);
      if (empty())
        feedback.setCurrentAndTargetValue(gain);
      feedback.setTargetValue(gain);
    }

    float read(const float* ring, int lag) const noexcept {
      if (lag > valid)
        return 0.0f;
      const int index = head - lag;
      return ring[index < 0 ? index + history.getNumSamples() : index];
    }

    template <typename ReadTap>
    void tick(float* const* audio, int channels, int frame, ReadTap readTap) noexcept {
      const float wet = mix.getNextValue();
      const float gain = feedback.getNextValue();
      for (int c = 0; c < channels; ++c) {
        auto* ring = history.getWritePointer(c);
        const float echo = readTap(ring);
        float& dry = audio[c][frame];
        ring[head] = dry + gain * echo;
        dry = (1.0f - wet) * dry + wet * echo;
      }
      if (++head == history.getNumSamples())
        head = 0;
      valid = juce::jmin(valid + 1, history.getNumSamples());
    }
  };

  void processFlanger(juce::AudioBuffer<float>& buffer, const Settings& s, bool first) noexcept {
    const float hz = bounded(s.flangerRate, 0.05f, 5.0f);
    const float amount = bounded(s.flangerDepth, 0.0f, 1.0f);
    if (flanger.empty()) {
      phase = 0.0;
      rate.setCurrentAndTargetValue(hz);
      depth.setCurrentAndTargetValue(amount);
    }
    rate.setTargetValue(hz);
    depth.setTargetValue(amount);
    flanger.target(first, s.flangerEnabled, s.flangerMix, bounded(s.flangerFeedback, -0.9f, 0.9f));

    auto* const* audio = buffer.getArrayOfWritePointers();
    for (int i = 0; i < buffer.getNumSamples(); ++i) {
      // Round a triangle with a cubic. Its slope is zero at both turns.
      const double t = std::abs(4.0 * phase - 2.0) - 1.0;
      const double lfo = t * (1.5 - 0.5 * t * t);
      phase += rate.getNextValue() / sampleRate;
      if (phase >= 1.0)
        phase -= 1.0;
      const double ms = kCentreMs + kSweepMs * depth.getNextValue() * lfo;
      const double lag = juce::jmax(2.0, ms * sampleRate * 0.001);
      const int n = static_cast<int>(lag);
      const float x = static_cast<float>(lag - n);

      // Four-point Lagrange, as on Spread's moving delay. Linear interpolation
      // would dull the highs periodically at the half-sample positions.
      const float a = -x * (1 - x) * (2 - x) / 6;
      const float b = (1 + x) * (1 - x) * (2 - x) / 2;
      const float c = (1 + x) * x * (2 - x) / 2;
      const float d = -(1 + x) * x * (1 - x) / 6;
      flanger.tick(audio, channels, i, [&](const float* ring) {
        return a * flanger.read(ring, n - 1) + b * flanger.read(ring, n) +
               c * flanger.read(ring, n + 1) + d * flanger.read(ring, n + 2);
      });
      if (!s.flangerEnabled && !flanger.mix.isSmoothing()) {
        flanger.reset();
        break;
      }
    }
  }

  void processDelay(juce::AudioBuffer<float>& buffer, const Settings& s, bool first) noexcept {
    const float ms = bounded(s.delayTime, 10.0f, kMaxDelayMs);
    const int target = juce::jmax(1, static_cast<int>(ms * sampleRate * 0.001 + 0.5));
    if (delay.empty()) {
      tap = target;
      tapBlend.setCurrentAndTargetValue(1.0f);
    }
    delay.target(first, s.delayEnabled, s.delayMix, bounded(s.delayFeedback, 0.0f, 0.9f));

    auto* const* audio = buffer.getArrayOfWritePointers();
    for (int i = 0; i < buffer.getNumSamples(); ++i) {
      // Keep each tap fixed to avoid a pitch sweep. Finish the current
      // crossfade before taking the latest request, even under automation.
      if (target != tap && !tapBlend.isSmoothing()) {
        oldTap = tap;
        tap = target;
        tapBlend.setCurrentAndTargetValue(0.0f);
        tapBlend.setTargetValue(1.0f);
      }
      const float blend = tapBlend.getNextValue();
      delay.tick(audio, channels, i, [&](const float* ring) {
        const float next = delay.read(ring, tap);
        if (blend == 1.0f)
          return next;
        return (1.0f - blend) * delay.read(ring, oldTap) + blend * next;
      });
      if (!s.delayEnabled && !delay.mix.isSmoothing()) {
        delay.reset();
        break;
      }
    }
  }

  double sampleRate = 0.0;
  int channels = 0;
  Line flanger, delay;
  juce::LinearSmoothedValue<float> rate, depth, tapBlend;
  double phase = 0.0;
  int tap = 0, oldTap = 0;
};
