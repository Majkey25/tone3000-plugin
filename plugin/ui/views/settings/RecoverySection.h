// Desktop standalone only. The previous backup stays available for
// explicit restore even if automatic backups have since been switched off.
#pragma once

#include "services/RigRecovery.h"
#include "services/Services.h"
#include "widgets/form/FormRows.h"

namespace t3k::ui {

class RecoverySection : public FormStack, private UiPrefs::Listener, private juce::ChangeListener {
public:
  explicit RecoverySection(Services& services);
  ~RecoverySection() override;
  void addTo(FormStack& page, ToggleRow* advancedTools = nullptr);
  static juce::MessageBoxOptions restorePrompt(juce::Component& parent, const juce::String& savedAt);

private:
  void prefChanged(const juce::String& key) override;
  void changeListenerCallback(juce::ChangeBroadcaster*) override { sync(); }
  void sync();
  void restore(RigRecovery::Copy copy);
  void status(const juce::String& message);

  Services& services_;
  FormStack* page_ = nullptr;
  ToggleRow* advancedTools_ = nullptr;
  ToggleRow automatic_;
  Paragraph warning_;
  FormButton restore_{"Restore Rig Backup", FormButton::cta()};
  FormBox restoreBox_{restore_, static_cast<float>(restore_.preferredHeight())};
  FormButton previous_{"Restore Previous Session", FormButton::cta()};
  FormBox previousBox_{previous_, static_cast<float>(previous_.preferredHeight())};
  Paragraph message_;
  juce::ScopedMessageBox dialog_;
};

}  // namespace t3k::ui
