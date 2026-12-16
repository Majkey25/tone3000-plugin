// Desktop standalone only. The previous backup stays available for
// explicit restore even if automatic backups have since been switched off.
#pragma once

#include "services/Services.h"
#include "widgets/form/FormRows.h"

namespace t3k::ui {

class RecoverySection : public ToggleRow, private UiPrefs::Listener, private juce::ChangeListener {
public:
  explicit RecoverySection(Services& services);
  ~RecoverySection() override;
  void addTo(FormStack& page);

private:
  void prefChanged(const juce::String& key) override;
  void changeListenerCallback(juce::ChangeBroadcaster*) override { sync(); }
  void sync();
  void restore();
  void status(const juce::String& message);

  Services& services_;
  FormStack* page_ = nullptr;
  FormButton restore_{"Restore Rig Backup", FormButton::cta()};
  FormBox restoreBox_{restore_, static_cast<float>(restore_.preferredHeight())};
  Paragraph message_;
  juce::ScopedMessageBox dialog_;
};

}  // namespace t3k::ui
