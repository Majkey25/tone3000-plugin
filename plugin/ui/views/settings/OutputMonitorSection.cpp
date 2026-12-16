#include "OutputMonitorSection.h"

#include <cmath>

#include "core/Design.h"
#include "widgets/AccessibleGroup.h"

namespace t3k::ui {
namespace {
constexpr const char* kEqPref = "t3k.standaloneOutputEq";
constexpr std::array<const char*, 3> kNames{"bass", "mid", "treble"};

OutputMonitor::Eq savedEq(const UiPrefs& prefs) {
  const auto saved = prefs.getJson(kEqPref);
  const auto enabled = saved.getProperty("enabled", {});
  if (!enabled.isBool()) return {};
  OutputMonitor::Eq eq;
  eq.enabled = static_cast<bool>(enabled);
  for (size_t i = 0; i < eq.db.size(); ++i) {
    const auto value = saved.getProperty(kNames[i], {});
    if (!value.isInt() || std::abs(static_cast<double>(value)) > OutputMonitor::kRangeDb)
      return {};
    eq.db[i] = static_cast<std::int8_t>(static_cast<int>(value));
  }
  return eq;
}

void setBypass(Services& services, OutputMonitor& monitor, bool on) {
  monitor.setBypassed(on);
  services.toast.show(on ? "Rig bypassed" : "Rig restored");
}
}  // namespace

OutputMonitorSection::Bands::Bands() {
  std::vector<SelectField::Option> options;
  for (int db = OutputMonitor::kRangeDb; db >= -OutputMonitor::kRangeDb; --db) {
    const juce::String value(db);
    options.push_back({value, (db > 0 ? "+" : "") + value + " dB", {}});
  }
  for (size_t i = 0; i < controls.size(); ++i) {
    controls[i].setOptions(options);
    labels[i].content().add(controls[i]);
    addAndMakeVisible(labels[i]);
  }
}

float OutputMonitorSection::Bands::heightFor(float width) const {
  return labels.front().heightFor((width - 2 * form::kControlGap) / 3);
}

void OutputMonitorSection::Bands::resized() {
  const float width = (static_cast<float>(getWidth()) - 2 * form::kControlGap) / 3;
  float x = 0;
  for (auto& label : labels) {
    placeChild(label, {x, 0, width, label.heightFor(width)});
    x += width + form::kControlGap;
  }
}

OutputMonitorSection::OutputMonitorSection(Services& services)
    : FormStack(form::kSectionGap),
      services_(services),
      monitor_(services.backend.standaloneMonitor()),
      bypass_("Emergency Bypass",
              juce::String("Switch to clean input at -6 dB. This skips the rig and output EQ until you "
                           "switch back or quit.") +
                  (design::kIos ? "" : " Press F9 to bypass or Shift+F9 to return.")),
      eq_("Global Output EQ",
          "Adjust your speakers or headphones across all presets on this device. "
          "Lower the output volume before boosting a band."),
      reset_("Reset EQ to flat", FormButton::text(form::kBodyPx, false, theme::kLinkBlue)),
      resetBox_(reset_, static_cast<float>(reset_.preferredHeight())) {
  if (!monitor_) return;
  bypass_.onChange = [this](bool on) {
    setBypass(services_, *monitor_, on);
    sync();
  };
  add(bypass_);

  eq_.onChange = [this](bool on) {
    auto eq = monitor_->getEq();
    eq.enabled = on;
    save(eq);
  };
  for (size_t i = 0; i < bands_.controls.size(); ++i) {
    bands_.controls[i].onChange = [this, i](const juce::String& value) {
      auto eq = monitor_->getEq();
      eq.db[i] = static_cast<std::int8_t>(value.getIntValue());
      save(eq);
    };
  }
  reset_.onClick = [this] {
    auto eq = monitor_->getEq();
    eq.db = {};
    save(eq);
  };
  eq_.content().add(bands_);
  eq_.content().add(resetBox_);
  add(eq_);
  a11y::makeGroup(*this, "Standalone output");
  services_.prefs.addListener(this);
  services_.clock.addListener(this);
}

OutputMonitorSection::~OutputMonitorSection() {
  if (!monitor_) return;
  services_.clock.removeListener(this);
  services_.prefs.removeListener(this);
}

void OutputMonitorSection::addTo(FormStack& page, ToggleRow* advancedTools) {
  if (!monitor_) return;
  page_ = &page;
  advancedTools_ = advancedTools;
  page.add(*this);
  sync();
}

void OutputMonitorSection::restore(Services& services) {
  if (auto* monitor = services.backend.standaloneMonitor())
    monitor->setEq(savedEq(services.prefs));
}

bool OutputMonitorSection::handleKey(Services& services, const juce::KeyPress& key) {
  if (!key.isKeyCode(juce::KeyPress::F9Key)) return false;
  const auto mods = key.getModifiers();
  if (mods.isCtrlDown() || mods.isCommandDown() || mods.isAltDown()) return false;
  auto* monitor = services.backend.standaloneMonitor();
  if (!monitor || (!monitor->isBypassed() && !services.prefs.getBool(UiPrefs::kAdvancedTools, false)))
    return false;
  // Separate commands make auto-repeat harmless when the key is held down.
  const bool bypass = !mods.isShiftDown();
  if (monitor->isBypassed() != bypass) setBypass(services, *monitor, bypass);
  return true;
}

void OutputMonitorSection::save(OutputMonitor::Eq eq) {
  monitor_->setEq(eq);
  sync();
  auto* saved = new juce::DynamicObject();
  saved->setProperty("enabled", eq.enabled);
  for (size_t i = 0; i < eq.db.size(); ++i)
    saved->setProperty(kNames[i], static_cast<int>(eq.db[i]));
  services_.prefs.setJson(kEqPref, juce::var(saved));
}

void OutputMonitorSection::prefChanged(const juce::String& key) {
  if (key == UiPrefs::kAdvancedTools) sync();
}

void OutputMonitorSection::tick() {
  if (bypass_.value() != monitor_->isBypassed()) sync();
}

void OutputMonitorSection::sync() {
  const bool advanced = services_.prefs.getBool(UiPrefs::kAdvancedTools, false);
  const auto eq = monitor_->getEq();
  const bool bypass = monitor_->isBypassed();
  bypass_.setValue(bypass);
  eq_.setValue(eq.enabled);
  if (!advanced && advancedTools_ &&
      ((!bypass && bypass_.hasKeyboardFocus(true)) || (!eq.enabled && eq_.hasKeyboardFocus(true))))
    advancedTools_->focusToggle();
  eq_.setExpanded(eq.enabled);
  for (size_t i = 0; i < eq.db.size(); ++i)
    bands_.controls[i].setValue(juce::String(static_cast<int>(eq.db[i])));
  // Hiding Advanced Tools never changes the sound or hides the way back.
  setShown(bypass_, advanced || bypass);
  setShown(eq_, advanced || eq.enabled);
  if (page_) page_->setShown(*this, advanced || bypass || eq.enabled);
}

}  // namespace t3k::ui
