// moodycamel::ReaderWriterQueue at 07abad57 (2026-11-28).
// readerwriterqueue.h plus atomicops.h. try_enqueue never allocates and
// returns false when the memory reserved by the constructor is full.
// enqueue() can grow; this demo does not call it.

#include "readerwriterqueue.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>

namespace {

// 1023 keeps the initial reserve in one block (blocks are at most 512 once
// the request is larger). In one block, freeing a single slot makes
// try_enqueue succeed again. With several blocks, the producer cannot reuse
// the block the consumer is still reading, so one pop may not be enough.
constexpr int kRequested = 1023;
constexpr int kCount = 100000;

[[noreturn]] void fail(const char* what) {
  std::fprintf(stderr, "demo_readerwriterqueue: %s\n", what);
  std::exit(1);
}

void expect(bool ok, const char* what) {
  if (!ok) {
    fail(what);
  }
}

}  // namespace

int main() {
  moodycamel::ReaderWriterQueue<int> queue(kRequested);

  int pushed = 0;
  while (queue.try_enqueue(pushed)) {
    ++pushed;
  }
  expect(pushed == kRequested, "single-block reserve did not hold the requested size");
  expect(!queue.try_enqueue(pushed), "try_enqueue succeeded after the reserve filled");

  int first = -1;
  expect(queue.try_dequeue(first) && first == 0, "first item was not 0");
  expect(queue.try_enqueue(pushed), "try_enqueue failed after freeing one slot");

  for (int expect_value = 1; expect_value <= pushed; ++expect_value) {
    int value = -1;
    expect(queue.try_dequeue(value), "queue ran empty during the drain");
    if (value != expect_value) {
      std::fprintf(stderr,
                   "demo_readerwriterqueue: order broken, got %d wanted %d\n",
                   value, expect_value);
      return 1;
    }
  }
  int extra = 0;
  expect(!queue.try_dequeue(extra), "queue was not empty after the drain");

  {
    moodycamel::ReaderWriterQueue<std::unique_ptr<int>> pointers(4);
    expect(pointers.try_enqueue(std::make_unique<int>(7)),
           "unique_ptr try_enqueue failed");
    std::unique_ptr<int> owned;
    expect(pointers.try_dequeue(owned) && owned && *owned == 7,
           "unique_ptr dequeue mismatch");
    expect(!pointers.try_dequeue(owned), "unique_ptr queue was not empty");
  }

  moodycamel::ReaderWriterQueue<int> stream(kRequested);
  int bad_at = -1;
  int bad_value = 0;
  std::thread producer([&] {
    for (int i = 0; i < kCount; ++i) {
      while (!stream.try_enqueue(i)) {
      }
    }
  });
  std::thread consumer([&] {
    for (int i = 0; i < kCount; ++i) {
      int value = -1;
      while (!stream.try_dequeue(value)) {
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
    std::fprintf(stderr,
                 "demo_readerwriterqueue: thread order broken at %d, got %d\n",
                 bad_at, bad_value);
    return 1;
  }

  std::printf("readerwriterqueue 07abad57 capacity=%d moved=1 threaded=%d\n", pushed,
              kCount);
  return 0;
}
