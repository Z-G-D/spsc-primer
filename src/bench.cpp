// Throughput of the five vendored queues. One producer thread, one consumer
// thread, pinned to two cores. Each sample moves kItems integers. The printed
// median is the number to compare.

#include <atomic_queue/atomic_queue.h>
#include <boost/lockfree/spsc_queue.hpp>
#include <folly/ProducerConsumerQueue.h>
#include <readerwriterqueue.h>
#include <rigtorp/SPSCQueue.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include <pthread.h>

namespace {

constexpr int kItems = 20000000;
constexpr int kRepeats = 9;
constexpr unsigned kCap = 4096;

void pin(int cpu) {
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
}

uint64_t expect_sum(int n) {
  return static_cast<uint64_t>(n) * static_cast<uint64_t>(n - 1) / 2;
}

void report(const char* name, unsigned cap, std::vector<double> samples) {
  std::sort(samples.begin(), samples.end());
  double const median = samples[samples.size() / 2];
  std::printf("%-28s cap=%-5u  median %6.2f ns/item   min %6.2f   max %6.2f   %.1f M/s\n",
              name, cap, median, samples.front(), samples.back(), 1000.0 / median);
}

template <class Run>
std::vector<double> measure(Run run) {
  run(200000);
  std::vector<double> samples;
  samples.reserve(kRepeats);
  for (int i = 0; i < kRepeats; ++i) {
    samples.push_back(run(kItems));
  }
  return samples;
}

double run_rigtorp(int n) {
  rigtorp::SPSCQueue<int> queue(kCap);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      int* slot = queue.front();
      if (slot == nullptr) {
        continue;
      }
      local += static_cast<uint64_t>(*slot);
      queue.pop();
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    while (!queue.try_push(i)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: rigtorp checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

double run_readerwriterqueue(int n) {
  // MAX_BLOCK_SIZE 8192 keeps 4095 slots in one block. The default 512 splits
  // a request this large across several blocks.
  moodycamel::ReaderWriterQueue<int, 8192> queue(4095);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      int value = 0;
      if (!queue.try_dequeue(value)) {
        continue;
      }
      local += static_cast<uint64_t>(value);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    while (!queue.try_enqueue(i)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: readerwriterqueue checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

double run_atomic_b2(int n) {
  using Queue =
      atomic_queue::AtomicQueueB2<int, std::allocator<int>, true, false, true>;
  Queue queue(kCap);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      int value = 0;
      if (!queue.try_pop(value)) {
        continue;
      }
      local += static_cast<uint64_t>(value);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    while (!queue.try_push(i)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: atomic_queue B2 checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

double run_atomic_nil(int n) {
  // The int is the atomic slot. -1 is the empty marker, so -1 cannot be queued.
  using Queue = atomic_queue::AtomicQueue<int, kCap, -1, false, true, false, true>;
  Queue queue;
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n; ++got) {
      local += static_cast<uint64_t>(queue.pop());
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    queue.push(i);
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: atomic_queue nil checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

double run_folly(int n) {
  folly::ProducerConsumerQueue<int> queue(kCap);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      int value = 0;
      if (!queue.read(value)) {
        continue;
      }
      local += static_cast<uint64_t>(value);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    while (!queue.write(i)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: folly checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

double run_boost(int n) {
  boost::lockfree::spsc_queue<int, boost::lockfree::capacity<kCap>> queue;
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      int value = 0;
      if (!queue.pop(value)) {
        continue;
      }
      local += static_cast<uint64_t>(value);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    while (!queue.push(i)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: boost checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

unsigned atomic_b2_capacity() {
  using Queue =
      atomic_queue::AtomicQueueB2<int, std::allocator<int>, true, false, true>;
  Queue queue(kCap);
  return queue.capacity();
}

unsigned readerwriterqueue_capacity() {
  moodycamel::ReaderWriterQueue<int, 8192> queue(4095);
  return static_cast<unsigned>(queue.max_capacity());
}

}  // namespace

int main() {
  std::printf("int x %d, %d repeats, producer cpu0 consumer cpu1\n", kItems, kRepeats);
  report("rigtorp try_push", kCap, measure(run_rigtorp));
  report("readerwriterqueue 1block", readerwriterqueue_capacity(),
         measure(run_readerwriterqueue));
  report("atomic_queue B2 try", atomic_b2_capacity(), measure(run_atomic_b2));
  report("atomic_queue nil push", kCap, measure(run_atomic_nil));
  report("folly write/read", kCap, measure(run_folly));
  report("boost spsc_queue", kCap, measure(run_boost));
  return 0;
}
