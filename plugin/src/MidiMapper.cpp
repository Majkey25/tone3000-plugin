#include "MidiMapper.h"

#include <algorithm>
#include <cmath>
#include <utility>

MidiMapper::MidiMapper(juce::AudioProcessorValueTreeState& params) : parameters(params) {}

MidiMapper::~MidiMapper() {
  stopTimer();
  cancelPendingUpdate();
}

MidiMapper::BlockTarget MidiMapper::blockTargetFor(const juce::String& targetId) {
  const bool right = targetId.startsWith("rightBlock");
  const int prefixLength = right ? 10 : 5;  // "rightBlock" / "block"
  if (!right && !targetId.startsWith("block"))
    return {};
  const auto rest = targetId.substring(prefixLength);
  const auto digits = rest.initialSectionContainingOnly("0123456789");
  if (digits.isEmpty() || digits.length() > 2 || digits.startsWithChar('0'))
    return {};
  const int position = digits.getIntValue();  // 1-based in the id
  if (position < 1 || position > 64)
    return {};
  const auto suffix = rest.substring(digits.length());
  if (suffix == "Power") return {position - 1, right, nullptr};
  if (suffix == "Input") return {position - 1, right, "inputGain"};
  if (suffix == "Mix") return {position - 1, right, "mix"};
  if (suffix == "Output") return {position - 1, right, "outputGain"};
  return {};
}

void MidiMapper::Sweep::add(int value) noexcept {
  low = std::min(low, value);
  high = std::max(high, value);
  last = value;
}

float MidiMapper::CcOptions::valueFor(int cc) const noexcept {
  const auto position = static_cast<float>(reverse ? 127 - cc : cc) / 127.0f;
  return juce::jmap(position, minimum, maximum);
}

bool MidiMapper::Takeover::accepts(const CcOptions& options, Sweep sweep, float current) noexcept {
  if (!options.pickup)
    return true;

  // An external edit (host automation, mouse, another shared-path control)
  // releases the latch. A stale position cannot count towards a new crossing.
  if (std::abs(current - lastTarget) > 1.0e-6f) {
    active = false;
    previous = -1;
    lastTarget = current;
  }
  if (!active) {
    const auto position = juce::jlimit(0.0f, 1.0f, (current - options.minimum) /
                                                      (options.maximum - options.minimum));
    const float wanted = (options.reverse ? 1.0f - position : position) * 127.0f;
    const int last = sweep.last;
    if (previous >= 0)
      sweep.add(previous);
    previous = last;
    // Either nearest MIDI step at a tie is close enough. A target outside
    // the range can still be picked up at the nearer physical end stop.
    active = sweep.low - 0.5f <= wanted && wanted <= sweep.high + 0.5f;
  }
  return active;
}

//==============================================================================
// Audio thread

void MidiMapper::processMidi(const juce::MidiBuffer& midi) {
  if (midi.isEmpty())
    return;

  const juce::SpinLock::ScopedTryLockType tryLock(mapLock);
  if (!tryLock.isLocked())
    return;  // rare contended edit: drop one buffer of MIDI, never block audio
  const int channel = channelFilter.load(std::memory_order_relaxed);

  if (learnArmed.load(std::memory_order_relaxed)) {
    // Learn mode: capture the first eligible event and drive nothing. The
    // control being wiggled may already be mapped elsewhere, and jerking that
    // target mid-learn would be hostile.
    for (const auto metadata : midi) {
      if (metadata.numBytes > 3) continue;  // don't construct heap-backed SysEx
      const auto msg = metadata.getMessage();
      if (channel != 0 && msg.getChannel() != channel)
        continue;
      if (!msg.isController() && !msg.isNoteOn())
        continue;
      if (!learnArmed.exchange(false))
        break;  // another callback captured first
      capturedSource.store(static_cast<int>(msg.isController() ? Source::cc : Source::note));
      capturedNumber.store(msg.isController() ? msg.getControllerNumber() : msg.getNoteNumber());
      triggerAsyncUpdate();
      break;
    }
    return;
  }

  for (const auto metadata : midi) {
    if (metadata.numBytes > 3) continue;
    const auto msg = metadata.getMessage();
    if (channel != 0 && msg.getChannel() != channel)
      continue;

    // Program changes switch presets: always live, no mapping needed.
    if (msg.isProgramChange()) {
      pendingProgram.store(msg.getProgramChangeNumber());
      triggerAsyncUpdate();
      continue;
    }

    if (!msg.isController() && !msg.isNoteOn())
      continue;
    const auto source = msg.isController() ? Source::cc : Source::note;
    const int number = msg.isController() ? msg.getControllerNumber() : msg.getNoteNumber();
    for (auto& mapping : mappings)
      if (mapping.source == source && mapping.number == number)
        applyEvent(mapping, msg);
  }
}

