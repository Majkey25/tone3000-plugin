#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <optional>
#include <vector>

/**
 * MIDI CC / note → target mapping engine with Learn (and direct CC
 * assignment for typed-in numbers), plus program-change preset switching.
 *
 * Lives in the processor, not the device layer, so the same map, learn flow
 * and settings UI work identically in the standalone app (enabled MIDI inputs
 * are merged into processBlock's MidiBuffer by JUCE's standalone player) and
 * in hosts (the DAW hands us the buffer). The map serializes with plugin
 * state (getStateInformation), so it travels with DAW sessions.
 *
 * Targets come in five kinds:
 *   - APVTS parameters ("gateThreshold").
 *   - Positional block controls ("block1Power" = the first tone block in the
 *     Left lane, "rightBlock1Power" = the first in the Right lane; stereo
 *     only). Positional addressing is deliberate: block ids are ephemeral
 *     (tone swaps, preset loads), but "my second stomp bypasses block 2" is
 *     a pedalboard fact that should survive all of that. Input, Mix and
 *     Output use the same positions, e.g. "rightBlock2Mix".
 *   - Stereo mode ("stereoEnabled"): chain state, not a parameter, so it
 *     gets the same virtual-target treatment as block powers.
 *   - Preset steps ("presetPrevious" / "presetNext"): fire-per-press
 *     triggers that walk the preset list, for footswitches programmed with
 *     CC / note buttons instead of program changes.
 *   - Tuner ("tuner"): opens / closes the tuner screen. The screen is the
 *     editor's, so this does nothing while the editor is closed.
 *
 * Model: one source per target (mapping identity == targetId); one physical
 * control may drive any number of targets. A global channel filter (omni by
 * default) gates everything, program changes included. Behavior is derived
 * from the pairing instead of configured:
 *   - CC on a continuous parameter → absolute (value/127 → normalized),
 *     optionally with an output range, direction and soft takeover.
 *   - CC on any toggle/trigger target (boolean parameter, block power,
 *     stereo mode, preset step) → fires once per press. Press detection
 *     (see applyEvent): value ≥ 64 fires; a value < 64 also fires unless it
 *     follows a ≥ 64 value from the same control (a momentary switch's
 *     release). Covers momentary pedals (127 then 0), latching values, and
 *     footswitches that only ever send low values; a plain ≥ 64 gate would
 *     drop that last kind entirely.
 *   - Note-on on any target → toggle (continuous flips 0 ↔ 1).
 *   - Program change n → onProgramChange(n), no mapping needed (the
 *     processor loads the nth preset in list order). Only raw-MIDI formats
 *     deliver PC here (Standalone, AU, LV2, CLAP): VST3 strips PC from the
 *     event stream, so there it arrives through the processor's host
 *     program API (setCurrentProgram) instead, same list-order load.
 *
 * Threading: the audio thread applies mappings under a SpinLock try-lock
 * (skipping one buffer on the rare contended edit) and never mutates the map.
 * Parameter writes go through setValueNotifyingHost, the standard MIDI-learn
 * path, which hosts accept from the processing callback. Continuous block
 * messages accumulate in the mapping and a message-thread timer drains
 * them at most once per frame. AsyncUpdater handles learn captures, program
 * changes, preset steps, and block-power / stereo toggles (chain edits take
 * the chain lock and are undoable, so they must never run on the audio
 * thread). Pending toggles are parity-coalesced (XOR per block, a flip
 * counter for stereo, a signed step sum for presets), so two stomps before
 * the async hop still net out to the right state.
 */
class MidiMapper : private juce::AsyncUpdater, private juce::Timer {
public:
  explicit MidiMapper(juce::AudioProcessorValueTreeState& parameters);
  ~MidiMapper() override;

  // Audio thread.
  void processMidi(const juce::MidiBuffer& midi);

