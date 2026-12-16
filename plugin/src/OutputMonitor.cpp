#include "OutputMonitor.h"

#include "PitchShift.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr double kSwitchSeconds = 0.010;
constexpr double kEqSeconds = 0.020;

float crossover(double hz, double sampleRate) {
  const double g = std::tan(juce::MathConstants<double>::pi * std::min(hz / sampleRate, 0.45));
  return static_cast<float>(g / (1.0 + g));
}

float lowPass(float x, float step, float& state) noexcept {
  const float v = step * (x - state);
  const float y = state + v;
  state = y + v;
  return y;
}

float cleanInput(float x) noexcept {
  return std::isfinite(x) ? std::clamp(x, -1.0f, 1.0f) : 0.0f;
}
}  // namespace

void OutputMonitor::setEq(Eq eq) noexcept {
  for (auto& db : eq.db)
    db = static_cast<std::int8_t>(std::clamp<int>(db, -kRangeDb, kRangeDb));
  settings.store(eq);
}

void OutputMonitor::setMonitoring(bool hear) noexcept {
  if (((monitoring.load() & 1u) != 0) != hear)
    monitoring.fetch_add(1u);
}

void OutputMonitor::prepare(double sampleRate, int maxBlockSize, int boundaryLatency) {
  dcStep = 1.0 - std::exp(-juce::MathConstants<double>::twoPi * 5.0 / sampleRate);
  lowStep = crossover(200.0, sampleRate);
  upperStep = crossover(3000.0, sampleRate);
  for (auto& gain : gains) {
    gain.reset(sampleRate, kEqSeconds);
    gain.setCurrentAndTargetValue(1.0f);
  }
  dryMix.reset(sampleRate, kSwitchSeconds);
  dryMix.setCurrentAndTargetValue(isBypassed() ? 1.0f : 0.0f);
  delayMix.reset(sampleRate, kSwitchSeconds);
  delayMix.setCurrentAndTargetValue(1.0f);

  // Keep the entire current block plus enough history for either tap. Some
  // drivers deliver more frames than announced. Never resize in a callback.
  maxLatency = boundaryLatency + PitchShift::latencySamples(PitchShift::Window::ms60, sampleRate);
  ring.setSize(2, maxLatency + std::max(maxBlockSize, 8192));
  ring.clear();
  channels = {};
  write = captured = inputChannels = 0;
  oldDelay = newDelay = 0;
}

void OutputMonitor::capture(const juce::AudioBuffer<float>& input, int latency,
                            bool monoOutput) noexcept {
  captured = 0;
  const unsigned epoch = monitoring.load();
  const int count = input.getNumChannels();
  const int n = input.getNumSamples();
  const int size = ring.getNumSamples();
  if (!(epoch & 1u) || count < 1 || count > 2 || n <= 0 || n > size - maxLatency ||
      latency < 0 || latency > maxLatency) {
    inputChannels = 0;
    return;
  }

  if (epoch != capturedMonitoring || count != inputChannels) {
    capturedMonitoring = epoch;
    inputChannels = count;
    channels = {};
    ring.clear();
    write = 0;
    newDelay = latency;
    delayMix.setCurrentAndTargetValue(1.0f);
  }

  // A pitch-power or window change moves the reported latency. Crossfade
  // between taps if already audible. Finish one move before accepting another.
  if (dryMix.getCurrentValue() == 0.0f) {
    newDelay = latency;
    delayMix.setCurrentAndTargetValue(1.0f);
  } else if (latency != newDelay && !delayMix.isSmoothing()) {
    oldDelay = newDelay;
    newDelay = latency;
    delayMix.setCurrentAndTargetValue(0.0f);
    delayMix.setTargetValue(1.0f);
  }

  blockStart = write;
  const auto* const* src = input.getArrayOfReadPointers();
  auto* const* dst = ring.getArrayOfWritePointers();
  for (int i = 0; i < n; ++i) {
    for (int ch = 0; ch < count; ++ch) {
      const float x = monoOutput && count == 2
                          ? 0.5f * (cleanInput(src[0][i]) + cleanInput(src[1][i]))
                          : cleanInput(src[ch][i]);
      // Independent 5 Hz DC blocker on the clean feed. The DC estimate is
      // a convex average of past input. Half the difference therefore never
      // exceeds the input peak, even at a full-scale polarity reversal.
      auto& dc = channels[static_cast<size_t>(ch)].dc;
      dst[ch][write] = static_cast<float>(0.5 * (x - dc));
      dc += dcStep * (x - dc);
    }
    if (++write == size)
      write = 0;
  }
  captured = n;
}

