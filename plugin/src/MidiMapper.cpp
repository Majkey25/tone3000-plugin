#include "MidiMapper.h"

#include <algorithm>

MidiMapper::MidiMapper(juce::AudioProcessorValueTreeState& params) : parameters(params) {}

MidiMapper::~MidiMapper() {
  cancelPendingUpdate();
}

MidiMapper::BlockTarget MidiMapper::blockTargetFor(const juce::String& targetId) {
  const bool right = targetId.startsWith("rightBlock");
  const bool pedal = targetId.endsWith("Pedal");
  const int prefixLength = right ? 10 : 5;  // "rightBlock" / "block"
  if ((!right && !targetId.startsWith("block")) || (!pedal && !targetId.endsWith("Power")))
    return {};
  const auto middle = targetId.substring(prefixLength, targetId.length() - 5);
  if (middle.isEmpty() || middle.length() > 2 || !middle.containsOnly("0123456789"))
    return {};
  const int position = middle.getIntValue();  // 1-based in the id
  if (position < 1 || position > kPositionsPerLane)
    return {};
  return {position - 1, right, pedal};
}

//==============================================================================
// Audio thread

void MidiMapper::processMidi(const juce::MidiBuffer& midi) {
  if (midi.isEmpty())
    return;

  const juce::SpinLock::ScopedTryLockType tryLock(mapLock);
  if (!tryLock.isLocked())
    return;  // rare contended edit: drop one buffer of MIDI, never block audio

  const auto learning = learnMode != LearnMode::off;
  for (const auto metadata : midi) {
    if (metadata.numBytes != 2 && metadata.numBytes != 3)
      continue;  // program changes, CCs and notes all fit inline
    const auto msg = metadata.getMessage();
    if (channelFilter != 0 && msg.getChannel() != channelFilter)
      continue;

    // Program changes switch presets: always live, no mapping needed.
    if (!learning && msg.isProgramChange()) {
      if (pendingProgram.load() >= 0)
        pendingScene.store(-1);  // a newer program supersedes the earlier pedal press
      pendingProgram.store(msg.getProgramChangeNumber());
      triggerAsyncUpdate();
      continue;
    }

    if (metadata.numBytes != 3 || (!msg.isController() && !msg.isNoteOn()))
      continue;
    const auto source = msg.isController() ? Source::cc : Source::note;
    const int number = msg.isController() ? msg.getControllerNumber() : msg.getNoteNumber();
    if (!juce::isPositiveAndBelow(number, 128))
      continue;

    bool rising = true;
    if (msg.isController()) {
      auto& held = heldCcChannels[static_cast<size_t>(number)];
      const auto mask = 1u << (msg.getChannel() - 1);
      const bool down = msg.getControllerValue() >= 64;
      rising = down && (held & mask) == 0;
      held = down ? held | mask : held & ~mask;
    }

    // Capture the first event and drive nothing. Still track releases in
    // this buffer so learning a pedal never consumes the next actual press.
    if (learning) {
      if (capturedNumber < 0 && (learnMode != LearnMode::ccOnly || msg.isController())) {
        learnMode = LearnMode::off;
        capturedSource = source;
        capturedNumber = number;
        triggerAsyncUpdate();
      }
      continue;
    }
    for (auto& mapping : mappings)
      if (mapping.source == source && mapping.number == number)
        applyEvent(mapping, msg, rising);
  }
}

std::span<const MidiMapper::PitchPedalMove> MidiMapper::takePitchPedalMoves() noexcept {
  const juce::SpinLock::ScopedTryLockType tryLock(mapLock);
  if (!tryLock.isLocked())
    return {};  // keep pending moves for the next render
  const std::span<const PitchPedalMove> moves{pedalMoves.data(), pedalMoveCount};
  // Map edits only remove pending moves. Once the count is zero the span
  // stays untouched until the audio thread next calls processMidi.
  pedalMoveCount = 0;
  return moves;
}

void MidiMapper::discardPendingPedals(const std::function<bool(const PitchPedalMove&)>& matches) {
  const juce::SpinLock::ScopedLockType lock(mapLock);
  auto* first = pedalMoves.data();
  pedalMoveCount = static_cast<size_t>(std::remove_if(first, first + pedalMoveCount, matches) - first);
}

