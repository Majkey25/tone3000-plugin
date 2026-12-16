#include "PerformanceSection.h"

#include <cmath>

#include "core/Help.h"
#include "widgets/AccessibleGroup.h"

namespace t3k::ui {

namespace {
using State = PerformanceMeasurement::State;
constexpr auto kMeasureLabel = "Measure for 10 seconds";

juce::String percent(double proportion) { return juce::String(proportion * 100, 1) + "%"; }

const char* osFamily() {
#if JUCE_WINDOWS
  return "Windows";
#elif JUCE_IOS
  return "iOS";
#elif JUCE_MAC
  return "macOS";
#elif JUCE_ANDROID
  return "Android";
#elif JUCE_LINUX
  return "Linux";
#else
  return "Unknown OS";
#endif
}

// Neither field in this report should ever accept arbitrary free text,
// even on a custom build. VERSION may include a stage such as -beta.2.
juce::String releaseVersion(const juce::String& version) {
  const auto number = version.upToFirstOccurrenceOf("-", false, false);
  const auto parts = juce::StringArray::fromTokens(number, ".", {});
  const auto digits = [](const juce::String& s) {
    return s.isNotEmpty() && s.length() <= 5 && s.containsOnly("0123456789");
  };
  if (parts.size() != 3 || !digits(parts[0]) || !digits(parts[1]) || !digits(parts[2]))
    return "unknown version";
  const auto stage = juce::StringArray::fromTokens(version.fromFirstOccurrenceOf("-", false, false), ".", {});
  if ((stage.size() == 1 || (stage.size() == 2 && digits(stage[1]))) &&
      (stage[0] == "alpha" || stage[0] == "beta" || stage[0] == "rc"))
    return version;
  return number;
}

const char* formatName(const juce::String& format) {
  for (const auto* name : {"Standalone", "VST3", "AU", "AUv3", "AAX", "LV2", "CLAP"})
    if (format == name) return name;
  return "Unknown format";
}

bool validSetup(const PerformanceMeasurement::Snapshot& s) {
  return std::isfinite(s.sampleRate) && s.sampleRate > 0 && s.bufferSize > 0;
}
}  // namespace

void PerformanceMeasurement::start(const Snapshot& snapshot) {
  *this = {};
  initial_ = last_ = snapshot;
  columns.fill(-1);
  if (snapshot.offline) state = State::offline;
  else if (!validSetup(snapshot) || snapshot.overruns < 0) state = State::unavailable;
  else state = State::running;
}

void PerformanceMeasurement::sample(const Snapshot& snapshot, juce::uint32 elapsedMs) {
  if (state != State::running) return;
  // Don't mix different audio setups, a reset counter, offline renders or
  // readings from either side of a long pause in the UI clock.
  if (snapshot.offline || !juce::exactlyEqual(snapshot.sampleRate, initial_.sampleRate) ||
      snapshot.bufferSize != initial_.bufferSize || snapshot.overruns < last_.overruns ||
      snapshot.lastCallbackMs < last_.lastCallbackMs || elapsedMs - previousMs_ > 1000) {
    state = snapshot.offline ? State::offline : State::interrupted;
    return;
  }
  previousMs_ = elapsedMs;
  // The meter holds its last value while a host suspends processing.
  // Count each observed callback timestamp at most once.
  const auto load = snapshot.load;
  if (snapshot.lastCallbackMs > last_.lastCallbackMs && std::isfinite(load) && load >= 0 && load <= 1) {
    ++readings;
    latest = load;
    sum_ += load;
    peak = juce::jmax(peak, load);
    auto& column = columns[juce::jmin(elapsedMs, kDurationMs - 1) / kColumnMs];
    column = juce::jmax(column, load);
  }
  last_ = snapshot;
  if (elapsedMs >= kDurationMs) state = State::complete;
}

RichText PerformanceMeasurement::summary(const juce::String& version) const {
  const auto& s = initial_;
  RichText text{TextRun::strong("TONE3000 " + releaseVersion(version) + " / " + osFamily() + " / " +
                               formatName(s.format)), paragraphBreak()};
  if (validSetup(s)) {
    const auto budget = juce::String(1000.0 * s.bufferSize / s.sampleRate, 2);
    text.push_back(TextRun::plain(juce::String(s.sampleRate, 0) + " Hz / Nominal buffer " +
                                  juce::String(s.bufferSize) + " samples (" + budget + " ms)"));
  } else {
    text.push_back(TextRun::plain("Audio settings unavailable"));
  }
  text.push_back(paragraphBreak());
  if (state == State::complete && readings > 0) {
    text.push_back(TextRun::plain("Smoothed load over " + juce::String(previousMs_ / 1000.0, 1) +
                                  " s / " + juce::String(readings) + " readings"));
    text.push_back(paragraphBreak());
    text.push_back(TextRun::plain("Mean " + percent(sum_ / readings) + " / Sampled peak " + percent(peak) +
                                  " / Min. headroom " + percent(1 - peak)));
    text.push_back(paragraphBreak());
    text.push_back(TextRun::plain("Blocks over budget " + juce::String(last_.overruns - s.overruns)));
  } else {
    text.push_back(TextRun::plain("Real-time load unavailable"));
  }
  return text;
}

juce::String PerformanceMeasurement::advice() const {
  if (state == State::offline) return "Offline render detected. Measure during real-time playback.";
  if (state == State::interrupted) return "Audio settings changed or sampling paused. Measure again.";
  if (state == State::unavailable) return "Open an audio device or start playback, then measure again.";
  if (readings == 0) return "No fresh audio readings. Start playback and measure again.";
  const auto where = initial_.format == "Standalone" ? "System Settings" : "your host";
  return juce::String(last_.overruns > initial_.overruns ? "Some blocks ran long. Try" : "If audio breaks up, try") +
         " a larger buffer in " + where + ". It adds latency.";
}

PerformanceSection::History::History(const PerformanceMeasurement& measurement) : measurement_(measurement) {
  setInterceptsMouseClicks(false, false);
}

std::unique_ptr<juce::AccessibilityHandler> PerformanceSection::History::createAccessibilityHandler() {
  return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText);
}

