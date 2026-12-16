#include "RecoverySection.h"

#include "core/Help.h"

namespace t3k::ui {

RecoverySection::RecoverySection(Services& services)
    : FormStack(form::kControlGap),
      services_(services),
      automatic_("Back Up Rig Edits",
                 "Check for edits every 15 seconds. Keep the latest rig settings and one previous session. "
                 "Local models must stay available. Catalog models may need a connection.") {
  if (!services_.recovery) return;
  add(automatic_);
  add(warning_);
  add(restoreBox_);
  add(previousBox_);
  add(message_);
  setShown(message_, false);
  automatic_.onChange = [this](bool on) { services_.prefs.setBool(RigRecovery::kAutoBackup, on); };
  restore_.onClick = [this] { restore(RigRecovery::Copy::latest); };
  previous_.onClick = [this] { restore(RigRecovery::Copy::previous); };
  services_.prefs.addListener(this);
  services_.recovery->addChangeListener(this);
}

RecoverySection::~RecoverySection() {
  if (!services_.recovery) return;
  services_.prefs.removeListener(this);
  services_.recovery->removeChangeListener(this);
  services_.recovery->cancelRestore();
}

void RecoverySection::addTo(FormStack& page, ToggleRow* advancedTools) {
  if (!services_.recovery) return;
  page_ = &page;
  advancedTools_ = advancedTools;
  page.add(*this);
  sync();
}

void RecoverySection::prefChanged(const juce::String& key) {
  if (key == UiPrefs::kAdvancedTools || key == RigRecovery::kAutoBackup) {
    setShown(message_, false);
    sync();
  }
}

void RecoverySection::sync() {
  const bool advanced = services_.prefs.getBool(UiPrefs::kAdvancedTools, false);
  const bool enabled = services_.prefs.getBool(RigRecovery::kAutoBackup, false);
  const bool previous = services_.recovery->hasBackup(RigRecovery::Copy::previous);
  const bool latest = advanced || enabled || services_.recovery->hasBackup(RigRecovery::Copy::latest);
  automatic_.setValue(enabled, isShowing());
  if (!advanced && !enabled && automatic_.hasKeyboardFocus(true) && advancedTools_)
    advancedTools_->focusToggle();
  setShown(automatic_, advanced || enabled);
  setShown(restoreBox_, latest);
  setShown(previousBox_, previous);
  juce::String warning;
  if (enabled && !advanced) {
    warning = "Backups paused. Turn on Advanced Tools to resume.";
  } else {
    switch (services_.recovery->issue()) {
      case RigRecovery::Issue::loading: warning = "Waiting for models to load before backing up."; break;
      case RigRecovery::Issue::failedModel: warning = "Backups paused. Retry or remove the failed model."; break;
      case RigRecovery::Issue::write: warning = "Could not update the backup. Check model files and disk space."; break;
      case RigRecovery::Issue::inUse: warning = "Backups paused. Another window is backing up its rig."; break;
      case RigRecovery::Issue::none: break;
    }
  }
  if (isShowing() && warning.isNotEmpty() && warning != warning_.getTitle()) help::announce(warning);
  warning_.setText(warning);
  setShown(warning_, warning.isNotEmpty());
  if (page_) page_->setShown(*this, latest || previous);
}

void RecoverySection::status(const juce::String& message) {
  message_.setText(message);
  setShown(message_, true);
  help::announce(message);
}

juce::MessageBoxOptions RecoverySection::restorePrompt(juce::Component& parent, const juce::String& savedAt) {
  // JUCE 9 assigns a preferred action Return instead of the cancel role's Escape.
  return juce::MessageBoxOptions()
      .withAssociatedComponent(&parent)
      .withIconType(juce::MessageBoxIconType::QuestionIcon)
      .withTitle("Restore rig backup?")
      .withMessage("Replace the current rig with the settings from " + savedAt +
                   "? You can undo this change. Saved presets stay untouched.")
      .withButton(juce::MessageBoxButtonOptions("Cancel", 0).withRole(juce::MessageBoxButtonRole::cancel))
      .withButton("Restore", 1);
}

void RecoverySection::restore(RigRecovery::Copy copy) {
  juce::String savedAt;
  const auto prepared = services_.recovery->prepareRestore(savedAt, copy);
  if (prepared.failed()) {
    status(prepared.getErrorMessage());
    return;
  }
  juce::Component::SafePointer<RecoverySection> self(this);
  dialog_ = juce::AlertWindow::showScopedAsync(restorePrompt(*this, savedAt), [self](int choice) {
    if (!self) return;
    auto& recovery = *self->services_.recovery;
    if (choice != 1) {
      recovery.cancelRestore();
      self->status("Restore cancelled. Your current rig is unchanged.");
      return;
    }
    const auto result = recovery.confirmRestore();
    self->status(result.wasOk() ? "Rig settings restored. Save a preset to keep them." : result.getErrorMessage());
  });
}

}  // namespace t3k::ui
