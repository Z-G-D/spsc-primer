// folly::ProducerConsumerQueue from folly commit 81866b07 (2026-12-07 UTC).
// This demo compiles the headers that queue includes and defines
// FOLLY_NO_CONFIG so the CMake-generated folly-config.h is not required.
// It does not link libfolly. write() / read() return false when full or empty.
// The constructor argument is the number of usable slots.

#include <folly/ProducerConsumerQueue.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>

namespace {

constexpr int kRequested = 1024;
constexpr int kCount = 100000;

[[noreturn]] void fail(const char* what) {
  std::fprintf(stderr, "demo_folly: %s\n", what);
  std::exit(1);
}

void expect(bool ok, const char* what) {
  if (!ok) {
    fail(what);
  }
}

}  // namespace

int main() {
  folly::ProducerConsumerQueue<int> queue(kRequested);

  int pushed = 0;
  while (queue.write(pushed)) {
    ++pushed;
  }
  expect(pushed == kRequested, "a full queue did not hold the requested size");
  expect(!queue.write(pushed), "write succeeded on a full queue");

  int first = -1;
  expect(queue.read(first) && first == 0, "first item was not 0");
  expect(queue.write(pushed), "write failed after freeing one slot");

  for (int expect_value = 1; expect_value <= pushed; ++expect_value) {
    int value = -1;
    expect(queue.read(value), "queue ran empty during the drain");
    if (value != expect_value) {
      std::fprintf(stderr, "demo_folly: order broken, got %d wanted %d\n", value,
                   expect_value);
      return 1;
    }
  }
  int extra = 0;
  expect(!queue.read(extra), "queue was not empty after the drain");

  {
    folly::ProducerConsumerQueue<std::unique_ptr<int>> pointers(2);
    expect(pointers.write(std::make_unique<int>(7)), "unique_ptr write failed");
    std::unique_ptr<int> owned;
    expect(pointers.read(owned) && owned && *owned == 7, "unique_ptr read mismatch");
    expect(!pointers.read(owned), "unique_ptr queue was not empty");
  }

  folly::ProducerConsumerQueue<int> stream(kRequested);
  int bad_at = -1;
  int bad_value = 0;
  std::thread producer([&] {
    for (int i = 0; i < kCount; ++i) {
      while (!stream.write(i)) {
      }
    }
  });
  std::thread consumer([&] {
    for (int i = 0; i < kCount; ++i) {
      int value = -1;
      while (!stream.read(value)) {
      }
      if (value != i && bad_at < 0) {
        bad_at = i;
        bad_value = value;
      }
    }
  });
  producer.join();
  consumer.join();
  if (bad_at >= 0) {
    std::fprintf(stderr, "demo_folly: thread order broken at %d, got %d\n", bad_at,
                 bad_value);
    return 1;
  }

  std::printf("folly ProducerConsumerQueue 81866b07 capacity=%d moved=1 threaded=%d\n",
              kRequested, kCount);
  return 0;
}