void PerformanceSection::History::update(juce::uint32 elapsedMs) {
  // Sample on every UI tick, but update text and paint at just 5 Hz.
  const auto column = juce::jmin(elapsedMs, PerformanceMeasurement::kDurationMs - 1) /
                      PerformanceMeasurement::kColumnMs;
  if (elapsedMs > 0 && elapsedMs < PerformanceMeasurement::kDurationMs && column == column_) return;
  column_ = column;
  juce::String status = juce::String(elapsedMs / 1000.0, 1) + " s";
  if (measurement_.readings > 0)
    status << "   /   Last " << percent(measurement_.latest) << "   /   Peak " << percent(measurement_.peak)
           << "   /   Min. headroom " << percent(1 - measurement_.peak);
  else
    status << "   /   Waiting for audio";
  setTitle(status);
  repaint();
}

void PerformanceSection::History::paint(juce::Graphics& g) {
  auto area = getLocalBounds();
  g.setColour(theme::kWhite);
  g.setFont(Fonts::sans(form::kSmallPx));
  g.drawText(getTitle(), area.removeFromTop(20), juce::Justification::centredLeft);
  area.removeFromTop(6);
  g.setColour(theme::kSurface);
  g.fillRect(area);
  const auto width = static_cast<float>(area.getWidth()) / static_cast<float>(measurement_.columns.size());
  for (juce::uint32 i = 0; i <= column_; ++i) {
    const auto value = measurement_.columns[i];
    if (value < 0) continue;
    const auto height = juce::jmax(1.0f, static_cast<float>(value * area.getHeight()));
    g.setColour(theme::kLinkBlue);
    g.fillRect(static_cast<float>(i) * width, static_cast<float>(area.getBottom()) - height,
               juce::jmax(1.0f, width - 1), height);
  }
}

PerformanceSection::PerformanceSection(Services& services)
    : FormStack(8),
      services_(services),
      help_("Play a typical passage. Load is the share of each audio block used by this instance, "
            "smoothed and capped at 100%. The summary excludes logs and names."),
      measure_(kMeasureLabel, FormButton::outlined()),
      copy_("Copy Summary", FormButton::cta()),
      measureBox_(measure_, static_cast<float>(measure_.preferredHeight())),
      copyBox_(copy_, static_cast<float>(copy_.preferredHeight())),
      history_(measurement_),
      preview_(juce::String(), form::kBodyPx, theme::kWhite) {
  a11y::makeGroup(*this, heading_.text());
  add(heading_);
  add(help_);
  add(measureBox_, 8);
  add(history_);
  add(advice_);
  report_.add(previewTitle_);
  report_.add(preview_);
  report_.add(copyBox_, 8);
  add(report_, 8);
  measure_.onClick = [this] {
    if (measurement_.state == State::running) {
      measurement_ = {};
    } else {
      measurement_.start(services_.backend.performanceSnapshot());
      startedMs_ = juce::Time::getMillisecondCounter();
    }
    sync();
  };
  copy_.onClick = [this] {
    if (!report_.isVisible()) return;
    services_.backend.copyToClipboard(preview_.plainText());
    services_.toast.show("Summary copied");
  };
  sync();
}

PerformanceSection::~PerformanceSection() { services_.clock.removeListener(this); }

void PerformanceSection::visibilityChanged() {
  if (isVisible() || measurement_.state == State::idle) return;
  measurement_ = {};
  sync();
}

void PerformanceSection::tick() {
  if (!isShowing()) {
    measurement_ = {};
    sync();
    return;
  }
  const auto elapsed = juce::Time::getMillisecondCounter() - startedMs_;
  measurement_.sample(services_.backend.performanceSnapshot(), elapsed);
  if (measurement_.state == State::running) history_.update(elapsed);
  else sync();
}

void PerformanceSection::sync() {
  const auto state = measurement_.state;
  const bool running = state == State::running;
  const bool ready = !running && state != State::idle;
  const bool showHistory = running || (state == State::complete && measurement_.readings > 0);
  const bool showReport = ready && state != State::interrupted;
  if (running) services_.clock.addListener(this);
  else services_.clock.removeListener(this);
  measure_.setLabel(running ? "Cancel measurement" : kMeasureLabel);
  measure_.setButtonText(measure_.getName());
  if (showHistory) history_.update(running ? 0 : PerformanceMeasurement::kDurationMs);
  setShown(history_, showHistory);
  if (ready) advice_.setText(measurement_.advice());
  if (showReport) preview_.setText(measurement_.summary(services_.updates.localVersion()));
  setShown(advice_, ready);
  setShown(report_, showReport);
  if (ready) help::announce(advice_.plainText() + (showReport ? " Support summary ready." : ""));
}

}  // namespace t3k::ui
