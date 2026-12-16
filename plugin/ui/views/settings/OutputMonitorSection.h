#pragma once

#include "OutputMonitor.h"
#include "services/Services.h"
#include "widgets/form/FormRows.h"
#include "widgets/form/SelectField.h"

namespace t3k::ui {

class OutputMonitorSection : public FormStack, private UiPrefs::Listener, private UiClock::Listener {
public:
  explicit OutputMonitorSection(Services& services);
  ~OutputMonitorSection() override;
  void addTo(FormStack& page, ToggleRow* advancedTools = nullptr);

  // The settings screen is created on demand. Restore EQ once at editor
  // startup so the first preset also gets the user's monitor correction.
  static void restore(Services& services);
  static bool handleKey(Services& services, const juce::KeyPress& key);

private:
  class Bands : public FormItem {
  public:
    Bands();
    float heightFor(float width) const override;
    void resized() override;

    std::array<FieldRow, 3> labels{FieldRow("Bass"), FieldRow("Mid"), FieldRow("Treble")};
    std::array<SelectField, 3> controls{SelectField("Output EQ bass"), SelectField("Output EQ mid"),
                                        SelectField("Output EQ treble")};
  };

  void prefChanged(const juce::String& key) override;
  void tick() override;
  void sync();
  void save(OutputMonitor::Eq eq);

  Services& services_;
  OutputMonitor* monitor_ = nullptr;
  FormStack* page_ = nullptr;
  ToggleRow* advancedTools_ = nullptr;
  ToggleRow bypass_, eq_;
  Bands bands_;
  FormButton reset_;
  FormBox resetBox_;
};

}  // namespace t3k::ui
