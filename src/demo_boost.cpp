// boost::lockfree::spsc_queue. Header-only, but the header pulls in the rest
// of the Boost include tree. capacity<1024> is the number of usable slots.
// push() / pop() return false when full or empty. Built only when CMake is
// given -DSPSC_BOOST_INCLUDE.

#include <boost/lockfree/spsc_queue.hpp>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>

namespace {

constexpr int kRequested = 1024;
constexpr int kCount = 100000;

using IntQueue = boost::lockfree::spsc_queue<int, boost::lockfree::capacity<kRequested>>;
using PtrQueue =
    boost::lockfree::spsc_queue<std::unique_ptr<int>, boost::lockfree::capacity<4>>;

[[noreturn]] void fail(const char* what) {
  std::fprintf(stderr, "demo_boost: %s\n", what);
  std::exit(1);
}

void expect(bool ok, const char* what) {
  if (!ok) {
    fail(what);
  }
}

}  // namespace

int main() {
  IntQueue queue;

  int pushed = 0;
  while (queue.push(pushed)) {
    ++pushed;
  }
  expect(pushed == kRequested, "a full queue did not hold capacity<1024>");
  expect(!queue.push(pushed), "push succeeded on a full queue");

  int first = -1;
  expect(queue.pop(first) && first == 0, "first item was not 0");
  expect(queue.push(pushed), "push failed after freeing one slot");

  for (int expect_value = 1; expect_value <= pushed; ++expect_value) {
    int value = -1;
    expect(queue.pop(value), "queue ran empty during the drain");
    if (value != expect_value) {
      std::fprintf(stderr, "demo_boost: order broken, got %d wanted %d\n", value,
                   expect_value);
      return 1;
    }
  }
  int extra = 0;
  expect(!queue.pop(extra), "queue was not empty after the drain");

  {
    PtrQueue pointers;
    expect(pointers.push(std::make_unique<int>(7)), "unique_ptr push failed");
    std::unique_ptr<int> owned;
    expect(pointers.pop(owned) && owned && *owned == 7, "unique_ptr pop mismatch");
    expect(!pointers.pop(owned), "unique_ptr queue was not empty");
  }

  IntQueue stream;
  int bad_at = -1;
  int bad_value = 0;
  std::thread producer([&] {
    for (int i = 0; i < kCount; ++i) {
      while (!stream.push(i)) {
      }
    }
  });
  std::thread consumer([&] {
    for (int i = 0; i < kCount; ++i) {
      int value = -1;
      while (!stream.pop(value)) {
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
    std::fprintf(stderr, "demo_boost: thread order broken at %d, got %d\n", bad_at,
                 bad_value);
    return 1;
  }

  std::printf("boost spsc_queue capacity<%d> moved=1 threaded=%d\n", kRequested, kCount);
  return 0;
}