  // Message thread (the UI's calls).
  /** Continuous CC mappings include minimum, maximum, reverse and pickup. */
  juce::var getState() const;
  /** Global channel filter: 0 = omni, 1-16 = that channel only. */
  void setChannelFilter(int channel);
  /** Arm learn for a target: the next CC / note-on (passing the channel
      filter) wins and replaces any existing mapping for that target. Arming
      a second target re-targets the same armed listen. */
  void startLearn(const juce::String& targetId);
  void cancelLearn();
  bool removeMapping(const juce::String& targetId);
  /** Assign a CC number to a target directly, the typed alternative to
      learn. Replaces any existing mapping for the target and supersedes a
      learn armed for it. Rejects unknown targets and numbers outside
      0-127. */
  bool setCcMapping(const juce::String& targetId, int ccNumber);
  /** Edit a continuous CC assignment. Bounds are normalized, minimum < maximum. */
  bool setCcOptions(const juce::String& targetId, float minimum, float maximum,
                    bool reverse, bool pickup);
  /** Invalidate pending expression edits and re-arm soft takeover when a
      new chain snapshot replaces the current rig. Safe under the chain lock. */
  void resetTakeover() noexcept { generation.fetch_add(1); }
  /** Check inside the chain lock when applying onBlockParam. A host restore
      can invalidate a pending edit while the message thread waits for it. */
  bool isBlockEditCurrent() const noexcept { return deliveryGeneration == generation.load(); }

  // Plugin state.
  juce::ValueTree toValueTree() const;
  /** Replaces the whole map (an invalid/missing tree clears it; a project
      without mappings must not inherit the previous session's). Unknown
      target ids are dropped. Safe off the message thread. */
  void restoreFromValueTree(const juce::ValueTree& tree);

  // Message-thread hooks (set once by the owning processor / editor).
  /** Fired after any change to the map, channel filter or learn state. The
      editor forwards it to the UI (Backend::Listener::midiMapChanged) so the
      settings page refreshes without polling. */
  std::function<void()> onChanged;
  /** Program change n arrived (post channel filter). */
  std::function<void(int program)> onProgramChange;
  /** A mapped block-power control fired for the given chain position
      (rightLane = the Right lane's Nth tone block, stereo mode only). */
  std::function<void(int blockIndex, bool rightLane)> onBlockPowerToggle;
  /** Same position and lane as power, parameter = inputGain, mix or outputGain.
      Read returns nullopt for a missing slot or a disabled right lane. */
  std::function<std::optional<float>(int, bool, const char*)> readBlockParam;
  std::function<void(int, bool, const char*, float)> onBlockParam;
  /** A mapped stereo-mode control fired (net of parity coalescing). */
  std::function<void()> onStereoToggle;
  /** Mapped preset prev/next controls fired; delta is the net step count
      (+1 per next press, -1 per previous, coalesced like the toggles). */
  std::function<void(int delta)> onPresetStep;
  /** A mapped tuner control fired (net of parity coalescing). Set by the
      editor, which owns the tuner screen. */
  std::function<void()> onTunerToggle;

private:
  enum class Source : int { cc = 0, note = 1 };
  enum class Kind { parameter, blockPower, blockParam, stereoMode, presetStep, tuner };

  /** Virtual target id for the chain's stereo on/off (chain state, not an
      APVTS parameter; the UI catalog uses the same id). */
  static constexpr const char* kStereoTarget = "stereoEnabled";
  /** Virtual target ids for preset stepping (the UI catalog uses the same
      ids). Triggers, not toggles: each press walks the preset list. */
  static constexpr const char* kPresetPrevTarget = "presetPrevious";
  static constexpr const char* kPresetNextTarget = "presetNext";
  /** Virtual target id for the tuner screen (the UI catalog uses the same id). */
  static constexpr const char* kTunerTarget = "tuner";

  struct BlockTarget {
    int index = -1;
    bool right = false;
    const char* param = nullptr;  // nullptr for power
  };
  static BlockTarget blockTargetFor(const juce::String& targetId);