void MidiMapper::discardPedalMove(int blockIndex, bool rightLane) noexcept {
  auto* end = pedalMoves.data() + pedalMoveCount;
  auto* prior = std::find_if(pedalMoves.data(), end, [&](const PitchPedalMove& move) {
    return move.blockIndex == blockIndex && move.rightLane == rightLane;
  });
  if (prior != end) {
    std::move(prior + 1, end, prior);
    --pedalMoveCount;
  }
}

void MidiMapper::applyEvent(Mapping& mapping, const juce::MidiMessage& msg, bool rising) {
  const auto normalizedCc = [&] {
    return static_cast<float>(juce::jmin(127, msg.getControllerValue())) / 127.0f;
  };
  if (mapping.toggle && msg.isController()) {
    // Note-ons always fire. For CCs, detect a *press*: any value ≥ 64, or a
    // value < 64 that doesn't follow a ≥ 64 one from this control. A
    // momentary switch (127 then 0) still fires once per stomp (the 0 is
    // its release), while footswitches programmed to send only low values (a
    // common programmable-pedal setup) fire on every message instead of
    // being silently dropped by a plain ≥ 64 gate.
    const int value = msg.getControllerValue();
    const bool press = value >= 64 || mapping.lastCcValue < 64;
    mapping.lastCcValue = value;
    if (!press)
      return;
  }
  switch (mapping.kind) {
    case Kind::blockPedal: {
      // Keep just the final move per position in arrival order. Both lanes
      // can address the same shared block, so the latest of those must win.
      discardPedalMove(mapping.blockIndex, mapping.rightBlock);
      pedalMoves[pedalMoveCount++] = {mapping.blockIndex, mapping.rightBlock, normalizedCc()};
      return;
    }
    case Kind::recorderStart:
    case Kind::recorderSave:
        if (rising && (pendingRecorder.count == 0 ||
                       (pendingRecorder.count == 1 && pendingRecorder.actions[0] != mapping.kind))) {
          pendingRecorder.actions[pendingRecorder.count++] = mapping.kind;
          triggerAsyncUpdate();
        }
        return;
    case Kind::scene:
      pendingScene.store(mapping.sceneIndex);
      triggerAsyncUpdate();
      return;
    case Kind::blockPower:
      // Block enable is a locked, undoable chain edit, so hop to the message
      // thread. XOR keeps rapid double-stomps parity-correct if they land
      // before the async update runs.
      (mapping.rightBlock ? pendingRightBlockToggles : pendingBlockToggles)
          .fetch_xor(juce::uint64(1) << mapping.blockIndex);
      triggerAsyncUpdate();
      return;
    case Kind::stereoMode:
      // Same deferral as block powers; a flip counter's parity is the XOR
      // equivalent for a single toggle.
      pendingStereoToggles.fetch_add(1);
      triggerAsyncUpdate();
      return;
    case Kind::tuner:
      pendingTunerToggles.fetch_add(1);
      triggerAsyncUpdate();
      return;
    case Kind::presetStep:
      // Preset loads are heavyweight message-thread work; the signed sum
      // nets rapid prev/next stomps to the right landing spot.
      pendingPresetSteps.fetch_add(mapping.presetDelta);
      triggerAsyncUpdate();
      return;
    case Kind::parameter: {
      auto& param = *mapping.param;
      param.setValueNotifyingHost(mapping.toggle ? (param.getValue() < 0.5f ? 1.0f : 0.0f) : normalizedCc());
      return;
    }
  }
}

//==============================================================================
// Message thread

juce::var MidiMapper::getState() const {
  auto* obj = new juce::DynamicObject();
  juce::var state(obj);

  juce::Array<juce::var> list;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    obj->setProperty("channel", channelFilter);
    obj->setProperty("learnTargetId", learnMode != LearnMode::off ? learnTargetId : juce::String());
    for (const auto& mapping : mappings) {
      auto* m = new juce::DynamicObject();
      m->setProperty("targetId", mapping.targetId);
      m->setProperty("source", sourceToString(mapping.source));
      m->setProperty("number", mapping.number);
      list.add(juce::var(m));
    }
  }
  obj->setProperty("mappings", list);
  return state;
}

void MidiMapper::setChannelFilter(int channel) {
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    channel = juce::jlimit(0, 16, channel);
    if (channel != channelFilter) {
      channelFilter = channel;
      heldCcChannels.fill(0);
    }
  }
  notifyChanged();
}

