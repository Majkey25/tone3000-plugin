#pragma once
#include <juce_core/juce_core.h>
#include "ChainOversampler.h"

// Only the storage location is substituted in this isolated insert test.
struct TONE3000Processor {
  static juce::File getSettingsFile() {
    return juce::File::getCurrentWorkingDirectory().getParentDirectory().getChildFile("profile/settings");
  }
};