  // Retain the path of a fast pedal sweep as well as its final value.
  // A move across the pickup point and back between ticks still counts.
  struct Sweep {
    int low = 127, high = 0, last = -1;
    void add(int value) noexcept;
  };

  struct CcOptions {
    float minimum = 0.0f, maximum = 1.0f;
    bool reverse = false, pickup = false;
    bool valid() const noexcept { return minimum >= 0 && minimum < maximum && maximum <= 1; }
    float valueFor(int cc) const noexcept;
  };

  struct Takeover {
    int previous = -1;
    float lastTarget = -1;
    bool active = false;
    bool accepts(const CcOptions&, Sweep, float current) noexcept;
  };

  struct Mapping {
    juce::String targetId;
    Kind kind = Kind::parameter;
    juce::RangedAudioParameter* param = nullptr;  // Kind::parameter only
    BlockTarget block;
    int presetDelta = 0;                          // Kind::presetStep only: +1 / -1
    Source source = Source::cc;
    int number = 0;       // CC number or note number
    bool toggle = false;
    // Audio-thread scratch for CC press detection (see applyEvent): the last
    // controller value seen for this mapping, -1 before the first event.
    int lastCcValue = -1;
    CcOptions options;
    Takeover takeover;
    Sweep pending;  // block CCs or parity of note-on events
    juce::uint32 generation = 0;
  };

  static Source sourceFromString(const juce::String& s) {
    return s == "note" ? Source::note : Source::cc;
  }
  static const char* sourceToString(Source s) { return s == Source::note ? "note" : "cc"; }

  bool isValidTarget(const juce::String& targetId) const {
    return blockTargetFor(targetId).index >= 0 || targetId == kStereoTarget ||
           targetId == kPresetPrevTarget || targetId == kPresetNextTarget ||
           targetId == kTunerTarget || parameters.getParameter(targetId) != nullptr;
  }

  Mapping makeMapping(const juce::String& targetId, Source source, int number) const;
  void replaceMapping(Mapping mapping);  // caller holds mapLock
  void applyEvent(Mapping& mapping, const juce::MidiMessage& msg);
  void timerCallback() override;

  /** Message thread: commit a pending
      learn capture, deliver program changes and block toggles, and fire
      onChanged when the map/learn state actually moved. */
  void handleAsyncUpdate() override;

  /** Mark the map/learn state dirty and schedule the async notification. */
  void notifyChanged();

  juce::AudioProcessorValueTreeState& parameters;

  mutable juce::SpinLock mapLock;
  std::vector<Mapping> mappings;
  std::atomic<juce::uint32> generation{1};
  juce::uint32 deliveryGeneration = 0;  // message thread only
  std::atomic<bool> blockPending{false};

  std::atomic<int> channelFilter{0};  // 0 = omni

  // Learn handshake. The audio thread disarms on first capture and records
  // the source into the atomics; handleAsyncUpdate turns them into a mapping.
  // mapLock also protects learnTargetId against off-thread state restore.
  std::atomic<bool> learnArmed{false};
  std::atomic<int> capturedSource{0};
  std::atomic<int> capturedNumber{-1};  // -1 = nothing captured
  juce::String learnTargetId;

  // Audio → message thread deliveries (see class comment).
  std::atomic<int> pendingProgram{-1};  // last PC wins
  // XOR-coalesced block-power toggles, bit = block position, one mask per lane.
  std::atomic<juce::uint64> pendingBlockToggles{0};
  std::atomic<juce::uint64> pendingRightBlockToggles{0};
  std::atomic<int> pendingStereoToggles{0};  // flip count; parity applies
  std::atomic<int> pendingTunerToggles{0};   // flip count; parity applies
  std::atomic<int> pendingPresetSteps{0};    // signed sum of ±1 steps
  std::atomic<bool> mapDirty{false};                 // gate for onChanged

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiMapper)
};
