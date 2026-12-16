#include "TimeEffectsPanel.h"

#include "core/Paint.h"
#include "core/Theme.h"

namespace t3k::ui {

namespace {

constexpr int kPad = 14, kGap = 10, kColumn = 68;

Knob::Options dial(const char* label, help::Key hint, const KnobScale& scale, double defaultDisplay,
                   Knob::Variant variant = Knob::Variant::full) {
  Knob::Options o;
  o.label = label;
  o.size = theme::kKnobSizeSecondary;
  o.thumb = Knob::Thumb::secondary;
  o.scale = &scale;
  o.defaultValue = static_cast<float>(scale.fromDisplay(defaultDisplay));
  o.help = hint;
  o.variant = variant;
  return o;
}

}  // namespace

TimeEffectsPanel::Section::Section(Backend& backend, const char* name, const char* powerId, help::Key hint,
                                   std::initializer_list<ParamKnob*> knobs)
    : AccessibleGroup(name), power_(backend, powerId, hint) {
  addAndMakeVisible(power_);
  addAndMakeVisible(controls_);
  const int height = Knob::heightFor(theme::kKnobSizeSecondary);
  int x = 0;
  for (auto* knob : knobs) {
    controls_.addAndMakeVisible(*knob);
    knob->setBounds(x, 0, kColumn, height);
    x += kColumn + kGap;
  }
  controls_.setBounds(0, power_.getHeight() + kGap, x - kGap, height);
  setSize(controls_.getWidth(), controls_.getBottom());
  enableKnobs(power_.value(), false);
  power_.onValueChange = [this](bool on) { enableKnobs(on, true); };
}

void TimeEffectsPanel::Section::enableKnobs(bool on, bool animate) {
  if (!on && controls_.hasKeyboardFocus(true)) power_.grabKeyboardFocus();
  controls_.setEnabled(on);
  controls_.setOff(!on, animate);
}

void TimeEffectsPanel::Section::paint(juce::Graphics& g) {
  auto row = getLocalBounds().removeFromTop(power_.getHeight());
  row.removeFromLeft(power_.getWidth() + kGap);
  paint::text(g, getTitle(), row, Fonts::sans(13, true), theme::kWhite);
}

TimeEffectsPanel::TimeEffectsPanel(Backend& backend)
    : rate_(backend, "flangerRate", dial("Rate", help::Key::flangerRate, scales::flangerRateHz(), 0.25)),
      depth_(backend, "flangerDepth", dial("Depth", help::Key::flangerDepth, scales::percent(), 50)),
      flangerFeedback_(backend, "flangerFeedback",
                       dial("Feedback", help::Key::flangerFeedback, scales::flangerFeedback(), 25,
                            Knob::Variant::bipolar)),
      flangerMix_(backend, "flangerMix", dial("Mix", help::Key::flangerMix, scales::percent(), 35)),
      time_(backend, "delayTime", dial("Time", help::Key::delayTime, scales::delayTimeMs(), 375)),
      delayFeedback_(backend, "delayFeedback", dial("Feedback", help::Key::delayFeedback,
                                                   scales::delayFeedback(), 35)),
      delayMix_(backend, "delayMix", dial("Mix", help::Key::delayMix, scales::percent(), 25)),
      flanger_(backend, "Flanger", "flangerEnabled", help::Key::flangerPower,
               {&rate_, &depth_, &flangerFeedback_, &flangerMix_}),
      delay_(backend, "Delay", "delayEnabled", help::Key::delayPower, {&time_, &delayFeedback_, &delayMix_}) {
  setTitle("Time effects");
  addAndMakeVisible(flanger_);
  addAndMakeVisible(delay_);
  flanger_.setTopLeftPosition(kBorder + kPad, kBorder + kPad);
  delay_.setTopLeftPosition(flanger_.getRight() + 2 * kPad + 1, flanger_.getY());
  setSize(delay_.getRight() + kPad + kBorder, delay_.getBottom() - Knob::kEditorOverflow + kPad + kBorder);
}

void TimeEffectsPanel::paint(juce::Graphics& g) {
  const auto box = getLocalBounds().toFloat();
  paint::fill(g, box, theme::kPanelCorner, theme::kPanelBg);
  paint::border(g, box, theme::kPanelCorner, theme::kBorder);
  g.setColour(theme::kBorder);
  g.fillRect(flanger_.getRight() + kPad, flanger_.getY(), 1, flanger_.getHeight() - Knob::kEditorOverflow);
}

}  // namespace t3k::ui
