#include "Drive.h"
#include "Host.h"
#include "views/settings/OutputMonitorSection.h"

namespace t3k::ui::testbed {
namespace {
struct MonitorBackend final : MockBackend {
  using MockBackend::MockBackend;
  OutputMonitor* standaloneMonitor() override { return standalone ? &monitor : nullptr; }
  bool standalone = true;
  OutputMonitor monitor;
};

struct MonitorShell final : Shell {
  void setExtraContentHeight(int, int) override {}
};

template <typename T>
T* visibleControl(juce::Component& parent, const juce::String& name) {
  for (auto* child : parent.getChildren()) {
    if (!child->isVisible()) continue;
    if (auto* control = dynamic_cast<T*>(child); control && control->getName() == name)
      return control;
    if (auto* control = visibleControl<T>(*child, name)) return control;
  }
  return nullptr;
}

struct OutputMonitorTests final : juce::UnitTest {
  OutputMonitorTests() : juce::UnitTest("Standalone output settings", "ui") {}

  void runTest() override {
    beginTest("Only standalone Advanced Tools enables the bypass keys and controls");
    const auto fixtures = Fixtures::load(fixturesDir().getChildFile("scenarios.json"));
    const auto* scenario = fixtures.find("main-stereo");
    expect(scenario != nullptr);
    if (!scenario) return;
    MonitorBackend backend(scenario->data);
    MockSession session(scenario->data, fixtures.root);
    UiPrefs prefs;
    MonitorShell shell;
    Services services(backend, session, shell, prefs, false);
    using Section = OutputMonitorSection;
    using Key = juce::KeyPress;
    const Key engage(Key::F9Key), release(Key::F9Key, juce::ModifierKeys::shiftModifier, 0);
    Section::restore(services);
    FormStack page;
    page.setSize(480, 600);
    Section section(services);
    section.addTo(page);
    expect(!section.isVisible());
    expect(!Section::handleKey(services, engage));
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    expect(section.isVisible());
    expect(Section::handleKey(services, engage));
    expect(Section::handleKey(services, engage));
    expect(backend.monitor.isBypassed());
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    expect(section.isVisible());
    expect(Section::handleKey(services, release));
    expect(!backend.monitor.isBypassed());

    beginTest("The bypass indicator survives the toast and restores without moving other controls");
    {
      prefs.setBool(UiPrefs::kAdvancedTools, true);
      services.hints.setEnabled(false);
      PluginHeader header(services);
      const auto presetBounds = header.presetBar().getBounds();
      auto restore = [&] { return visibleControl<Clickable>(header, "Restore rig"); };
      expect(restore() == nullptr);
      expect(Section::handleKey(services, engage));
      services.toast.clear();
      drive::wait(3 * UiClock::kPeriodMs);
      auto* button = restore();
      expect(button != nullptr);
      if (!button) return;
      expect(button->getWantsKeyboardFocus());
      expect(button->accessibleName().contains("Rig bypassed"));
      expect(button->createAccessibilityHandler()->getHelp().contains("Shift+F9"));
      expect(header.getLocalBounds().contains(button->getBounds()));
      expect(!button->getBounds().intersects(presetBounds));
      button->onClick();
      expect(!backend.monitor.isBypassed());
      expect(restore() == nullptr);
      expect(header.presetBar().getBounds() == presetBounds);
      expect(Section::handleKey(services, engage));
      drive::wait(3 * UiClock::kPeriodMs);
      expect(restore() != nullptr);
      expect(Section::handleKey(services, release));
      drive::wait(3 * UiClock::kPeriodMs);
      expect(restore() == nullptr);
    }

    beginTest("The three EQ controls fit side by side and the EQ survives closing settings");
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    auto* toggle = visibleControl<PillToggle>(page, "Global Output EQ");
    expect(toggle != nullptr);
    if (!toggle) return;
    toggle->onClick();
    int right = 0;
    for (const auto* band : {"bass", "mid", "treble"}) {
      auto* field = visibleControl<SelectField>(page, juce::String("Output EQ ") + band);
      expect(field != nullptr);
      if (!field) return;
      const auto bounds = page.getLocalArea(field, field->getLocalBounds());
      expect(!bounds.isEmpty() && page.getLocalBounds().contains(bounds));
      expect(bounds.getX() >= right);
      right = bounds.getRight();
      expectEquals(field->selectedLabel(), juce::String("0 dB"));
      field->onChange("-4");
    }
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    expect(section.isVisible());
    expect(visibleControl<PillToggle>(page, "Emergency Bypass") == nullptr);
    backend.monitor.setEq({});
    Section::restore(services);
    expect(backend.monitor.getEq().enabled);
    for (const auto gain : backend.monitor.getEq().db) expectEquals(static_cast<int>(gain), -4);
    toggle->onClick();
    expect(!section.isVisible());

    beginTest("Malformed preferences fail flat and a host has no controls or shortcut");
    prefs.set("t3k.standaloneOutputEq", R"({"enabled":true,"bass":50,"mid":0,"treble":0})");
    Section::restore(services);
    expect(!backend.monitor.getEq().enabled);
    backend.standalone = false;
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    FormStack hostPage;
    Section hostSection(services);
    hostSection.addTo(hostPage);
    expectEquals(hostPage.getNumChildComponents(), 0);
    expect(!Section::handleKey(services, engage));
    backend.monitor.setBypassed(true);
    PluginHeader hosted(services);
    expect(visibleControl<Clickable>(hosted, "Restore rig") == nullptr);
  }
};
OutputMonitorTests outputMonitorTests;
}  // namespace
}  // namespace t3k::ui::testbed
