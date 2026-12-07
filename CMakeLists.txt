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

# Optional. Point this at a Boost tree whose boost/lockfree/spsc_queue.hpp
# is reachable as ${SPSC_BOOST_INCLUDE}/boost/lockfree/spsc_queue.hpp.
set(SPSC_BOOST_INCLUDE "" CACHE PATH "Boost include directory")
if(SPSC_BOOST_INCLUDE)
  spsc_demo(demo_boost)
  target_include_directories(demo_boost SYSTEM PRIVATE ${SPSC_BOOST_INCLUDE})
endif()
