#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace t3k::model_download {

struct Response {
  int status = 0;
  juce::StringPairArray headers;
  std::unique_ptr<juce::InputStream> body;
};

struct Result {
  std::vector<uint8_t> bytes;
  int status = 0;
  int attempts = 0;
};

// The stream can report zero both at EOF and on a read timeout. Require
// either the promised byte count or a clean EOF for an unknown-length body.
template <typename Stopped>
std::vector<uint8_t> readBody(const Response& response, const Stopped& stopped) {
  auto& stream = *response.body;
  const auto encoding = response.headers["Content-Encoding"].trim();
  // A platform may transparently decompress the stream. Its wire length
  // then describes a different sequence of bytes.
  const auto expected = encoding.isEmpty() || encoding.equalsIgnoreCase("identity")
                            ? stream.getTotalLength()
                            : -1;
  std::vector<uint8_t> bytes;
  uint8_t buffer[8192];
  while (!stream.isExhausted()) {
    if (stopped())
      return {};
    const int count = stream.read(buffer, static_cast<int>(sizeof(buffer)));
    if (count < 0 || (count == 0 && !stream.isExhausted()))
      return {};
    if (count == 0)
      break;
    bytes.insert(bytes.end(), buffer, buffer + count);
    if (expected >= 0 && static_cast<juce::int64>(bytes.size()) >= expected)
      break;
  }
  if (expected >= 0 && static_cast<juce::int64>(bytes.size()) != expected)
    return {};
  if (const auto* web = dynamic_cast<const juce::WebInputStream*>(&stream); web && web->isError())
    return {};
  return bytes;
}

using Clock = std::chrono::steady_clock;

// One fresh GET after an interrupted body or a short-lived server error.
// Both attempts share one budget. Keep the transport, wait and clock
// injectable so tests never open a socket or sleep.
template <typename Open, typename Cancelled, typename Wait, typename Now = decltype(&Clock::now)>
Result fetch(const Open& open, const Cancelled& cancelled, const Wait& wait, Now now = Clock::now) {
  using namespace std::chrono;
  constexpr int maxAttempts = 2;
  constexpr int retryDelayMs = 250;
  constexpr int waitSliceMs = 25;
  const auto deadline = now() + seconds(120);
  const auto stopped = [&] { return cancelled() || now() >= deadline; };
  Result result;
  while (result.attempts < maxAttempts && !stopped()) {
    const auto remaining = duration_cast<milliseconds>(deadline - now()).count();
    if (remaining <= 0)
      break;
    ++result.attempts;
    auto response = open(static_cast<int>(std::min<int64_t>(remaining, 30000)));
    result.status = response.status;
    if (stopped())
      break;

    if (response.status == 200) {
      auto bytes = response.body ? readBody(response, stopped) : std::vector<uint8_t>{};
      if (stopped())
        break;
      if (!bytes.empty()) {
        result.bytes = std::move(bytes);
        break;
      }
    } else if (response.status != 408 && response.status != 500 && response.status != 502 &&
               response.status != 503 && response.status != 504) {
      // Includes no connection, auth failures, rate limits and partial responses.
      break;
    }

    // Let the user retry later when the server asks us to back off.
    if (result.attempts == maxAttempts || response.headers.containsKey("Retry-After") ||
        now() + milliseconds(retryDelayMs) >= deadline)
      break;
    response.body.reset();
    for (int elapsed = 0; elapsed < retryDelayMs && !stopped(); elapsed += waitSliceMs)
      wait(std::min(waitSliceMs, retryDelayMs - elapsed));
  }
  return result;
}

}  // namespace t3k::model_download