void MidiMapper::startLearn(const juce::String& targetId) {
  if (!isValidTarget(targetId))
    return;
  const auto mode = blockTargetFor(targetId).pedal ? LearnMode::ccOnly : LearnMode::any;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    capturedNumber = -1;
    learnTargetId = targetId;
    learnMode = mode;
  }
  notifyChanged();
}

void MidiMapper::clearLearn() {
  learnMode = LearnMode::off;
  capturedNumber = -1;
  learnTargetId.clear();
}

void MidiMapper::cancelLearn() {
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    clearLearn();
  }
  notifyChanged();
}

bool MidiMapper::eraseMappingAndPendingMoves(const juce::String& targetId) {
  if (std::erase_if(mappings, [&](const Mapping& m) { return m.targetId == targetId; }) == 0)
    return false;
  if (const auto block = blockTargetFor(targetId); block.pedal)
    discardPedalMove(block.index, block.right);
  return true;
}

bool MidiMapper::removeMapping(const juce::String& targetId) {
  bool removed = false;
  bool cancelled = false;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    removed = eraseMappingAndPendingMoves(targetId);
    if (learnTargetId == targetId && targetId.isNotEmpty()) {
      clearLearn();
      cancelled = true;
    }
  }
  if (removed || cancelled)
    notifyChanged();
  return removed;
}

bool MidiMapper::setCcMapping(const juce::String& targetId, int ccNumber) {
  if (!isValidTarget(targetId) || ccNumber < 0 || ccNumber > 127)
    return false;
  auto mapping = makeMapping(targetId, Source::cc, ccNumber);
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    eraseMappingAndPendingMoves(targetId);
    mappings.push_back(std::move(mapping));
    // Typing supersedes a listen or a pending capture for this target only.
    if (learnTargetId == targetId)
      clearLearn();
  }
  notifyChanged();
  return true;
}

MidiMapper::Mapping MidiMapper::makeMapping(const juce::String& targetId, Source source,
                                            int number) const {
  const auto block = blockTargetFor(targetId);
  const int presetDelta = targetId == kPresetNextTarget   ? 1
                          : targetId == kPresetPrevTarget ? -1
                                                          : 0;
  const int scene = sceneIndexFor(targetId);
  const Kind kind = scene >= 0                        ? Kind::scene
                    : presetDelta != 0                  ? Kind::presetStep
                    : targetId == kStereoTarget        ? Kind::stereoMode
                    : targetId == kTunerTarget         ? Kind::tuner
                    : targetId == kRecorderStartTarget ? Kind::recorderStart
                    : targetId == kRecorderSaveTarget  ? Kind::recorderSave
                    : block.pedal                      ? Kind::blockPedal
                    : block.index >= 0                 ? Kind::blockPower
                                                       : Kind::parameter;
  auto* param = kind == Kind::parameter ? parameters.getParameter(targetId) : nullptr;
  jassert(kind != Kind::parameter || param != nullptr);  // callers validate the id first
  const bool toggle = (kind != Kind::parameter && kind != Kind::blockPedal) || source == Source::note ||
                      (param != nullptr && param->isBoolean());
  return {targetId, kind, param, block.index, block.right, presetDelta, scene, source, number, toggle};
}

void MidiMapper::notifyChanged() {
  mapDirty.store(true);
  triggerAsyncUpdate();
}

void MidiMapper::setRecorderCallbacks(std::function<void()> start, std::function<void()> save) {
  onRecorderStart = std::move(start);
  onRecorderSave = std::move(save);
  const juce::SpinLock::ScopedLockType lock(mapLock);
  pendingRecorder = {};
}

