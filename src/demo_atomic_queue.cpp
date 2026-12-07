// atomic_queue::AtomicQueueB2 v1.9.4, SPSC mode (last template argument).
// Slots are default-constructed. The constructor rounds capacity up to a
// power of two, and also up to a cache-line minimum (4096 for this build).
// try_push / try_pop return false when full or empty. Do not push 0 into
// AtomicQueue / AtomicQueueB; that marker is only for the atomic-element
// queues. AtomicQueueB2 stores normal objects and has no such marker.

#include <atomic_queue/atomic_queue.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>

namespace {

constexpr unsigned kRequested = 1024;
constexpr int kCount = 100000;

using IntQueue = atomic_queue::AtomicQueueB2<int, std::allocator<int>, true, false, true>;
using PtrQueue =
    atomic_queue::AtomicQueueB2<std::unique_ptr<int>, std::allocator<std::unique_ptr<int>>, true,
                                false, true>;

[[noreturn]] void fail(const char* what) {
  std::fprintf(stderr, "demo_atomic_queue: %s\n", what);
  std::exit(1);
}

void expect(bool ok, const char* what) {
  if (!ok) {
    fail(what);
  }
}

}  // namespace

int main() {
  IntQueue queue(kRequested);
  unsigned capacity = queue.capacity();
  expect(capacity >= kRequested, "capacity rounded below the request");
  expect((capacity & (capacity - 1)) == 0, "capacity is not a power of two");

  int pushed = 0;
  while (queue.try_push(pushed)) {
    ++pushed;
  }
  expect(static_cast<unsigned>(pushed) == capacity,
         "a full queue did not hold exactly capacity items");
  expect(!queue.try_push(pushed), "try_push succeeded on a full queue");

  int first = -1;
  expect(queue.try_pop(first) && first == 0, "first item was not 0");
  expect(queue.try_push(pushed), "try_push failed after freeing one slot");

  for (int expect_value = 1; expect_value <= pushed; ++expect_value) {
    int value = -1;
    expect(queue.try_pop(value), "queue ran empty during the drain");
    if (value != expect_value) {
      std::fprintf(stderr, "demo_atomic_queue: order broken, got %d wanted %d\n",
                   value, expect_value);
      return 1;
    }
  }
  int extra = 0;
  expect(!queue.try_pop(extra), "queue was not empty after the drain");

  {
    PtrQueue pointers(8);
    expect(pointers.try_push(std::make_unique<int>(7)), "unique_ptr try_push failed");
    std::unique_ptr<int> owned;
    expect(pointers.try_pop(owned) && owned && *owned == 7, "unique_ptr pop mismatch");
    expect(!pointers.try_pop(owned), "unique_ptr queue was not empty");
  }

  IntQueue stream(kRequested);
  int bad_at = -1;
  int bad_value = 0;
  std::thread producer([&] {
    for (int i = 0; i < kCount; ++i) {
      while (!stream.try_push(i)) {
      }
    }
  });
  std::thread consumer([&] {
    for (int i = 0; i < kCount; ++i) {
      int value = -1;
      while (!stream.try_pop(value)) {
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
    std::fprintf(stderr, "demo_atomic_queue: thread order broken at %d, got %d\n",
                 bad_at, bad_value);
    return 1;
  }

  std::printf("atomic_queue v1.9.4 spsc requested=%u capacity=%u moved=1 threaded=%d\n",
              kRequested, capacity, kCount);
  return 0;
}
