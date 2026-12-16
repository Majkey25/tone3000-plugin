// Scripted streams and a manual clock. No server, credentials or retry sleeps.
#include "ModelDownload.h"
#include "chain_test_helpers.h"

#include <chrono>
#include <string>

namespace {

using namespace std::chrono_literals;
using namespace t3k::model_download;

struct Body : juce::MemoryInputStream {
  Body(const std::string& data, juce::int64 length)
      : juce::MemoryInputStream(data.data(), data.size(), true), expected(length) {}

  juce::int64 getTotalLength() override { return expected; }
  juce::int64 expected;
};

Response reply(int status, const std::string& data = {}, juce::int64 expected = -1) {
  Response response;
  response.status = status;
  if (status != 0)
    response.body = std::make_unique<Body>(data, expected);
  return response;
}

bool running() { return false; }

TEST(ModelDownloadTest, InterruptedBodyStartsOverWithoutMixingVersions) {
  int opens = 0, waited = 0;
  const auto result = fetch(
      [&](int timeout) {
        EXPECT_EQ(timeout, 30000);
        return ++opens == 1 ? reply(200, "old", 9) : reply(200, "new", 3);
      },
      running, [&](int ms) { waited += ms; });
  EXPECT_EQ(opens, 2);
  EXPECT_EQ(waited, 250);
  EXPECT_EQ(result.bytes, (std::vector<uint8_t>{'n', 'e', 'w'}));
}

TEST(ModelDownloadTest, EmptyShortAndOversizedBodiesNeverEscape) {
  for (const int length : {0, 1, 5}) {
    const auto result = fetch(
        [=](int) { return reply(200, length == 0 ? "" : "bad", length); },
        running, [](int) {});
    EXPECT_TRUE(result.bytes.empty());
    EXPECT_EQ(result.attempts, 2);
  }
}

TEST(ModelDownloadTest, ShortLivedServerFailuresGetOnlyOneRepeat) {
  for (const int status : {408, 500, 502, 503, 504}) {
    SCOPED_TRACE(status);
    const auto result = fetch([=](int) { return reply(status, "error"); }, running, [](int) {});
    EXPECT_TRUE(result.bytes.empty());
    EXPECT_EQ(result.attempts, 2);
    EXPECT_EQ(result.status, status);
  }
}

TEST(ModelDownloadTest, OfflineAndTerminalResponsesDoNotWaitOrRetry) {
  for (const int status : {0, 204, 206, 302, 400, 401, 403, 404, 429, 501, 503}) {
    SCOPED_TRACE(status);
    const auto result = fetch(
        [=](int) {
          auto response = reply(status, "ignore");
          if (status == 503)
            response.headers.set("retry-after", "60");
          return response;
        },
        running, [](int) { ADD_FAILURE() << "unexpected backoff"; });
    EXPECT_TRUE(result.bytes.empty());
    EXPECT_EQ(result.attempts, 1);
  }
}

TEST(ModelDownloadTest, UnknownAndDecodedLengthsAcceptCleanEof) {
  for (const bool decoded : {false, true}) {
    const auto result = fetch(
        [=](int) {
          auto response = reply(200, std::string(12000, 'a'), decoded ? 400 : -1);
          if (decoded)
            response.headers.set("Content-Encoding", "gzip");
          return response;
        },
        running, [](int) { ADD_FAILURE() << "unexpected backoff"; });
    EXPECT_EQ(result.bytes.size(), 12000u);
    EXPECT_EQ(result.attempts, 1);
  }
}

TEST(ModelDownloadTest, ZeroReadBeforeEofIsAnInterruption) {
  struct StalledBody final : Body {
    StalledBody() : Body("first chunk", -1) {}
    bool isExhausted() override { return false; }
  };
  const auto result = fetch(
      [](int) {
        auto response = reply(200);
        response.body = std::make_unique<StalledBody>();
        return response;
      },
      running, [](int) {});
  EXPECT_TRUE(result.bytes.empty());
  EXPECT_EQ(result.attempts, 2);
}

TEST(ModelDownloadTest, BothAttemptsShareOneDeadlineIncludingConnectAndBackoff) {
  Clock::time_point time{};
  int opens = 0;
  const auto result = fetch(
      [&](int timeout) {
        if (++opens == 1) {
          time += 119s;
          return reply(503);
        }
        EXPECT_EQ(timeout, 750);
        time += 751ms;
        return reply(200, "late");
      },
      running, [&](int ms) { time += std::chrono::milliseconds(ms); }, [&] { return time; });
  EXPECT_TRUE(result.bytes.empty());
  EXPECT_EQ(opens, 2);
}

TEST(ModelDownloadTest, CancellationDuringConnectDiscardsResponseWithoutRetrying) {
  bool cancelled = false;
  const auto result = fetch(
      [&](int) {
        cancelled = true;
        return reply(200, "late");
      },
      [&] { return cancelled; }, [](int) { ADD_FAILURE() << "unexpected backoff"; });
  EXPECT_TRUE(result.bytes.empty());
  EXPECT_EQ(result.attempts, 1);
}

TEST(ModelDownloadTest, ReplacementDuringBackoffCancelsEvenForTheSameModelId) {
  auto block = std::make_unique<ChainBlock>("block", ChainBlockType::NAM);
  block->activeModelId = 42;
  const auto old = block->beginModelLoad();
  ChainBlock::LoadTicket current;
  int waits = 0;
  const auto result = fetch(
      [](int) { return reply(502); }, [&] { return old.expired(); },
      [&](int) {
        ++waits;
        current = block->beginModelLoad();
      });
  EXPECT_TRUE(result.bytes.empty());
  EXPECT_EQ(result.attempts, 1);
  EXPECT_EQ(waits, 1);
  EXPECT_FALSE(block->ownsModelLoad(old));
  EXPECT_TRUE(block->ownsModelLoad(current));
  block.reset();
  EXPECT_TRUE(current.expired());
}

}  // namespace
