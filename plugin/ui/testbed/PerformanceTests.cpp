// UiTestbed --selftest. Advance a fake audio clock without recording audio,
// opening the sound device or touching the system clipboard.
#include <limits>

#include "Drive.h"
#include "MockBackend.h"
#include "MockSession.h"
#include "views/settings/PerformanceSection.h"
#include "views/settings/SettingsScreen.h"

namespace t3k::ui::testbed {

namespace {
using Snapshot = Backend::PerformanceSnapshot;
using State = PerformanceMeasurement::State;

Snapshot active() {
  Snapshot s;
  s.sampleRate = 48000;
  s.bufferSize = 128;
  s.format = "VST3";
  s.load = 0.9;
  s.lastCallbackMs = 123456789;
  s.overruns = 11;
  return s;
}

struct PerformanceTests : juce::UnitTest {
  PerformanceTests() : juce::UnitTest("Performance and support summary", "ui") {}

  void runTest() override {
    beginTest("only fresh readings count, and the overrun count starts at the button press");
    PerformanceMeasurement m;
    auto s = active();
    m.start(s);
    m.sample(s, 30);
    expectEquals(m.readings, 0);
    ++s.lastCallbackMs;
    s.load = 0.25;
    m.sample(s, 60);
    ++s.lastCallbackMs;
    s.load = 0.75;
    s.overruns += 3;
    m.sample(s, 120);
    for (juce::uint32 ms = 1000; ms <= 10000; ms += 1000) m.sample(s, ms);
    expect(m.state == State::complete);
    expectEquals(m.readings, 2);
    expectWithinAbsoluteError(m.columns[0], 0.75, 0.0001);
    expect(m.columns[1] < 0);
    const auto text = plainText(m.summary("0.0.14-beta.2"));
    expect(text.startsWith("TONE3000 0.0.14-beta.2 / "));
    expect(text.contains("VST3") && text.contains("48000 Hz") && text.contains("128 samples (2.67 ms)"));
    expect(text.contains("Mean 50.0% / Sampled peak 75.0% / Min. headroom 25.0%"));
    expect(text.endsWith("Blocks over budget 3"));
    expect(!text.contains("123456789"));
    expect(m.advice().contains("larger buffer"));

    beginTest("zero and full scale are valid readings at opposite ends of the graph");
    s.format = "Standalone";
    m.start(s);
    s.load = 0;
    ++s.lastCallbackMs;
    m.sample(s, 1);
    for (juce::uint32 ms = 1000; ms < 10000; ms += 1000) m.sample(s, ms);
    s.load = 1;
    ++s.lastCallbackMs;
    m.sample(s, 10000);
    expectWithinAbsoluteError(m.columns.front(), 0.0, 0.0001);
    expectWithinAbsoluteError(m.columns.back(), 1.0, 0.0001);
    expect(plainText(m.summary("1.2.3")).contains("Sampled peak 100.0% / Min. headroom 0.0%"));
    expect(m.advice().contains("System Settings"));

    beginTest("no new callbacks or invalid loads do not imply zero load or full headroom");
    m.start(s);
    for (double invalid : {-0.1, 1.1, std::numeric_limits<double>::quiet_NaN()}) {
      s.load = invalid;
      ++s.lastCallbackMs;
      m.sample(s, 100);
    }
    for (juce::uint32 ms = 1000; ms <= 10000; ms += 1000) m.sample(s, ms);
    expect(m.state == State::complete && m.readings == 0);
    expect(plainText(m.summary("1.2.3")).endsWith("Real-time load unavailable"));

    beginTest("offline, reconfigured and interrupted measurements never publish partial load");
    m.start({});
    expect(m.state == State::unavailable);
    const auto interrupted = [&](auto change, State expected = State::interrupted, juce::uint32 ms = 200) {
      s = active();
      m.start(s);
      ++s.lastCallbackMs;
      m.sample(s, 100);
      change(s);
      m.sample(s, ms);
      expect(m.state == expected);
      expect(!plainText(m.summary("1.2.3")).contains("%"));
    };
    interrupted([](Snapshot& next) { next.bufferSize *= 2; });
    interrupted([](Snapshot& next) { next.sampleRate = 44100; });
    interrupted([](Snapshot& next) { next.overruns = 0; });
    interrupted([](Snapshot& next) { --next.lastCallbackMs; });
    interrupted([](Snapshot& next) { next.offline = true; }, State::offline);
    interrupted([](Snapshot&) {}, State::interrupted, 1500);

    beginTest("unrecognised format, private build suffix and paths stay out of the preview");
    s = active();
    s.format = "Standalone\n/home/private";
    m.start(s);
    const auto filtered = plainText(m.summary("1.2.3-private@example.org"));
    expect(filtered.startsWith("TONE3000 1.2.3 / ") && filtered.contains("Unknown format"));
    expect(!filtered.contains("private") && !filtered.contains("@"));
    expect(plainText(m.summary("/private/1.2.3")).startsWith("TONE3000 unknown version"));

    beginTest("settings start hidden and idle. Only Copy Summary copies the exact frozen preview");
    struct LocalBackend : MockBackend {
      LocalBackend() : MockBackend(juce::var{}) {}
      PerformanceSnapshot performanceSnapshot() override {
        ++reads;
        return snapshot;
      }
      void copyToClipboard(const juce::String& textToCopy) override { copied = textToCopy; }
      PerformanceSnapshot snapshot = active();
      juce::String copied;
      int reads = 0;
    } backend;
    struct NoShell : Shell {
      void setExtraContentHeight(int, int) override {}
    } shell;
    MockSession session({}, {});
    UiPrefs prefs;
    Services services(backend, session, shell, prefs, false);
    SettingsScreen screen(services, SettingsScreen::Tab::plugin);
    screen.setSize(1024, 578);
    screen.setVisible(true);
    const auto measure = [&] { return drive::buttonNamed(screen, "Measure for 10 seconds"); };
    const auto copy = [&] { return drive::buttonNamed(screen, "Copy Summary"); };
    expect(measure() == nullptr && copy() == nullptr);
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    expect(measure() != nullptr && copy() == nullptr && backend.reads == 0);
    if (measure() == nullptr) return;
    measure()->onClick();
    expect(drive::buttonNamed(screen, "Cancel measurement") != nullptr && copy() == nullptr);
    prefs.setBool(UiPrefs::kAdvancedTools, false);
    prefs.setBool(UiPrefs::kAdvancedTools, true);
    expect(measure() != nullptr && copy() == nullptr && backend.copied.isEmpty());
    if (measure() == nullptr) return;
    backend.snapshot.offline = true;
    measure()->onClick();
    auto* preview = drive::find(screen, [](juce::Component& c) {
      return c.getTitle().startsWith("TONE3000 ") && c.getTitle().contains("128 samples");
    });
    expect(preview != nullptr && copy() != nullptr && backend.copied.isEmpty());
    if (preview == nullptr || copy() == nullptr) return;
    screen.scrollToHeading("Performance");
    const auto previewBounds = screen.getLocalArea(preview, preview->getLocalBounds());
    const auto copyBounds = screen.getLocalArea(copy(), copy()->getLocalBounds());
    expect(!previewBounds.isEmpty() && screen.getLocalBounds().contains(previewBounds));
    expect(!copyBounds.isEmpty() && screen.getLocalBounds().contains(copyBounds));
    expect(previewBounds.getBottom() <= copyBounds.getY());
    backend.snapshot.bufferSize = 256;
    copy()->onClick();
    expectEquals(backend.copied, preview->getTitle());
    expectEquals(backend.reads, 2);
  }
};

PerformanceTests performanceTests;
}  // namespace

}  // namespace t3k::ui::testbed
