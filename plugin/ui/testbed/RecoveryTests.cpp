// Exercise the real plugin settings page with an in-memory recovery service.
#include "Drive.h"
#include "MockBackend.h"
#include "MockSession.h"
#include "services/RigRecovery.h"
#include "views/settings/RecoverySection.h"
#include "views/settings/SettingsScreen.h"

namespace t3k::ui::testbed {
namespace {

struct RecoveryTests : juce::UnitTest {
  RecoveryTests() : juce::UnitTest("Standalone rig recovery controls", "ui") {}

  void runTest() override {
    struct NoShell : Shell {
      void setExtraContentHeight(int, int) override {}
    } shell;
    struct MockRecovery : RigRecovery {
      bool hasBackup(Copy copy) const override { return copy == Copy::latest ? latest : previous; }
      juce::Result prepareRestore(juce::String&, Copy copy) override {
        requested = copy;
        return juce::Result::fail("No rig backup yet.");
      }
      juce::Result confirmRestore() override {
        ++restores;
        return juce::Result::ok();
      }
      void cancelRestore() override {}
      Issue issue() const override { return problem; }
      Issue problem = Issue::none;
      Copy requested = Copy::latest;
      bool latest = false, previous = false;
      int restores = 0;
    } recovery;
    MockBackend backend(juce::var{});
    MockSession session({}, {});
    UiPrefs prefs;
    Services services(backend, session, shell, prefs, false);

    beginTest("Hosted settings omit recovery even when Advanced Tools is on");
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    {
      SettingsScreen host(services, SettingsScreen::Tab::plugin);
      host.setSize(1024, 578);
      host.setVisible(true);
      expect(drive::buttonNamed(host, "Restore Rig Backup") == nullptr);
      expect(drive::buttonNamed(host, "Back Up Rig Edits") == nullptr);
    }

    beginTest("Explicit opt-in, independent restore and visible feedback without a backup");
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    services.recovery = &recovery;
    SettingsScreen screen(services, SettingsScreen::Tab::plugin);
    screen.setSize(1024, 578);
    screen.setVisible(true);
    expect(drive::buttonNamed(screen, "Back Up Rig Edits") == nullptr);
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    auto* toggle = drive::buttonNamed(screen, "Back Up Rig Edits");
    auto* restore = drive::buttonNamed(screen, "Restore Rig Backup");
    expect(toggle != nullptr && restore != nullptr);
    if (!toggle || !restore) return;
    expect(!toggle->getToggleState());
    toggle->onClick();
    expect(prefs.getBool(RigRecovery::kAutoBackup, false));
    toggle->onClick();
    expect(!prefs.getBool(RigRecovery::kAutoBackup, true));
    restore->onClick();
    expectEquals(recovery.restores, 0);
    auto* message = drive::find(screen, [](juce::Component& c) { return c.getTitle() == "No rig backup yet."; });
    expect(message != nullptr && message->isVisible());
    if (!message) return;
    screen.scrollToHeading("Back Up Rig Edits");
    const auto buttonBox = screen.getLocalArea(restore, restore->getLocalBounds());
    const auto messageBox = screen.getLocalArea(message, message->getLocalBounds());
    expect(!buttonBox.isEmpty() && screen.getLocalBounds().contains(buttonBox));
    expect(!messageBox.isEmpty() && screen.getLocalBounds().contains(messageBox));
    expect(buttonBox.getBottom() <= messageBox.getY());
    beginTest("Show blocked backups and let users switch them off while Advanced Tools is hidden");
    const auto warning = [&](const juce::String& prefix) {
      return drive::find(screen, [&](juce::Component& c) {
        return c.isVisible() && c.getTitle().startsWith(prefix);
      }) != nullptr;
    };
    toggle->onClick();
    recovery.problem = RigRecovery::Issue::write;
    recovery.sendSynchronousChangeMessage();
    expect(warning("Could not update the backup"));
    recovery.problem = RigRecovery::Issue::inUse;
    recovery.sendSynchronousChangeMessage();
    expect(warning("Backups paused. Another window"));
    recovery.problem = RigRecovery::Issue::loading;
    recovery.sendSynchronousChangeMessage();
    expect(warning("Waiting for models"));
    recovery.problem = RigRecovery::Issue::failedModel;
    recovery.sendSynchronousChangeMessage();
    expect(warning("Backups paused. Retry"));
    recovery.problem = RigRecovery::Issue::none;
    recovery.sendSynchronousChangeMessage();
    expect(!warning("Backups paused."));
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    expect(warning("Backups paused. Turn on Advanced Tools"));
    expect(drive::buttonNamed(screen, "Back Up Rig Edits") == toggle);
    expect(drive::buttonNamed(screen, "Restore Rig Backup") == restore);
    toggle->onClick();
    expect(!prefs.getBool(RigRecovery::kAutoBackup, true));
    expect(drive::buttonNamed(screen, "Restore Rig Backup") == nullptr);

    beginTest("Both backup generations remain discoverable without re-enabling automatic writes");
    recovery.latest = recovery.previous = true;
    recovery.sendSynchronousChangeMessage();
    expect(drive::buttonNamed(screen, "Back Up Rig Edits") == nullptr);
    expect(drive::buttonNamed(screen, "Restore Rig Backup") == restore);
    auto* previous = drive::buttonNamed(screen, "Restore Previous Session");
    expect(previous != nullptr);
    if (previous) {
      previous->onClick();
      expect(recovery.requested == RigRecovery::Copy::previous);
      restore->onClick();
      expect(recovery.requested == RigRecovery::Copy::latest);
      expectEquals(recovery.restores, 0);
    }

    beginTest("The JUCE alert binds Escape to Cancel and no default shortcut to Restore");
    auto alert = screen.getLookAndFeel().createAlertWindowForOptions(RecoverySection::restorePrompt(screen, "12:00"));
    auto* cancel = alert->getButton("Cancel");
    auto* confirm = alert->getButton("Restore");
    expect(cancel && cancel->isRegisteredForShortcut(juce::KeyPress(juce::KeyPress::escapeKey)));
    expect(confirm && !confirm->isRegisteredForShortcut(juce::KeyPress(juce::KeyPress::returnKey)));
  }
};

RecoveryTests recoveryTests;
}  // namespace
}  // namespace t3k::ui::testbed
