// Exercise the real plugin settings page with an in-memory recovery service.
#include "Drive.h"
#include "MockBackend.h"
#include "MockSession.h"
#include "services/RigRecovery.h"
#include "views/settings/SettingsScreen.h"

namespace t3k::ui::testbed {
namespace {

struct RecoveryTests : juce::UnitTest {
  RecoveryTests() : juce::UnitTest("Standalone rig recovery controls", "ui") {}

  void runTest() override {
    struct NoShell : Shell {
      void setExtraContentHeight(int, int) override {}
    } shell;
    struct MissingBackup : RigRecovery {
      juce::Result prepareRestore(juce::String&) override { return juce::Result::fail("No rig backup yet."); }
      juce::Result confirmRestore() override {
        ++restores;
        return juce::Result::ok();
      }
      void cancelRestore() override {}
      bool lastWriteFailed() const override { return failed; }
      bool failed = false;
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
    recovery.failed = true;
    recovery.sendSynchronousChangeMessage();
    expect(message->getTitle().startsWith("Could not update the backup"));
    recovery.failed = false;
    recovery.sendSynchronousChangeMessage();
    expect(!message->isVisible());
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    expect(drive::buttonNamed(screen, "Restore Rig Backup") == nullptr);
  }
};

RecoveryTests recoveryTests;
}  // namespace
}  // namespace t3k::ui::testbed
