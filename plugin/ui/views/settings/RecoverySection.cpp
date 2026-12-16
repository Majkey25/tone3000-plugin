#include "RecoverySection.h"

#include "services/RigRecovery.h"

namespace t3k::ui {

RecoverySection::RecoverySection(Services& services)
    : ToggleRow("Back Up Rig Edits",
                "Check for edits every 15 seconds and keep one local copy of your rig settings. "
                "Local models must stay available. Catalog models may need a connection."),
      services_(services) {
  if (!services_.recovery) return;
  content().add(restoreBox_);
  content().add(message_);
  setExpanded(true);
  onChange = [this](bool on) { services_.prefs.setBool(RigRecovery::kAutoBackup, on); };
  restore_.onClick = [this] { restore(); };
  services_.prefs.addListener(this);
  services_.recovery->addChangeListener(this);
}

RecoverySection::~RecoverySection() {
  if (!services_.recovery) return;
  services_.prefs.removeListener(this);
  services_.recovery->removeChangeListener(this);
  services_.recovery->cancelRestore();
}

void RecoverySection::addTo(FormStack& page) {
  if (!services_.recovery) return;
  page_ = &page;
  page.add(*this);
  sync();
}

void RecoverySection::prefChanged(const juce::String& key) {
  if (key == UiPrefs::kAdvancedTools || key == RigRecovery::kAutoBackup) sync();
}

void RecoverySection::sync() {
  setValue(services_.prefs.getBool(RigRecovery::kAutoBackup, false), isShowing());
  status(services_.recovery->lastWriteFailed() ? "Could not update the backup. Check model files and disk space."
                                              : juce::String());
  if (page_) page_->setShown(*this, services_.prefs.getBool(UiPrefs::kAdvancedTools, false));
}

void RecoverySection::status(const juce::String& message) {
  message_.setText(message);
  content().setShown(message_, message.isNotEmpty());
}

void RecoverySection::restore() {
  juce::String savedAt;
  const auto prepared = services_.recovery->prepareRestore(savedAt);
  if (prepared.failed()) {
    status(prepared.getErrorMessage());
    return;
  }
  const auto options = juce::MessageBoxOptions()
                           .withAssociatedComponent(this)
                           .withIconType(juce::MessageBoxIconType::QuestionIcon)
                           .withTitle("Restore rig backup?")
                           .withMessage("Replace the current rig with the settings from " + savedAt +
                                        "? You can undo this change. Saved presets stay untouched.")
                           .withButton(juce::MessageBoxButtonOptions("Cancel", 0)
                                           .withRole(juce::MessageBoxButtonRole::cancel)
                                           .withPreferredAction())
                           .withButton("Restore", 1);
  juce::Component::SafePointer<RecoverySection> self(this);
  dialog_ = juce::AlertWindow::showScopedAsync(options, [self](int choice) {
    if (!self) return;
    auto& recovery = *self->services_.recovery;
    if (choice != 1) {
      recovery.cancelRestore();
      return;
    }
    const auto result = recovery.confirmRestore();
    self->status(result.wasOk() ? "Rig settings restored. Save a preset to keep them." : result.getErrorMessage());
  });
}

}  // namespace t3k::ui
