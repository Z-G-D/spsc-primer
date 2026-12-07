// rigtorp::SPSCQueue v1.1 (commit 565a514, 2021-07-22). One header, C++11.
// Usable slots == the capacity passed to the constructor. push() spins when
// full; try_push() returns false. front() is nullptr when empty; pop() then
// destroys that slot.

#include <rigtorp/SPSCQueue.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>

namespace {

constexpr int kRequested = 1024;
constexpr int kCount = 100000;

[[noreturn]] void fail(const char* what) {
  std::fprintf(stderr, "demo_rigtorp: %s\n", what);
  std::exit(1);
}

void expect(bool ok, const char* what) {
  if (!ok) {
    fail(what);
  }
}

int take(rigtorp::SPSCQueue<int>& queue) {
  int* slot = nullptr;
  while ((slot = queue.front()) == nullptr) {
  }
  int value = *slot;
  queue.pop();
  return value;
}

}  // namespace

int main() {
  rigtorp::SPSCQueue<int> queue(kRequested);
  expect(queue.capacity() == static_cast<std::size_t>(kRequested),
         "capacity() is not the requested size");

  int pushed = 0;
  while (queue.try_push(pushed)) {
    ++pushed;
  }
  expect(pushed == kRequested, "a full queue did not hold exactly capacity items");
  expect(!queue.try_push(pushed), "try_push succeeded on a full queue");

  expect(take(queue) == 0, "first item was not 0");
  expect(queue.try_push(pushed), "try_push failed after freeing one slot");

  for (int expect_value = 1; expect_value <= pushed; ++expect_value) {
    int value = take(queue);
    if (value != expect_value) {
      std::fprintf(stderr, "demo_rigtorp: order broken, got %d wanted %d\n",
                   value, expect_value);
      return 1;
    }
  }
  expect(queue.front() == nullptr, "queue was not empty after the drain");

  {
    rigtorp::SPSCQueue<std::unique_ptr<int>> pointers(2);
    expect(pointers.try_push(std::make_unique<int>(7)), "unique_ptr try_push failed");
    std::unique_ptr<int>* slot = pointers.front();
    expect(slot != nullptr && *slot && **slot == 7, "unique_ptr front mismatch");
    std::unique_ptr<int> owned = std::move(*slot);
    pointers.pop();
    expect(static_cast<bool>(owned) && *owned == 7, "unique_ptr was not moved out");
    expect(pointers.front() == nullptr, "unique_ptr queue was not empty");
  }

  rigtorp::SPSCQueue<int> stream(kRequested);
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
      int value = take(stream);
      if (value != i && bad_at < 0) {
        bad_at = i;
        bad_value = value;
      }
    }
  });
  producer.join();
  consumer.join();
  if (bad_at >= 0) {
    std::fprintf(stderr, "demo_rigtorp: thread order broken at %d, got %d\n",
                 bad_at, bad_value);
    return 1;
  }

  std::printf("rigtorp v1.1 capacity=%zu moved=1 threaded=%d\n",
              queue.capacity(), kCount);
  return 0;
}
