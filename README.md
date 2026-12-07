# SPSC queue demos

`site/index.html` is the static page for the same five runs. Five small programs. Each one fills a single-producer single-consumer queue, checks FIFO order, moves one `std::unique_ptr<int>` across the queue, then sends 100000 integers from one thread to another.

| Demo | Source | What is compiled |
| --- | --- | --- |
| `demo_rigtorp` | [rigtorp/SPSCQueue](https://github.com/rigtorp/SPSCQueue) tag `v1.1` | `third_party/rigtorp/include/rigtorp/SPSCQueue.h` |
| `demo_readerwriterqueue` | [cameron314/readerwriterqueue](https://github.com/cameron314/readerwriterqueue) `07abad57` | `readerwriterqueue.h`, `atomicops.h` |
| `demo_atomic_queue` | [max0x7ba/atomic_queue](https://github.com/max0x7ba/atomic_queue) tag `v1.9.4` | `third_party/atomic_queue/include` |
| `demo_folly` | [facebook/folly](https://github.com/facebook/folly) `81866b07` | the headers pulled in by `ProducerConsumerQueue.h`, with `FOLLY_NO_CONFIG` |
| `demo_boost` | Boost.Lockfree `spsc_queue` | not vendored; pass an include directory |

`demo_folly` does not build or link the folly library. `FOLLY_NO_CONFIG` skips the generated `folly/folly-config.h`. The queue calls used here are inline in those headers.

## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Boost is included only when you point CMake at a Boost include tree:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DSPSC_BOOST_INCLUDE=/path/to/boost
cmake --build build -j
./build/demo_boost
```

The directory must contain `boost/lockfree/spsc_queue.hpp`.

Each program prints one line and returns 0 when the checks pass.
