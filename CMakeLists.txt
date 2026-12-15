cmake_minimum_required(VERSION 3.16)
project(spsc_demos LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
enable_testing()

function(spsc_demo name)
  add_executable(${name} src/${name}.cpp)
  target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(${name} PRIVATE Threads::Threads)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

spsc_demo(demo_rigtorp)
target_include_directories(demo_rigtorp SYSTEM PRIVATE
                           third_party/rigtorp/include)

spsc_demo(demo_readerwriterqueue)
target_include_directories(demo_readerwriterqueue SYSTEM PRIVATE
                           third_party/readerwriterqueue)
# The queue publishes with atomic_thread_fence. GCC's ThreadSanitizer warns
# that it does not instrument that builtin, and -Werror turns the warning
# into a build failure. The fence is still emitted.
target_compile_options(demo_readerwriterqueue PRIVATE -Wno-tsan)

spsc_demo(demo_atomic_queue)
target_include_directories(demo_atomic_queue SYSTEM PRIVATE
                           third_party/atomic_queue/include)

spsc_demo(demo_folly)
target_include_directories(demo_folly SYSTEM PRIVATE
                           third_party/folly/include)
target_compile_definitions(demo_folly PRIVATE FOLLY_NO_CONFIG)

# Boost 1.89 header-only. third_party/boost/include holds the headers opened
# by spsc_queue, plus a short predef.h stand-in. No system Boost is required.
spsc_demo(demo_boost)
target_include_directories(demo_boost SYSTEM PRIVATE third_party/boost/include)

add_executable(bench src/bench.cpp)
target_compile_options(bench PRIVATE -Wall -Wextra -Werror)
target_link_libraries(bench PRIVATE Threads::Threads)
target_include_directories(bench SYSTEM PRIVATE
                           third_party/rigtorp/include
                           third_party/readerwriterqueue
                           third_party/atomic_queue/include
                           third_party/folly/include
                           third_party/boost/include)
target_compile_definitions(bench PRIVATE FOLLY_NO_CONFIG)

# rte_ring is not a header. Link the system DPDK when pkg-config can see it.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(DPDK IMPORTED_TARGET libdpdk)
endif()
if(DPDK_FOUND)
  target_compile_definitions(bench PRIVATE SPSC_HAVE_DPDK)
  target_link_libraries(bench PRIVATE PkgConfig::DPDK)
  target_compile_options(bench PRIVATE -Wno-volatile)
endif()
