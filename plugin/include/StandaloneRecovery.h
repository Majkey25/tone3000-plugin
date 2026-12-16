// A rolling copy of the desktop standalone's unsaved rig settings. The
// standalone holder retains sole ownership of the regular startup state.
#pragma once

#include <atomic>
#include <memory>

#include "../ui/services/RigRecovery.h"
#include "../ui/services/UiPrefs.h"

class TONE3000Processor;

class StandaloneRecovery final : public t3k::ui::RigRecovery,
                                 private t3k::ui::UiPrefs::Listener,
                                 private juce::Timer {
public:
  // An explicit root keeps tests out of the user's application data.
  StandaloneRecovery(TONE3000Processor& owner, t3k::ui::UiPrefs& prefs, juce::File root = {});
  ~StandaloneRecovery() override;

  juce::Result prepareRestore(juce::String& savedAt) override;
  juce::Result confirmRestore() override;
  void cancelRestore() override { pending_ = {}; }
  bool lastWriteFailed() const override { return writeFailed_.load(); }

  // Message thread. No writes on enable, during restore or without edits.
  void checkpoint();
  bool writing() const { return writer_ && writer_->getNumJobs() != 0; }

private:
  void timerCallback() override { checkpoint(); }
  void prefChanged(const juce::String& key) override;
  void sync();
  void observe(bool baseline);

  TONE3000Processor& owner_;
  t3k::ui::UiPrefs& prefs_;
  const juce::File file_;
  juce::ValueTree observed_, pending_;
  juce::uint32 revision_ = 0;
  std::atomic<bool> writeFailed_{false};
  std::atomic<unsigned> generation_{0};
  std::unique_ptr<juce::ThreadPool> writer_;
};
