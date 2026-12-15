# SPSC queue demos

`site/index.html` is the static page for the same five runs. Five small programs. Each one fills a single-producer single-consumer queue, checks FIFO order, moves one `std::unique_ptr<int>` across the queue, then sends 100000 integers from one thread to another.

| Demo | Source | What is compiled |
| --- | --- | --- |
| `demo_rigtorp` | [rigtorp/SPSCQueue](https://github.com/rigtorp/SPSCQueue) tag `v1.1` | `third_party/rigtorp/include/rigtorp/SPSCQueue.h` |
| `demo_readerwriterqueue` | [cameron314/readerwriterqueue](https://github.com/cameron314/readerwriterqueue) `07abad57` | `readerwriterqueue.h`, `atomicops.h` |
| `demo_atomic_queue` | [max0x7ba/atomic_queue](https://github.com/max0x7ba/atomic_queue) tag `v1.9.4` | `third_party/atomic_queue/include` |
| `demo_folly` | [facebook/folly](https://github.com/facebook/folly) `81866b07` | the headers pulled in by `ProducerConsumerQueue.h`, with `FOLLY_NO_CONFIG` |
| `demo_boost` | Boost.Lockfree 1.89 `spsc_queue` | 380 Boost headers under `third_party/boost/include`, plus a short `predef.h` |

`demo_folly` does not build or link the folly library. `FOLLY_NO_CONFIG` skips the generated `folly/folly-config.h`. The queue calls used here are inline in those headers.

Boost is header-only. `spsc_queue.hpp` pulls in Parameter, MPL, Mp11, Preprocessor, and Config. The copy in `third_party/boost/include` is the set the compiler opens while building `demo_boost`, 380 headers from Boost 1.89. `boost/predef.h` in that tree is a short stand-in: `prefix.hpp` only uses it to pick a cache-line size, and the upstream header includes 140 platform probes. The Boost Software License is `third_party/boost/LICENSE_1_0.txt`. The calls are inline, and the include path is `third_party/boost/include`.

## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/bench
```

Each demo prints one line and returns 0 when the checks pass. `bench` is not a test. It pins a producer and a consumer, moves 20 million `int`s through a queue of about 4096 slots, repeats that 9 times, and prints the median time per item and the resulting millions of items per second.

When `pkg-config` finds `libdpdk`, the same binary also times DPDK 23.11 `rte_ring` in single-element mode and in bursts of 32 `uint32`s (`RING_F_SP_ENQ | RING_F_SC_DEQ | RING_F_EXACT_SZ`). That library is not vendored.

`./build/bench_blob` repeats the run with a 400-byte struct and a 1400-byte struct, one million of each. It does not link DPDK. The consumer reads every cache line of the struct.
