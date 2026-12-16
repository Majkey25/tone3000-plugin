// Standalone recovery stores only settings. Every host sharing LocalModels
// needs the same bounded reader so its maintenance pass can keep those files.
#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <cstring>

namespace t3k::recovery {

inline constexpr auto kFileName = "standalone-recovery.bin";
inline constexpr auto kPreviousFileName = "standalone-recovery-previous.bin";
inline constexpr int kMaxBytes = 16 * 1024 * 1024;
inline constexpr int kHeaderBytes = 12;

// Workers only. A sweep must not race a write between checking the named
// models and publishing the file. POSIX process locks alone allow reentry
// from another thread in the same standalone app.
class FileAccess {
public:
  explicit FileAccess(const juce::File& root)
      : process_("t3k-recovery-" + juce::String::toHexString(root.getFullPathName().hashCode64())) {}

  bool enter() { return thread_.isLocked() && process_.enter(0); }

private:
  inline static juce::CriticalSection lock_;
  juce::ScopedTryLock thread_{lock_};
  juce::InterProcessLock process_;
};

// FNV-1a detects accidental corruption before JUCE's tolerant ValueTree
// reader can turn a partial body into a valid-looking but incomplete rig.
inline juce::uint32 checksum(const void* bytes, size_t count) {
  juce::uint32 hash = 2166136261u;
  const auto* data = static_cast<const juce::uint8*>(bytes);
  for (size_t i = 0; i < count; ++i)
    hash = (hash ^ data[i]) * 16777619u;
  return hash;
}

inline juce::ValueTree readRig(const juce::File& file) {
  juce::FileInputStream in(file);
  char magic[4];
  if (!in.openedOk() || in.read(magic, 4) != 4 || std::memcmp(magic, "T3R1", 4) != 0)
    return {};
  const int count = in.readInt();
  const auto expected = static_cast<juce::uint32>(in.readInt());
  if (count <= 0 || count > kMaxBytes || in.getTotalLength() != count + kHeaderBytes)
    return {};
  juce::MemoryBlock bytes(static_cast<size_t>(count));
  if (in.read(bytes.getData(), count) != count || checksum(bytes.getData(), bytes.getSize()) != expected)
    return {};

  juce::MemoryInputStream body(bytes, false);
  const auto rig = juce::ValueTree::readFromStream(body);
  const auto chain = rig.getChildWithName("ChainSnapshot");
  if (!body.isExhausted() || !rig.hasType("StandaloneRecovery") || !rig.hasProperty("savedAt") ||
      !chain.getChildWithName("ChainBlocks").isValid() || !chain.getChildWithName("RightChainBlocks").isValid() ||
      rig.getChildWithName("Params").getNumChildren() == 0)
    return {};
  return rig;
}

void sweepLocalModelStash(const juce::File& root);

}  // namespace t3k::recovery
