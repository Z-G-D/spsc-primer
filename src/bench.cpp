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

#ifdef SPSC_HAVE_DPDK
#include <rte_eal.h>
#include <rte_errno.h>
#include <rte_ring.h>
#include <rte_ring_elem.h>
#endif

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

#ifdef SPSC_HAVE_DPDK
constexpr unsigned kDpdkBatch = 32;

void init_dpdk() {
  static bool ready = false;
  if (ready) {
    return;
  }
  char arg0[] = "bench";
  char arg1[] = "-l";
  char arg2[] = "0";
  char arg3[] = "--no-huge";
  char arg4[] = "--no-pci";
  char arg5[] = "--no-shconf";
  char arg6[] = "-m";
  char arg7[] = "32";
  char arg8[] = "--log-level=error";
  char* args[] = {arg0, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8};
  int argc = 9;
  if (rte_eal_init(argc, args) < 0) {
    std::fprintf(stderr, "bench: rte_eal_init failed: %s\n", rte_strerror(rte_errno));
    std::exit(1);
  }
  ready = true;
}

rte_ring* make_ring() {
  static int seq = 0;
  char name[32];
  std::snprintf(name, sizeof(name), "spsc%d", seq++);
  unsigned const flags = RING_F_SP_ENQ | RING_F_SC_DEQ | RING_F_EXACT_SZ;
  rte_ring* ring = rte_ring_create(name, kCap, SOCKET_ID_ANY, flags);
  if (ring == nullptr) {
    std::fprintf(stderr, "bench: rte_ring_create failed: %s\n", rte_strerror(rte_errno));
    std::exit(1);
  }
  return ring;
}

double run_dpdk_single(int n) {
  init_dpdk();
  rte_ring* ring = make_ring();
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    for (int got = 0; got < n;) {
      uint32_t value = 0;
      if (rte_ring_sc_dequeue_elem(ring, &value, sizeof(value)) != 0) {
        continue;
      }
      local += value;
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
    uint32_t value = static_cast<uint32_t>(i);
    while (rte_ring_sp_enqueue_elem(ring, &value, sizeof(value)) != 0) {
    }
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  rte_ring_free(ring);
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: dpdk single checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

double run_dpdk_burst(int n) {
  init_dpdk();
  rte_ring* ring = make_ring();
  std::atomic<int> phase{0};
  uint64_t sum = 0;
  std::thread consumer([&] {
    pin(1);
    phase.fetch_add(1, std::memory_order_release);
    while (phase.load(std::memory_order_acquire) < 2) {
    }
    uint64_t local = 0;
    uint32_t batch[kDpdkBatch];
    for (int got = 0; got < n;) {
      unsigned const nread = rte_ring_sc_dequeue_burst_elem(
          ring, batch, sizeof(uint32_t), kDpdkBatch, nullptr);
      for (unsigned j = 0; j < nread; ++j) {
        local += batch[j];
      }
      got += static_cast<int>(nread);
    }
    sum = local;
  });
  pin(0);
  while (phase.load(std::memory_order_acquire) < 1) {
  }
  auto const t0 = std::chrono::steady_clock::now();
  phase.fetch_add(1, std::memory_order_release);
  for (int i = 0; i < n;) {
    uint32_t batch[kDpdkBatch];
    unsigned const want = static_cast<unsigned>(std::min(n - i, static_cast<int>(kDpdkBatch)));
    for (unsigned j = 0; j < want; ++j) {
      batch[j] = static_cast<uint32_t>(i + static_cast<int>(j));
    }
    unsigned sent = 0;
    while (sent < want) {
      sent += rte_ring_sp_enqueue_burst_elem(ring, batch + sent, sizeof(uint32_t),
                                             want - sent, nullptr);
    }
    i += static_cast<int>(want);
  }
  consumer.join();
  auto const t1 = std::chrono::steady_clock::now();
  rte_ring_free(ring);
  if (sum != expect_sum(n)) {
    std::fprintf(stderr, "bench: dpdk burst checksum mismatch\n");
    std::exit(1);
  }
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

unsigned dpdk_capacity() {
  init_dpdk();
  rte_ring* ring = make_ring();
  unsigned const cap = rte_ring_get_capacity(ring);
  rte_ring_free(ring);
  return cap;
}
#endif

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
#ifdef SPSC_HAVE_DPDK
  unsigned const dpdk_cap = dpdk_capacity();
  report("dpdk rte_ring single", dpdk_cap, measure(run_dpdk_single));
  report("dpdk rte_ring burst32", dpdk_cap, measure(run_dpdk_burst));
  rte_eal_cleanup();
#endif
  return 0;
}