void MidiMapper::applyEvent(Mapping& mapping, const juce::MidiMessage& msg) {
  if (mapping.kind == Kind::blockParam || !mapping.toggle) {
    const auto currentGeneration = generation.load();
    if (mapping.generation != currentGeneration) {
      mapping.generation = currentGeneration;
      mapping.takeover = {};
      mapping.pending = {};
    }

    if (mapping.kind == Kind::blockParam) {
      // No chain access or message posting in the continuous MIDI path.
      if (mapping.toggle)
        mapping.pending.last = mapping.pending.last < 0 ? 1 : -1;
      else
        mapping.pending.add(msg.getControllerValue());
      blockPending.store(true);
      return;
    }

    auto& param = *mapping.param;
    Sweep sweep;
    sweep.add(msg.getControllerValue());
    if (mapping.takeover.accepts(mapping.options, sweep, param.getValue())) {
      param.setValueNotifyingHost(mapping.options.valueFor(sweep.last));
      mapping.takeover.lastTarget = param.getValue();  // includes parameter snapping
    }
    return;
  }

  if (mapping.toggle) {
    // Note-ons always fire. For CCs, detect a *press*: any value ≥ 64, or a
    // value < 64 that doesn't follow a ≥ 64 one from this control. A
    // momentary switch (127 then 0) still fires once per stomp (the 0 is
    // its release), while footswitches programmed to send only low values (a
    // common programmable-pedal setup) fire on every message instead of
    // being silently dropped by a plain ≥ 64 gate.
    if (msg.isController()) {
      const int value = msg.getControllerValue();
      const bool press = value >= 64 || mapping.lastCcValue < 64;
      mapping.lastCcValue = value;
      if (!press)
        return;
    }
    switch (mapping.kind) {
      case Kind::blockPower:
        // Block enable is a locked, undoable chain edit, so hop to the message
        // thread. XOR keeps rapid double-stomps parity-correct if they land
        // before the async update runs.
        (mapping.block.right ? pendingRightBlockToggles : pendingBlockToggles)
            .fetch_xor(juce::uint64(1) << mapping.block.index);
        triggerAsyncUpdate();
        return;
      case Kind::blockParam:
        jassertfalse;  // handled above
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
        param.setValueNotifyingHost(param.getValue() < 0.5f ? 1.0f : 0.0f);
        return;
      }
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
    obj->setProperty("channel", channelFilter.load());
    obj->setProperty("learnTargetId", learnArmed.load() ? learnTargetId : juce::String());
    for (const auto& mapping : mappings) {
      auto* m = new juce::DynamicObject();
      m->setProperty("targetId", mapping.targetId);
      m->setProperty("source", sourceToString(mapping.source));
      m->setProperty("number", mapping.number);
      if (!mapping.toggle) {
        m->setProperty("minimum", mapping.options.minimum);
        m->setProperty("maximum", mapping.options.maximum);
        m->setProperty("reverse", mapping.options.reverse);
        m->setProperty("pickup", mapping.options.pickup);
      }
      list.add(juce::var(m));
    }
  }
  obj->setProperty("mappings", list);
  return state;
}

void MidiMapper::setChannelFilter(int channel) {
  channel = juce::jlimit(0, 16, channel);
  if (channelFilter.exchange(channel) != channel)
    resetTakeover();
  notifyChanged();
}

void MidiMapper::startLearn(const juce::String& targetId) {
  if (!isValidTarget(targetId))
    return;
  const juce::SpinLock::ScopedLockType lock(mapLock);
  capturedNumber.store(-1);
  learnTargetId = targetId;
  learnArmed.store(true);
  notifyChanged();
}

void MidiMapper::cancelLearn() {
  const juce::SpinLock::ScopedLockType lock(mapLock);
  learnArmed.store(false);
  capturedNumber.store(-1);
  learnTargetId.clear();
  notifyChanged();
}

