#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstdint>

// Standalone only. The settings page owns persistence of the EQ. None of these
// controls are parameters or part of a preset, and bypass is session-only.
class OutputMonitor {
public:
  static constexpr int kRangeDb = 6;
  struct Eq {
    bool enabled = false;
    std::array<std::int8_t, 3> db{};  // bass, middle, treble
  };

  void setEq(Eq eq) noexcept;
  Eq getEq() const noexcept { return settings.load(); }
  void setBypassed(bool on) noexcept { bypass.store(on ? 1u : 0u); }
  bool isBypassed() const noexcept { return bypass.load() != 0; }
  void toggleBypass() noexcept { bypass.fetch_xor(1u); }

  // Message thread. Mirrors the standalone holder's input mute. The holder
  // still decides what reaches the processor, even when bypassed.
  void setMonitoring(bool hear) noexcept;

  void prepare(double sampleRate, int maxBlockSize, int boundaryLatency);

  // Audio thread, one capture/process pair per callback. Capture the selected
  // input before any gain. Mix after the tone stack, before probe mute, tuner
  // mute, output gain and meters. Only a copy of the output ramp advances here.
  void capture(const juce::AudioBuffer<float>& input, int latency, bool monoOutput = false) noexcept;
  void process(juce::AudioBuffer<float>& wet, juce::SmoothedValue<float> outputGain) noexcept;

private:
  static_assert(std::atomic<Eq>::is_always_lock_free);
  std::atomic<Eq> settings{Eq{}};
  std::atomic<unsigned> bypass{0};
  // Odd while monitoring. A mute/unmute between two callbacks still changes
  // this number so the dry ring can never replay a pre-mute sample.
  std::atomic<unsigned> monitoring{0};

  struct Channel {
    double dc = 0;
    float low = 0, upper = 0;
  };
  std::array<Channel, 2> channels{};
  double dcStep = 0;
  float lowStep = 0, upperStep = 0;
  std::array<juce::SmoothedValue<float>, 3> gains;
  juce::SmoothedValue<float> dryMix, delayMix;
  juce::AudioBuffer<float> ring;
  int maxLatency = 0, write = 0, blockStart = 0, captured = 0, inputChannels = 0;
  int oldDelay = 0, newDelay = 0;
  unsigned capturedMonitoring = 0;
};
