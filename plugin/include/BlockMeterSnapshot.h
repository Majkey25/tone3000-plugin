#pragma once
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

/**
 * Plain copy of the per-block meter readings, taken under the processor's
 * chainMutex so the UI payload (juce::var / DynamicObject / String) can be
 * built after the lock is released.
 *
 * The capture itself never allocates: entries and their id strings are
 * sized ahead of time with reserve() *outside* the lock, and add() only
 * copies into capacity that is already there. If the chain outgrew the
 * reservation, add() records what was needed and reports overflow; the
 * caller releases the lock, reserves(neededCount(), neededIdLength()), and
 * captures again. Kept between calls (e.g. thread_local) the reservation
 * settles after the first poll, so steady-state polling allocates nothing
 * while it holds the lock.
 */
class BlockMeterSnapshot {
public:
  struct Entry {
    std::string id;
    float inDb = 0.0f;
    float outDbL = 0.0f;
    float outDbR = 0.0f;
  };

  /** Outside the lock: room for `count` entries with ids of up to
      `idLength` characters. Never shrinks. */
  void reserve(size_t count, size_t idLength) {
    if (entries.size() < count)
      entries.resize(count);
    for (auto& entry : entries)
      if (entry.id.capacity() < idLength)
        entry.id.reserve(idLength);
    reservedIdLength = std::max(reservedIdLength, idLength);
  }

  /** Under the lock: start a new capture. */
  void clear() noexcept {
    used = 0;
    needed = 0;
    neededIdLen = 0;
    overflow = false;
  }

  /** Under the lock: copy one block's readings. Never allocates; returns
      false (and keeps counting what is needed) when the reservation is too
      small. */
  bool add(const std::string& id, float inDb, float outDbL, float outDbR) noexcept {
    ++needed;
    neededIdLen = std::max(neededIdLen, id.size());
    if (used >= entries.size() || entries[used].id.capacity() < id.size()) {
      overflow = true;
      return false;
    }
    Entry& entry = entries[used++];
    // Fits the existing capacity, so assign reuses the buffer.
    entry.id.assign(id.data(), id.size());
    entry.inDb = inDb;
    entry.outDbL = outDbL;
    entry.outDbR = outDbR;
    return true;
  }

  /** Under the lock, last resort only: like add() but grows the reservation
      when it is too small (allocates). For a caller that already retried
      and must not loop again. */
  void addGrowing(const std::string& id, float inDb, float outDbL, float outDbR) {
    if (add(id, inDb, outDbL, outDbR))
      return;
    if (used >= entries.size())
      entries.resize(used + 1);
    Entry& entry = entries[used++];
    entry.id = id;
    entry.inDb = inDb;
    entry.outDbL = outDbL;
    entry.outDbR = outDbR;
    // This entry made it after all; the reported overflow still tells the
    // caller to reserve more for the next capture.
  }

  bool overflowed() const noexcept { return overflow; }
  size_t neededCount() const noexcept { return needed; }
  size_t neededIdLength() const noexcept { return neededIdLen; }

  size_t size() const noexcept { return used; }
  const Entry& operator[](size_t i) const noexcept { return entries[i]; }
  const Entry* begin() const noexcept { return entries.data(); }
  const Entry* end() const noexcept { return entries.data() + used; }

  size_t capacity() const noexcept { return entries.size(); }
  size_t idCapacity() const noexcept { return reservedIdLength; }

private:
  std::vector<Entry> entries;  // size() == reserved entry count
  size_t used = 0;
  size_t needed = 0;
  size_t neededIdLen = 0;
  size_t reservedIdLength = 0;
  bool overflow = false;
};
