// Same pinned producer and consumer as bench.cpp, but each slot holds a
// 400-byte or 1400-byte trivially copyable struct. The consumer reads every
// cache line of the struct, so the copy cannot collapse to the sequence field.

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
#include <memory>
#include <thread>
#include <type_traits>
#include <vector>

#include <pthread.h>

namespace {

constexpr int kItems = 1000000;
constexpr int kRepeats = 5;
constexpr unsigned kCap = 4096;

template <size_t N>
struct Blob {
  uint64_t seq;
  unsigned char pad[N - sizeof(uint64_t)];
};

static_assert(sizeof(Blob<400>) == 400);
static_assert(sizeof(Blob<1400>) == 1400);
static_assert(std::is_trivially_copyable_v<Blob<400>>);
static_assert(std::is_trivially_copyable_v<Blob<1400>>);

void pin(int cpu) {
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
}

template <size_t N>
void fill(Blob<N>& blob, uint64_t seq) {
  // The bytes are already resident. Only the sequence number changes; the
  // queue copy still has to move the whole struct.
  blob.seq = seq;
}

// Out of line so the compiler has to materialize every byte this reads.
template <size_t N>
[[gnu::noinline]] uint64_t take(const Blob<N>& blob) {
  uint64_t hash = blob.seq;
  for (size_t i = 0; i < sizeof(blob.pad); i += 64) {
    hash += blob.pad[i];
  }
  return hash;
}

template <size_t N>
uint64_t expect_hash(int n) {
  uint64_t sum = 0;
  Blob<N> blob{};
  for (int i = 0; i < n; ++i) {
    fill(blob, static_cast<uint64_t>(i));
    sum += take(blob);
  }
  return sum;
}

void report(const char* name, std::vector<double> samples, size_t bytes) {
  std::sort(samples.begin(), samples.end());
  double const median = samples[samples.size() / 2];
  std::printf("%-28s median %7.1f ns/item   min %7.1f   max %7.1f   %5.2f GB/s\n",
              name, median, samples.front(), samples.back(),
              static_cast<double>(bytes) / median);
}

template <class Run>
std::vector<double> measure(Run run) {
  run(20000);
  std::vector<double> samples;
  samples.reserve(kRepeats);
  for (int i = 0; i < kRepeats; ++i) {
    samples.push_back(run(kItems));
  }
  return samples;
}

template <size_t N>
double run_rigtorp(int n) {
  rigtorp::SPSCQueue<Blob<N>> queue(kCap);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      Blob<N>* slot = queue.front();
      if (slot == nullptr) {
        continue;
      }
      local += take(*slot);
      queue.pop();
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  Blob<N> blob{};
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    fill(blob, static_cast<uint64_t>(i));
    while (!queue.try_push(blob)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_hash<N>(n)) {
    std::fprintf(stderr, "bench_blob: rigtorp checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

template <size_t N>
double run_readerwriterqueue(int n) {
  moodycamel::ReaderWriterQueue<Blob<N>, 8192> queue(4095);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    Blob<N> blob{};
    for (int got = 0; got < n;) {
      if (!queue.try_dequeue(blob)) {
        continue;
      }
      local += take(blob);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  Blob<N> blob{};
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    fill(blob, static_cast<uint64_t>(i));
    while (!queue.try_enqueue(blob)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_hash<N>(n)) {
    std::fprintf(stderr, "bench_blob: readerwriterqueue checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

template <size_t N>
double run_atomic_b2(int n) {
  using Queue = atomic_queue::AtomicQueueB2<Blob<N>, std::allocator<Blob<N>>, true, false, true>;
  Queue queue(kCap);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    Blob<N> blob{};
    for (int got = 0; got < n;) {
      if (!queue.try_pop(blob)) {
        continue;
      }
      local += take(blob);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  Blob<N> blob{};
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    fill(blob, static_cast<uint64_t>(i));
    while (!queue.try_push(blob)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_hash<N>(n)) {
    std::fprintf(stderr, "bench_blob: atomic_queue B2 checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

template <size_t N>
double run_folly(int n) {
  folly::ProducerConsumerQueue<Blob<N>> queue(kCap);
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    Blob<N> blob{};
    for (int got = 0; got < n;) {
      if (!queue.read(blob)) {
        continue;
      }
      local += take(blob);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  Blob<N> blob{};
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    fill(blob, static_cast<uint64_t>(i));
    while (!queue.write(blob)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_hash<N>(n)) {
    std::fprintf(stderr, "bench_blob: folly checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

template <size_t N>
double run_boost(int n) {
  using Queue = boost::lockfree::spsc_queue<Blob<N>, boost::lockfree::capacity<kCap>>;
  // capacity<> stores the slots inside the queue object. 4096 of these
  // structs do not fit on the thread stack.
  auto queue = std::make_unique<Queue>();
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    Blob<N> blob{};
    for (int got = 0; got < n;) {
      if (!queue->pop(blob)) {
        continue;
      }
      local += take(blob);
      ++got;
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  Blob<N> blob{};
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n; ++i) {
    fill(blob, static_cast<uint64_t>(i));
    while (!queue->push(blob)) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  if (sum != expect_hash<N>(n)) {
    std::fprintf(stderr, "bench_blob: boost checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

template <size_t N>
void run_size() {
  std::printf("\n%zu-byte struct, %d items, %d repeats, producer cpu0 consumer cpu1\n", N, kItems,
              kRepeats);
  report("rigtorp try_push", measure(run_rigtorp<N>), N);
  report("readerwriterqueue", measure(run_readerwriterqueue<N>), N);
  report("atomic_queue B2", measure(run_atomic_b2<N>), N);
  report("folly write/read", measure(run_folly<N>), N);
  report("boost spsc_queue", measure(run_boost<N>), N);
}

}  // namespace

int main() {
  run_size<400>();
  run_size<1400>();
  return 0;
}
