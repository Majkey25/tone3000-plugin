// `UiTestbed --selftest`: the tuner's adjustable reference A4
// (plugin/docs/tuner-reference.md). The stored value's parsing, the note
// math against a moved reference, the feed's retune, and the tuner screen's
// controls, keys and spoken reading with and without Advanced Tools.
#include <juce_gui_basics/juce_gui_basics.h>

#include "Host.h"
#include "MockBackend.h"
#include "MockSession.h"
#include "Scenarios.h"
#include "core/Pitch.h"
#include "services/Services.h"
#include "services/TunerFeed.h"
#include "views/TunerView.h"

namespace t3k::ui::testbed {

namespace {

const juce::String kSharp = juce::String::fromUTF8("\xe2\x99\xaf");

juce::var reading(double hz) {
  auto* o = new juce::DynamicObject();
  o->setProperty("frequency", hz);
  o->setProperty("confidence", 1.0);
  return juce::var(o);
}

struct TunerReferenceMathTests : juce::UnitTest {
  TunerReferenceMathTests() : juce::UnitTest("Tuner reference math", "ui") {}

  void runTest() override {
    beginTest("a stored reference is a whole hertz in range");
    expectEquals(pitch::parseReferenceHz("440"), 440);
    expectEquals(pitch::parseReferenceHz("432"), 432);
    expectEquals(pitch::parseReferenceHz("415"), 415);
    expectEquals(pitch::parseReferenceHz("466"), 466);
    expectEquals(pitch::parseReferenceHz(" 442\n"), 442);

    beginTest("anything else is concert pitch");
    for (const char* bad : {"", " ", "414", "467", "0", "4400", "0432", "432.5", "432,5", "-432", "+432", "4e2",
                            "0x1b0", "432Hz", "A4", "true", "null", "{\"hz\":432}", "99999999999999999999"})
      expectEquals(pitch::parseReferenceHz(bad), pitch::kReferenceDefaultHz, juce::String("stored: ") + bad);

    beginTest("the default reference reads as before");
    const auto concert = pitch::fromFrequency(440);
    expectEquals(concert.name, juce::String("A"));
    expectEquals(concert.octave, 4);
    expectWithinAbsoluteError(concert.cents, 0.0f, 0.01f);
    expectWithinAbsoluteError(pitch::fromFrequency(440, pitch::kReferenceDefaultHz).cents, concert.cents, 0.0f);

    beginTest("notes follow a moved reference");
    const auto a432 = pitch::fromFrequency(432, 432);
    expectEquals(a432.name, juce::String("A"));
    expectEquals(a432.octave, 4);
    expectWithinAbsoluteError(a432.cents, 0.0f, 0.01f);
    // 440 Hz is 31.8 cents above a 432 Hz A.
    const auto sharp = pitch::fromFrequency(440, 432);
    expectEquals(sharp.name, juce::String("A"));
    expectWithinAbsoluteError(sharp.cents, 31.77f, 0.05f);
    // At baroque pitch it is the next semitone up.
    const auto baroque = pitch::fromFrequency(440, 415);
    expectEquals(baroque.name, "A" + kSharp);
    expectEquals(baroque.octave, 4);
    expectWithinAbsoluteError(baroque.cents, 1.27f, 0.05f);
    // Octaves keep their ratio: the low E of a guitar tuned to 432.
    const auto lowE = pitch::fromFrequency(80.91f, 432);
    expectEquals(lowE.name, juce::String("E"));
    expectEquals(lowE.octave, 2);
    expectWithinAbsoluteError(lowE.cents, 0.0f, 0.2f);

    beginTest("a reference outside the range is held to it");
    expectEquals(pitch::clampReferenceHz(0), pitch::kReferenceMinHz);
    expectEquals(pitch::clampReferenceHz(1000), pitch::kReferenceMaxHz);
    expectWithinAbsoluteError(pitch::fromFrequency(440, 0).cents, pitch::fromFrequency(440, 415).cents, 0.0f);
  }
};
TunerReferenceMathTests tunerReferenceMathTests;

// The mocks a tuner screen needs, without a window: nothing here paints or
// takes OS focus.
struct TunerRig {
  struct NoShell : Shell {
    void setExtraContentHeight(int, int) override {}
  };