void OutputMonitor::process(juce::AudioBuffer<float>& wet,
                            juce::SmoothedValue<float> outputGain) noexcept {
  const int n = wet.getNumSamples();
  const int count = wet.getNumChannels();
  if (n <= 0 || count <= 0) {
    captured = 0;
    return;
  }
  const bool valid = std::exchange(captured, 0) == n && count == inputChannels &&
                     monitoring.load() == capturedMonitoring;
  const auto eq = getEq();
  dryMix.setTargetValue(isBypassed() ? 1.0f : 0.0f);
  bool active = dryMix.isSmoothing() || dryMix.getTargetValue() != 0.0f;
  for (size_t band = 0; band < gains.size(); ++band) {
    const int db = eq.enabled ? eq.db[band] : 0;
    auto& gain = gains[band];
    gain.setTargetValue(db == 0 ? 1.0f : juce::Decibels::decibelsToGain(static_cast<float>(db)));
    active |= gain.isSmoothing() || db != 0;
  }
  if (!active) {
    // Let no old filter tail surface the next time EQ is switched on.
    for (auto& ch : channels)
      ch.low = ch.upper = 0;
    return;  // Neutral is a bit-exact wire, including peaks over 0 dBFS.
  }
  if (!valid) {
    // Missing capture, a mid-block mute or an overrun must never bring the
    // rig back up in place of a requested clean feed.
    wet.clear();
    dryMix.setCurrentAndTargetValue(dryMix.getTargetValue());
    return;
  }

  auto* const* out = wet.getArrayOfWritePointers();
  const auto* const* dry = ring.getArrayOfReadPointers();
  const int size = ring.getNumSamples();
  int tap = (blockStart + size - newDelay) % size;
  int previous = (blockStart + size - oldDelay) % size;
  for (int i = 0; i < n; ++i) {
    const float bass = gains[0].getNextValue();
    const float mid = gains[1].getNextValue();
    const float treble = gains[2].getNextValue();
    const float blend = dryMix.getNextValue();
    const float move = delayMix.getNextValue();
    // The real gain ramp (including tuner mute) still runs downstream.
    // Compensate only its boosts on dry and cap peaks before the final gain.
    const float master = outputGain.getNextValue();
    const float ceiling = master > 0.0f ? 1.0f / master : 1.0f;
    const float dryScale = std::min(1.0f, ceiling);
    for (int ch = 0; ch < count; ++ch) {
      auto& state = channels[static_cast<size_t>(ch)];
      const float x = std::isfinite(out[ch][i]) ? std::clamp(out[ch][i], -32.0f, 32.0f) : 0.0f;
      // Three complementary bands. At unity the two filter terms cancel
      // exactly. Only gains move, never the filter poles.
      const float low = lowPass(x, lowStep, state.low);
      const float upper = lowPass(x, upperStep, state.upper);
      const float tone = treble * x + (mid - treble) * upper + (bass - mid) * low;
      const float clean = move * dry[ch][tap] + (1.0f - move) * dry[ch][previous];
      out[ch][i] = (1.0f - blend) * std::clamp(tone, -ceiling, ceiling) + blend * clean * dryScale;
    }
    if (++tap == size)
      tap = 0;
    if (++previous == size)
      previous = 0;
  }
}
