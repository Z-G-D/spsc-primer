// Stand-in for Boost.Predef.
//
// boost/lockfree/detail/prefix.hpp includes <boost/predef.h> only to choose a
// cache-line size and to decide pointer compression. Upstream predef.h then
// includes a probe for every architecture, operating system, and compiler.
// Those probes are not part of spsc_queue. This header defines the macros
// prefix.hpp reads, with the same truth values Boost.Predef would report.

#ifndef BOOST_PREDEF_H
#define BOOST_PREDEF_H

#define BOOST_VERSION_NUMBER(major, minor, patch) \
    ((((major) % 100) * 10000000) + (((minor) % 100) * 100000) + ((patch) % 100000))

#define BOOST_VERSION_NUMBER_AVAILABLE BOOST_VERSION_NUMBER(0, 0, 1)
#define BOOST_VERSION_NUMBER_NOT_AVAILABLE BOOST_VERSION_NUMBER(0, 0, 0)

#if defined(__s390x__) || defined(__s390__) || defined(__SYSC_ZARCH__)
#define BOOST_ARCH_SYS390 BOOST_VERSION_NUMBER_AVAILABLE
#else
#define BOOST_ARCH_SYS390 BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif

#if defined(__powerpc64__) || defined(__ppc64__) || defined(__PPC64__) || \
    defined(__powerpc__) || defined(__ppc__) || defined(__PPC__) || defined(_M_PPC)
#define BOOST_ARCH_PPC BOOST_VERSION_NUMBER_AVAILABLE
#else
#define BOOST_ARCH_PPC BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
#define BOOST_ARCH_ARM BOOST_VERSION_NUMBER(8, 0, 0)
#elif defined(__ARM_ARCH) && (__ARM_ARCH > 0)
#define BOOST_ARCH_ARM BOOST_VERSION_NUMBER(__ARM_ARCH, 0, 0)
#elif defined(__arm__) || defined(_M_ARM)
#define BOOST_ARCH_ARM BOOST_VERSION_NUMBER(7, 0, 0)
#else
#define BOOST_ARCH_ARM BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif

#if defined(__x86_64__) || defined(__x86_64) || defined(__amd64__) || \
    defined(__amd64) || defined(_M_X64)
#define BOOST_ARCH_X86_64 BOOST_VERSION_NUMBER_AVAILABLE
#else
#define BOOST_ARCH_X86_64 BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif

#if defined(__APPLE__) && defined(__MACH__)
#include <TargetConditionals.h>
#if defined(TARGET_OS_OSX) && TARGET_OS_OSX
#define BOOST_OS_MACOS BOOST_VERSION_NUMBER_AVAILABLE
#else
#define BOOST_OS_MACOS BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#define BOOST_OS_IOS BOOST_VERSION_NUMBER_AVAILABLE
#else
#define BOOST_OS_IOS BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif
#else
#define BOOST_OS_MACOS BOOST_VERSION_NUMBER_NOT_AVAILABLE
#define BOOST_OS_IOS BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif

#if defined(__ANDROID__)
#define BOOST_PLAT_ANDROID BOOST_VERSION_NUMBER_AVAILABLE
#else
#define BOOST_PLAT_ANDROID BOOST_VERSION_NUMBER_NOT_AVAILABLE
#endif

#endif
