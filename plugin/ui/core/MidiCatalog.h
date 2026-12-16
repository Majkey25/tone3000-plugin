// Display catalog for the MIDI mapping UI (port of midiCatalog.ts): which
// targets are mappable and how to present them. The native engine accepts
// any APVTS parameter id (or block control id); this list is the UI's curation
// (setup-domain params like calibration stay out; they describe the rig, not
// something you perform with).
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

#include "model/MidiMapState.h"

namespace t3k::ui::midi {

// Drives the behaviour display: continuous knobs are absolute via CC,
// toggles flip on/off, triggers fire an action once per press.
enum class TargetKind { continuous, toggle, trigger };

struct MappableTarget {
  // APVTS parameter id, positional block control ("block1Power"), or a
  // virtual action id ("presetNext").
  juce::String id;
  juce::String name;
  // Section subtitle, mirroring the faceplate's layout.
  juce::String group;
  TargetKind kind;
  // Zero-based slot along the signal path, including any shared head and
  // tail. A negative slot is a global control.
  int blockIndex = -1;
  bool right = false;
};

// Mirrors the native positional target limit. The picker only offers slots
// with a tone on the corresponding signal path.
inline constexpr int kBlockPositions = 64;

const std::vector<MappableTarget>& mappableTargets();
const MappableTarget* targetById(const juce::String& id);

// 60 → "C4" (scientific pitch, middle C = C4).
juce::String noteName(int note);
// "CC 64" / "Note C2": the mapping row's source column.
juce::String sourceLabel(const MidiMapping& mapping);
// How the pairing behaves, mirroring the native derivation: trigger targets
// fire per press, toggle targets (and any note source) flip on/off,
// everything else tracks the CC value absolutely.
juce::String behaviorLabel(const MidiMapping& mapping);

}  // namespace t3k::ui::midi