  explicit TunerRig(juce::UnitTest& test)
      : fixtures(Fixtures::load(fixturesDir().getChildFile("scenarios.json"))), scenario(fixtures.find("main-stereo")) {
    if (scenario == nullptr) {
      test.expect(false, "main-stereo scenario missing");
      return;
    }
    backend = std::make_unique<MockBackend>(scenario->data);
    session = std::make_unique<MockSession>(scenario->data, fixtures.root);
    services = std::make_unique<Services>(*backend, *session, shell, prefs, /*updateNotice=*/false);
  }

  // A tuner as PluginRoot opens it, over whatever the prefs hold now.
  std::unique_ptr<TunerView> open() {
    auto view = std::make_unique<TunerView>(*services);
    view->setSize(1200, 600);
    return view;
  }

  static juce::Button* button(TunerView& view, const juce::String& name) {
    for (auto* child : view.getChildren())
      if (child->isVisible() && child->getName() == name) return dynamic_cast<juce::Button*>(child);
    return nullptr;
  }
  static juce::Button* lower(TunerView& view) { return button(view, "Lower tuning reference"); }
  static juce::Button* raise(TunerView& view) { return button(view, "Raise tuning reference"); }
  static juce::Button* reset(TunerView& view) { return button(view, "Reset tuning reference to 440 hertz"); }
  static bool press(TunerView& view, int keyCode) { return view.keyPressed(juce::KeyPress(keyCode)); }
  static juce::String spokenHelp(TunerView& view) { return view.createAccessibilityHandler()->getHelp(); }
  juce::String stored() const { return prefs.get(TunerView::kReferencePref, "(none)"); }

  Fixtures fixtures;
  const Scenario* scenario;
  NoShell shell;
  UiPrefs prefs;
  std::unique_ptr<MockBackend> backend;
  std::unique_ptr<MockSession> session;
  std::unique_ptr<Services> services;
};

struct TunerReferenceFeedTests : juce::UnitTest {
  TunerReferenceFeedTests() : juce::UnitTest("Tuner reference feed", "ui") {}

  void runTest() override {
    TunerRig rig(*this);
    if (rig.scenario == nullptr) return;
    rig.backend->setTuner(reading(440));
    UiClock clock;

    beginTest("a feed reads against the reference it was given");
    TunerFeed feed(*rig.backend, clock, 432);
    expectEquals(feed.referenceHz(), 432);
    expect(feed.state().hasSignal);
    expectEquals(feed.state().note, juce::String("A"));
    expect(feed.state().cents > 0, "440 Hz is sharp of a 432 Hz A");

    beginTest("a new reference re-reads the note at once");
    int changes = 0;
    feed.onChange = [&] { ++changes; };
    feed.setReferenceHz(415);
    expectEquals(changes, 1);
    expectEquals(feed.state().note, "A" + kSharp);
    expectWithinAbsoluteError(feed.state().cents, 1.27f, 0.05f);
    expectWithinAbsoluteError(feed.state().frequency, 440.0f, 0.001f);

    beginTest("the same reference again changes nothing");
    feed.setReferenceHz(415);
    expectEquals(changes, 1);

    beginTest("a reference outside the range is held to it");
    feed.setReferenceHz(9999);
    expectEquals(feed.referenceHz(), pitch::kReferenceMaxHz);
    expectEquals(feed.state().note, "G" + kSharp);
    TunerFeed low(*rig.backend, clock, -5);
    expectEquals(low.referenceHz(), pitch::kReferenceMinHz);

    beginTest("the default feed is concert pitch");
    TunerFeed plain(*rig.backend, clock);
    expectEquals(plain.referenceHz(), pitch::kReferenceDefaultHz);
    expectEquals(plain.state().note, juce::String("A"));
    expectWithinAbsoluteError(plain.state().cents, 0.0f, 0.01f);
  }
};
TunerReferenceFeedTests tunerReferenceFeedTests;

struct TunerReferenceViewTests : juce::UnitTest {
  TunerReferenceViewTests() : juce::UnitTest("Tuner reference controls", "ui") {}

