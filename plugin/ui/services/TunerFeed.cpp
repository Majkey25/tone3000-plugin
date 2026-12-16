#include "TunerFeed.h"

#include "model/ChainState.h"

namespace t3k::ui {

TunerFeed::TunerFeed(Backend& backend, UiClock& clock, int referenceHz)
    : backend_(backend), clock_(clock), referenceHz_(pitch::clampReferenceHz(referenceHz)) {
  backend_.setTunerEnabled(true);
  tick();
  clock_.addListener(this);
}

TunerFeed::~TunerFeed() {
  clock_.removeListener(this);
  backend_.setTunerEnabled(false);
}

void TunerFeed::setReferenceHz(int hz) {
  hz = pitch::clampReferenceHz(hz);
  if (hz == referenceHz_) return;
  referenceHz_ = hz;
  if (state_.frequency > 0) {
    const auto note = pitch::fromFrequency(state_.frequency, referenceHz_);
    state_.note = note.name;
    state_.cents = note.cents;
  }
  if (onChange) onChange();
}

void TunerFeed::tick() {
  const auto reading = TunerReading::parse(backend_.getTunerReading());
  const auto hz = static_cast<float>(reading.frequency);
  const auto confidence = static_cast<float>(reading.confidence);
  const auto now = juce::Time::currentTimeMillis();

  State next = state_;
  if (hz > 0 && confidence > kMinConfidence) {
    const auto note = pitch::fromFrequency(hz, referenceHz_);
    next.cents = state_.cents * (1.0f - kCentsSmoothing) + note.cents * kCentsSmoothing;
    next.note = note.name;
    next.frequency = hz;
    next.hasSignal = true;
    holdUntilMs_ = now + kHoldMs;
  } else if (state_.hasSignal && now >= holdUntilMs_) {
    next.hasSignal = false;
  }
  if (next == state_) return;
  state_ = next;
  if (onChange) onChange();
}

}  // namespace t3k::ui