void MidiMapper::handleAsyncUpdate() {
  // 1. Commit a pending learn capture.
  RecorderCommands recorder;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    if (capturedNumber >= 0) {
      auto mapping = makeMapping(learnTargetId, capturedSource, capturedNumber);
      eraseMappingAndPendingMoves(learnTargetId);
      mappings.push_back(std::move(mapping));
      clearLearn();
      mapDirty.store(true);
    }
    std::swap(recorder, pendingRecorder);
  }

  // 2. Deliver deferred performance events outside the map lock.
  for (int i = 0; i < recorder.count; ++i) {
    const auto& action =
        recorder.actions[i] == Kind::recorderStart ? onRecorderStart : onRecorderSave;
    if (action)
      action();
  }

  // 2. Take each preset and its scene together. Loading a preset can take
  // longer than a MIDI buffer. A second pedal pressed during that load
  // must leave its scene for the next dispatch.
  int program, scene, steps;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    program = pendingProgram.exchange(-1);
    scene = pendingScene.exchange(-1);
    steps = pendingPresetSteps.exchange(0);
  }
  const bool inSet = program >= 0 && onLiveProgram && onLiveProgram(program, scene);
  const bool programAccepted = program < 0 || (!inSet && onProgramChange && onProgramChange(program));
  if (program >= 0 && programAccepted && onLiveStep) onLiveStep(0, -1);
  if (inSet) steps = 0;

  auto toggles = pendingBlockToggles.exchange(0);
  for (int index = 0; toggles != 0; ++index, toggles >>= 1)
    if ((toggles & 1) != 0 && onBlockPowerToggle)
      onBlockPowerToggle(index, false);

  auto rightToggles = pendingRightBlockToggles.exchange(0);
  for (int index = 0; rightToggles != 0; ++index, rightToggles >>= 1)
    if ((rightToggles & 1) != 0 && onBlockPowerToggle)
      onBlockPowerToggle(index, true);

  if (pendingStereoToggles.exchange(0) % 2 != 0 && onStereoToggle)
    onStereoToggle();

  if (pendingTunerToggles.exchange(0) % 2 != 0 && onTunerToggle)
    onTunerToggle();

  const int destinationScene = programAccepted && pendingProgram.load() < 0 ? scene : -1;
  const bool handled = onLiveStep && (steps != 0 || (program < 0 && destinationScene >= 0)) &&
                       onLiveStep(steps, destinationScene);
  if (!handled) {
    if (steps != 0 && onPresetStep) onPresetStep(steps);
    if (destinationScene >= 0 && onSceneRecall) onSceneRecall(destinationScene);
  }

  // 3. Tell the UI, but only when the map/learn state actually moved;
  //    performance events alone shouldn't cause settings re-pulls.
  if (mapDirty.exchange(false) && onChanged)
    onChanged();
}

//==============================================================================
// Plugin state

juce::ValueTree MidiMapper::toValueTree() const {
  juce::ValueTree tree("MidiMappings");

  const juce::SpinLock::ScopedLockType lock(mapLock);
  tree.setProperty("channel", channelFilter, nullptr);
  for (const auto& mapping : mappings) {
    juce::ValueTree child("Mapping");
    child.setProperty("targetId", mapping.targetId, nullptr);
    child.setProperty("source", sourceToString(mapping.source), nullptr);
    child.setProperty("number", mapping.number, nullptr);
    tree.appendChild(child, nullptr);
  }
  return tree;
}

void MidiMapper::restoreFromValueTree(const juce::ValueTree& tree) {
  std::vector<Mapping> restored;
  int channel = 0;

  if (tree.hasType("MidiMappings")) {
    channel = juce::jlimit(0, 16, static_cast<int>(tree.getProperty("channel", 0)));
    for (const auto& child : tree) {
      if (!child.hasType("Mapping"))
        continue;
      const auto targetId = child.getProperty("targetId").toString();
      if (!isValidTarget(targetId, child.getProperty("source").toString() == "note" ? Source::note : Source::cc))
        continue;  // unknown/renamed target in an old project: drop it
      const auto source = child.getProperty("source").toString();
      const auto number = child.getProperty("number");
      if ((source != "cc" && source != "note") || !number.isInt() ||
          !juce::isPositiveAndBelow(static_cast<int>(number), 128))
        continue;
      if (std::any_of(restored.begin(), restored.end(),
                      [&](const Mapping& m) { return m.targetId == targetId; }))
        continue;  // one source per target, as in the settings UI
      restored.push_back(makeMapping(targetId, source == "note" ? Source::note : Source::cc,
                                     static_cast<int>(number)));
    }
  }

  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    channelFilter = channel;
    heldCcChannels.fill(0);
    pendingRecorder = {};
    clearLearn();
    pedalMoveCount = 0;
    mappings = std::move(restored);
    pendingProgram.store(-1);
    pendingPresetSteps.store(0);
    pendingScene.store(-1);
    pendingBlockToggles.store(0);
    pendingRightBlockToggles.store(0);
    pendingStereoToggles.store(0);
  }
  notifyChanged();
}
