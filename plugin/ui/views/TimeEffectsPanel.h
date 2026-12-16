// Post-chain effects in signal order. The faceplate creates this panel on
// first use, so a hidden FX control only needs to watch the power switches.
#pragma once

#include <initializer_list>

#include "widgets/AccessibleGroup.h"
#include "widgets/DimGroup.h"
#include "widgets/ParamControls.h"
#include "widgets/Popover.h"

namespace t3k::ui {

class TimeEffectsPanel : public Popover {
public:
  explicit TimeEffectsPanel(Backend& backend);
  void paint(juce::Graphics& g) override;

private:
  class Section : public a11y::AccessibleGroup {
  public:
    Section(Backend& backend, const char* name, const char* powerId, help::Key help,
            std::initializer_list<ParamKnob*> knobs);
    void paint(juce::Graphics& g) override;

  private:
    void enableKnobs(bool on, bool animate);
    ParamPowerButton power_;
    DimGroup controls_;
  };

  ParamKnob rate_, depth_, flangerFeedback_, flangerMix_;
  ParamKnob time_, delayFeedback_, delayMix_;
  Section flanger_, delay_;
};

}  // namespace t3k::ui
