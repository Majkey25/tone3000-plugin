// UiTestbed --selftest. Exercise the real MIDI section with in-memory
// preferences and a stereo rig with a shared head.
#include "Drive.h"
#include "Host.h"
#include "views/settings/MidiMapSection.h"
#include "widgets/TextField.h"

namespace t3k::ui::testbed {
namespace {

struct MidiExpressionTests : juce::UnitTest {
  MidiExpressionTests() : juce::UnitTest("MIDI expression settings", "ui") {}

  void runTest() override {
    const auto fixtures = Fixtures::load(fixturesDir().getChildFile("scenarios.json"));
    const auto* scenario = fixtures.find("main-stereo-branched");
    if (scenario == nullptr) {
      expect(false, "main-stereo-branched scenario missing");
      return;
    }
    struct NoShell : Shell {
      void setExtraContentHeight(int, int) override {}
    } shell;
    UiPrefs prefs;
    MockBackend backend(scenario->data);
    MockSession session(scenario->data, fixtures.root);
    Services services(backend, session, shell, prefs, false);
    MidiMapSection section(services);
    section.setSize(480, 1600);
    const auto named = [&](const juce::String& name) {
      return drive::find(section, [&](auto& c) { return c.getName() == name && c.isVisible(); });
    };
    auto* picker = dynamic_cast<SelectField*>(named("Control to map"));
    expect(picker != nullptr);
    if (!picker) return;
    const auto offers = [picker](const juce::String& target) {
      for (const auto& option : picker->options())
        if (option.value == target) return true;
      return false;
    };

    beginTest("the basic picker retains powers and hides expression controls");
    expect(offers("block1Power"));
    expect(!offers("block1Input") && !offers("rightBlock2Output"));
    services.midiMap.setCcMapping("gateEnabled", 5);
    expect(named("Pickup") == nullptr);
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    expect(named("Pickup") == nullptr, "a switch has no expression options");

    beginTest("both paths count their shared head and skip empty inserts");
    expect(offers("block1Input") && offers("block2Mix") && offers("block2Output"));
    expect(offers("rightBlock1Input") && offers("rightBlock2Mix") && offers("rightBlock2Output"));
    expect(!offers("block3Mix") && !offers("rightBlock3Input"));
    services.midiMap.setCcMapping("block2Mix", 11);
    expect(!offers("block2Mix"));
    auto& store = services.midiMap;
    const auto getMapping = [&]() -> const MidiMapping* {
      return store.state() ? store.state()->mappingFor("block2Mix") : nullptr;
    };
    juce::Component::SafePointer<TextField> low(dynamic_cast<TextField*>(named("Min %")));
    juce::Component::SafePointer<TextField> high(dynamic_cast<TextField*>(named("Max %")));
    expect(low != nullptr && high != nullptr);
    if (!low || !high || !getMapping()) return;

    beginTest("bounds commit on Return or blur and keep both editors alive across a refresh");
    for (int width : {320, 480}) {
      section.setSize(width, 1600);
      auto* panel = low->getParentComponent();
      expect(panel != nullptr && !panel->getBounds().isEmpty());
      if (panel == nullptr) return;
      for (auto* child : panel->getChildren()) {
        expect(!child->getBounds().isEmpty() && panel->getLocalBounds().contains(child->getBounds()));
        for (auto* other : panel->getChildren())
          if (other != child) expect(!child->getBounds().intersects(other->getBounds()));
      }
    }
    low->setText("12,5");
    low->onEnter();
    expectEquals(getMapping()->minimum, 0.0f);
    drive::wait(30);
    expect(low != nullptr && high != nullptr);
    if (!low || !high) return;
    expectEquals(getMapping()->minimum, 0.125f);
    high->setText("70");
    high->onBlur();
    drive::wait(30);
    expectEquals(getMapping()->maximum, 0.7f);
    if (!low) return;
    low->setText("85");
    low->onEnter();
    drive::wait(30);
    expectEquals(getMapping()->minimum, 0.125f);

    beginTest("custom rows remain editable without exposing new controls in basic mode");
    for (const auto* name : {"Reverse", "Pickup"}) {
      auto* button = dynamic_cast<PillToggle*>(named(name));
      expect(button != nullptr);
      if (!button) return;
      button->onClick();
      drive::wait(30);
    }
    expect(getMapping()->reverse && getMapping()->pickup);
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    expect(!offers("block1Mix"));
    expect(named("Pickup") != nullptr);
    store.setCcMapping("inputLevel", 11);
    expect(store.state()->mappingFor("inputLevel") != nullptr);
    store.removeMapping("block2Mix");
    expect(named("Pickup") == nullptr && named("Min %") == nullptr);
  }
};

MidiExpressionTests midiExpressionTests;

}  // namespace
}  // namespace t3k::ui::testbed