  void runTest() override {
    using KP = juce::KeyPress;
    const juce::String plainHelp = "Play one note. Enter or R repeats the reading. Escape closes the tuner.";

    {
      TunerRig rig(*this);
      if (rig.scenario == nullptr) return;
      rig.backend->setTuner(reading(440));

      beginTest("the stock tuner shows and takes nothing new");
      auto tuner = rig.open();
      expectEquals(tuner->referenceHz(), 440);
      expect(TunerRig::lower(*tuner) == nullptr && TunerRig::raise(*tuner) == nullptr);
      expect(TunerRig::reset(*tuner) == nullptr);
      expect(!TunerRig::press(*tuner, KP::upKey), "Up stays the host's");
      expect(!TunerRig::press(*tuner, KP::downKey), "Down stays the host's");
      expect(!TunerRig::press(*tuner, KP::deleteKey));
      expectEquals(tuner->referenceHz(), 440);
      expectEquals(rig.stored(), juce::String("(none)"));
      expectEquals(tuner->accessibleReading(), juce::String("A 4, 440.0 hertz, in tune"));
      expectEquals(TunerRig::spokenHelp(*tuner), plainHelp);
      expect(TunerRig::press(*tuner, KP::returnKey), "Enter still repeats the reading");

      beginTest("a damaged stored value is concert pitch, and left alone");
      for (const char* bad : {"banana", "432.5", "9000", "-440", ""}) {
        rig.prefs.set(TunerView::kReferencePref, bad);
        expectEquals(tuner->referenceHz(), 440, juce::String("live: ") + bad);
        auto reopened = rig.open();
        expectEquals(reopened->referenceHz(), 440, juce::String("reopened: ") + bad);
        expect(TunerRig::reset(*reopened) == nullptr);
        expectEquals(rig.stored(), juce::String(bad));
      }
    }

    {
      TunerRig rig(*this);
      if (rig.scenario == nullptr) return;
      rig.backend->setTuner(reading(432));
      rig.prefs.set(TunerView::kReferencePref, "432");

      beginTest("a moved reference shows without Advanced Tools, with its reset only");
      auto tuner = rig.open();
      expectEquals(tuner->referenceHz(), 432);
      expect(TunerRig::lower(*tuner) == nullptr && TunerRig::raise(*tuner) == nullptr);
      auto* resetButton = TunerRig::reset(*tuner);
      expect(resetButton != nullptr, "no reset for a moved reference");
      if (resetButton == nullptr) return;
      expect(tuner->getLocalBounds().contains(resetButton->getBounds()) && !resetButton->getBounds().isEmpty());
      expectEquals(tuner->accessibleReading(), juce::String("A 4, 432.0 hertz, in tune, tuning reference 432 hertz"));
      expect(TunerRig::spokenHelp(*tuner).contains("Delete resets the tuning reference."));
      expect(!TunerRig::spokenHelp(*tuner).contains("Up and Down"));
      expect(!TunerRig::press(*tuner, KP::upKey), "no stepping without Advanced Tools");
      expectEquals(tuner->referenceHz(), 432);

      beginTest("no signal still names a moved reference");
      rig.backend->setTuner(juce::var());
      {
        auto silent = rig.open();
        expectEquals(silent->accessibleReading(), juce::String("No signal. Play one note. Tuning reference 432 hertz."));
      }

      beginTest("its reset returns the stock tuner");
      resetButton->onClick();
      expectEquals(tuner->referenceHz(), 440);
      expectEquals(rig.stored(), juce::String("(none)"));
      expect(TunerRig::reset(*tuner) == nullptr);
      expect(tuner->accessibleReading().contains("432.0 hertz, 32 cents flat, tune up"), tuner->accessibleReading());
      expect(!tuner->accessibleReading().contains("reference"));
      expectEquals(TunerRig::spokenHelp(*tuner), plainHelp);

      beginTest("Delete resets from the keyboard too");
      rig.prefs.set(TunerView::kReferencePref, "445");
      expectEquals(tuner->referenceHz(), 445);
      expect(TunerRig::press(*tuner, KP::deleteKey));
      expectEquals(tuner->referenceHz(), 440);
      expectEquals(rig.stored(), juce::String("(none)"));
      expect(!TunerRig::press(*tuner, KP::backspaceKey), "nothing left to reset");
    }

    {
      TunerRig rig(*this);
      if (rig.scenario == nullptr) return;
      rig.backend->setTuner(reading(440));
      rig.prefs.setBool(UiPrefs::kAdvancedTools, true);

      beginTest("Advanced Tools adds the lower / raise pair at concert pitch");
      auto tuner = rig.open();
      auto* lowerButton = TunerRig::lower(*tuner);
      auto* raiseButton = TunerRig::raise(*tuner);
      expect(lowerButton != nullptr && raiseButton != nullptr, "no reference buttons with Advanced Tools on");
      if (lowerButton == nullptr || raiseButton == nullptr) return;
      expect(lowerButton->isEnabled() && raiseButton->isEnabled());
      expect(TunerRig::reset(*tuner) == nullptr, "nothing to reset at 440");
      expect(lowerButton->getRight() < raiseButton->getX(), "the label sits between the pair");
      expect(TunerRig::spokenHelp(*tuner).contains("Up and Down move the tuning reference."));
      expectEquals(tuner->accessibleReading(), juce::String("A 4, 440.0 hertz, in tune"));

      beginTest("a step is one hertz, saved at once");
      raiseButton->onClick();
      expectEquals(tuner->referenceHz(), 441);
      expectEquals(rig.stored(), juce::String("441"));
      expect(TunerRig::reset(*tuner) != nullptr);
      expect(TunerRig::press(*tuner, KP::upKey));
      expectEquals(rig.stored(), juce::String("442"));
      expect(TunerRig::press(*tuner, KP::downKey));
      lowerButton->onClick();
      expectEquals(tuner->referenceHz(), 440);
      expectEquals(rig.stored(), juce::String("(none)"));
      expect(!TunerRig::press(*tuner, KP(KP::upKey, juce::ModifierKeys::commandModifier, 0)), "a modified arrow is not ours");
      expectEquals(tuner->referenceHz(), 440);

      beginTest("the reading follows the reference with the pitch held");
      for (int i = 0; i < 8; ++i) TunerRig::press(*tuner, KP::downKey);
      expectEquals(tuner->referenceHz(), 432);
      expect(tuner->accessibleReading().contains("440.0 hertz, 32 cents sharp, tune down, tuning reference 432 hertz"),
             tuner->accessibleReading());

      beginTest("the range ends at 415 and 466");
      rig.prefs.set(TunerView::kReferencePref, "415");
      expectEquals(tuner->referenceHz(), 415);
      expect(!lowerButton->isEnabled() && raiseButton->isEnabled());
      expect(TunerRig::press(*tuner, KP::downKey), "Down at the bottom is still the tuner's");
      expectEquals(tuner->referenceHz(), 415);
      expectEquals(rig.stored(), juce::String("415"));
      rig.prefs.set(TunerView::kReferencePref, "466");
      expect(lowerButton->isEnabled() && !raiseButton->isEnabled());
      expect(TunerRig::press(*tuner, KP::upKey));
      expectEquals(tuner->referenceHz(), 466);

      beginTest("a reopened tuner keeps the reference");
      tuner.reset();
      tuner = rig.open();
      expectEquals(tuner->referenceHz(), 466);

      beginTest("turning Advanced Tools off keeps a moved reference in view");
      rig.prefs.setBool(UiPrefs::kAdvancedTools, false);
      expect(TunerRig::lower(*tuner) == nullptr && TunerRig::raise(*tuner) == nullptr);
      expect(TunerRig::reset(*tuner) != nullptr);
      expectEquals(tuner->referenceHz(), 466);
      rig.prefs.setBool(UiPrefs::kAdvancedTools, true);
      expect(TunerRig::lower(*tuner) != nullptr && TunerRig::raise(*tuner) != nullptr);
    }
  }
};
TunerReferenceViewTests tunerReferenceViewTests;

}  // namespace

}  // namespace t3k::ui::testbed