bool MidiMapper::removeMapping(const juce::String& targetId) {
  bool removed = false;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    const auto before = mappings.size();
    std::erase_if(mappings, [&](const Mapping& m) { return m.targetId == targetId; });
    removed = mappings.size() != before;
  }
  if (removed)
    notifyChanged();
  return removed;
}

bool MidiMapper::setCcMapping(const juce::String& targetId, int ccNumber) {
  if (!isValidTarget(targetId) || ccNumber < 0 || ccNumber > 127)
    return false;
  auto mapping = makeMapping(targetId, Source::cc, ccNumber);
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    replaceMapping(std::move(mapping));
    // Typing supersedes a listen on the same target, including a capture
    // already waiting for its async commit.
    if (learnTargetId == targetId) {
      learnArmed.store(false);
      capturedNumber.store(-1);
      learnTargetId.clear();
    }
  }
  notifyChanged();
  return true;
}

bool MidiMapper::setCcOptions(const juce::String& targetId, float minimum, float maximum,
                              bool reverse, bool pickup) {
  const CcOptions options{minimum, maximum, reverse, pickup};
  if (!options.valid())
    return false;
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    auto it = std::find_if(mappings.begin(), mappings.end(),
                           [&](const Mapping& m) { return m.targetId == targetId; });
    if (it == mappings.end() || it->toggle)
      return false;
    it->options = options;
    it->takeover = {};
    it->pending = {};
  }
  notifyChanged();
  return true;
}

void MidiMapper::replaceMapping(Mapping mapping) {
  for (auto& previous : mappings) {
    if (previous.targetId != mapping.targetId)
      continue;
    if (!mapping.toggle)
      mapping.options = previous.options;
    previous = std::move(mapping);
    return;
  }
  mappings.push_back(std::move(mapping));
}

MidiMapper::Mapping MidiMapper::makeMapping(const juce::String& targetId, Source source,
                                            int number) const {
  const auto block = blockTargetFor(targetId);
  const int presetDelta = targetId == kPresetNextTarget   ? 1
                          : targetId == kPresetPrevTarget ? -1
                                                          : 0;
  const Kind kind = presetDelta != 0          ? Kind::presetStep
                    : targetId == kStereoTarget ? Kind::stereoMode
                    : targetId == kTunerTarget  ? Kind::tuner
                    : block.param != nullptr    ? Kind::blockParam
                    : block.index >= 0          ? Kind::blockPower
                                                : Kind::parameter;
  auto* param = kind == Kind::parameter ? parameters.getParameter(targetId) : nullptr;
  jassert(kind != Kind::parameter || param != nullptr);  // callers validate the id first
  const bool toggle = (kind != Kind::parameter && kind != Kind::blockParam) || source == Source::note ||
                      (param != nullptr && param->isBoolean());
  return {targetId, kind, param, block, presetDelta, source, number, toggle, -1, {}, {}, {}, 0};
}

void MidiMapper::notifyChanged() {
  mapDirty.store(true);
  triggerAsyncUpdate();
}

void MidiMapper::handleAsyncUpdate() {
  // 1. Commit a pending learn capture.
  if (capturedNumber.load() >= 0) {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    const int number = capturedNumber.exchange(-1);
    if (number >= 0 && learnTargetId.isNotEmpty()) {
      replaceMapping(makeMapping(learnTargetId, static_cast<Source>(capturedSource.load()), number));
      learnTargetId.clear();
      mapDirty.store(true);
    }
  }

  // 2. Deliver deferred performance events (presets, block powers).
  const int program = pendingProgram.exchange(-1);
  if (program >= 0 && onProgramChange)
    onProgramChange(program);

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

  if (const int steps = pendingPresetSteps.exchange(0); steps != 0 && onPresetStep)
    onPresetStep(steps);

  // 3. Tell the UI, but only when the map/learn state actually moved;
  //    performance events alone shouldn't cause settings re-pulls.
  if (mapDirty.exchange(false)) {
    bool needsTimer = false;
    {
      const juce::SpinLock::ScopedLockType lock(mapLock);
      needsTimer = std::any_of(mappings.begin(), mappings.end(),
                               [](const Mapping& m) { return m.kind == Kind::blockParam; });
    }
    if (needsTimer && !isTimerRunning())
      startTimerHz(60);
    else if (!needsTimer)
      stopTimer();
    if (onChanged)
      onChanged();
  }
}

