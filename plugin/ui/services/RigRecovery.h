// Optional editor service. Only the desktop standalone provides it.
#pragma once

#include <juce_events/juce_events.h>

namespace t3k::ui {

class RigRecovery : public juce::ChangeBroadcaster {
public:
  static constexpr auto kAutoBackup = "t3k.autoBackup";
  ~RigRecovery() override = default;

  // Pin the exact backup shown in the confirmation, even if another
  // standalone window writes a newer copy while the dialog is open.
  virtual juce::Result prepareRestore(juce::String& savedAt) = 0;
  virtual juce::Result confirmRestore() = 0;
  virtual void cancelRestore() = 0;
  virtual bool lastWriteFailed() const = 0;
};

}  // namespace t3k::ui
