// Opt-in diagnostics. Collect only existing meter readings on the UI clock
// and freeze the exact text that Copy Summary will put on the clipboard.
#pragma once

#include <array>

#include "services/Services.h"
#include "widgets/form/FormRows.h"

namespace t3k::ui {

// Each column holds the highest smoothed load observed in that interval.
// A negative value means no fresh reading, distinct from a measured zero.
struct PerformanceMeasurement {
  using Snapshot = Backend::PerformanceSnapshot;
  static constexpr juce::uint32 kDurationMs = 10000, kColumnMs = 200;
  enum class State { idle, running, complete, offline, unavailable, interrupted };

  void start(const Snapshot& snapshot);
  void sample(const Snapshot& snapshot, juce::uint32 elapsedMs);
  RichText summary(const juce::String& version) const;
  juce::String advice() const;

  State state = State::idle;
  std::array<double, kDurationMs / kColumnMs> columns{};
  double latest = 0, peak = 0;
  int readings = 0;

private:
  Snapshot initial_, last_;
  double sum_ = 0;
  juce::uint32 previousMs_ = 0;
};

class PerformanceSection : public FormStack, private UiClock::Listener {
public:
  explicit PerformanceSection(Services& services);
  ~PerformanceSection() override;

private:
  class History : public FormItem {
  public:
    explicit History(const PerformanceMeasurement& measurement);
    float heightFor(float) const override { return 64; }
    void update(juce::uint32 elapsedMs);
    void paint(juce::Graphics& g) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  private:
    const PerformanceMeasurement& measurement_;
    juce::uint32 column_ = 0;
  };

  void tick() override;
  void visibilityChanged() override;
  void sync();

  Services& services_;
  PerformanceMeasurement measurement_;
  juce::uint32 startedMs_ = 0;
  FormLabel heading_{"Performance"};
  Paragraph help_;
  FormButton measure_, copy_;
  FormBox measureBox_, copyBox_;
  History history_;
  Paragraph advice_;
  FormStack report_{8};
  FormLabel previewTitle_{"Support summary preview"};
  Paragraph preview_;
};

}  // namespace t3k::ui