void MidiMapper::timerCallback() {
  if (!blockPending.exchange(false) || !readBlockParam || !onBlockParam)
    return;

  // Never take a chain lock while holding mapLock. Each assignment yields
  // at most one edit per tick, independent of the controller's send rate.
  std::vector<std::pair<size_t, Mapping>> changes;
  changes.reserve(12);
  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    for (size_t i = 0; i < mappings.size(); ++i) {
      auto& mapping = mappings[i];
      if (mapping.pending.last >= 0) {
        changes.emplace_back(i, mapping);
        mapping.pending = {};
      }
    }
  }
  for (auto& [index, mapping] : changes) {
    if (mapping.generation != generation.load())
      continue;
    const auto& block = mapping.block;
    const auto current = readBlockParam(block.index, block.right, block.param);
    auto& takeover = mapping.takeover;
    if (!current) {
      takeover = {};
    } else if (mapping.toggle || takeover.accepts(mapping.options, mapping.pending, *current)) {
      const auto value = mapping.toggle ? (*current < 0.5f ? 1.0f : 0.0f)
                                        : mapping.options.valueFor(mapping.pending.last);
      if (value != *current && mapping.generation == generation.load()) {
        const juce::ScopedValueSetter<juce::uint32> edit(deliveryGeneration, mapping.generation);
        onBlockParam(block.index, block.right, block.param, value);
      }
      takeover.lastTarget = value;
    }
    if (mapping.options.pickup) {
      const juce::SpinLock::ScopedLockType lock(mapLock);
      if (mapping.generation == generation.load() && index < mappings.size() &&
          mappings[index].targetId == mapping.targetId && mappings[index].number == mapping.number)
        mappings[index].takeover = takeover;
    }
  }
}

//==============================================================================
// Plugin state

juce::ValueTree MidiMapper::toValueTree() const {
  juce::ValueTree tree("MidiMappings");
  tree.setProperty("channel", channelFilter.load(), nullptr);

  const juce::SpinLock::ScopedLockType lock(mapLock);
  for (const auto& mapping : mappings) {
    juce::ValueTree child("Mapping");
    child.setProperty("targetId", mapping.targetId, nullptr);
    child.setProperty("source", sourceToString(mapping.source), nullptr);
    child.setProperty("number", mapping.number, nullptr);
    if (!mapping.toggle) {
      const auto& options = mapping.options;
      if (options.minimum != 0.0f) child.setProperty("minimum", options.minimum, nullptr);
      if (options.maximum != 1.0f) child.setProperty("maximum", options.maximum, nullptr);
      if (options.reverse) child.setProperty("reverse", true, nullptr);
      if (options.pickup) child.setProperty("pickup", true, nullptr);
    }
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
      if (!isValidTarget(targetId))
        continue;  // unknown/renamed target in an old project: drop it
      const int number = static_cast<int>(child.getProperty("number", 0));
      if (number < 0 || number > 127)
        continue;
      auto mapping = makeMapping(targetId, sourceFromString(child.getProperty("source").toString()), number);
      if (!mapping.toggle) {
        const CcOptions options{static_cast<float>(child.getProperty("minimum", 0.0)),
                                static_cast<float>(child.getProperty("maximum", 1.0)),
                                static_cast<bool>(child.getProperty("reverse", false)),
                                static_cast<bool>(child.getProperty("pickup", false))};
        if (options.valid())
          mapping.options = options;
      }
      std::erase_if(restored, [&](const Mapping& m) { return m.targetId == targetId; });
      restored.push_back(std::move(mapping));
    }
  }

  {
    const juce::SpinLock::ScopedLockType lock(mapLock);
    channelFilter.store(channel);
    resetTakeover();
    learnArmed.store(false);
    learnTargetId.clear();
    capturedNumber.store(-1);
    pendingProgram.store(-1);
    pendingBlockToggles.store(0);
    pendingRightBlockToggles.store(0);
    pendingStereoToggles.store(0);
    pendingTunerToggles.store(0);
    pendingPresetSteps.store(0);
    blockPending.store(false);
    mappings = std::move(restored);
  }
  notifyChanged();
}
