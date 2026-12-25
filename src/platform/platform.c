#include "opencloud/platform.h"

#include <stdint.h>
#include <limits.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

#if defined(_WIN32)
#define OC_OS_NAME "Windows"
#elif defined(__APPLE__) && defined(__MACH__)
#define OC_OS_NAME "macOS"
#elif defined(__linux__)
#define OC_OS_NAME "Linux"
#elif defined(__FreeBSD__)
#define OC_OS_NAME "FreeBSD"
#elif defined(__OpenBSD__)
#define OC_OS_NAME "OpenBSD"
#elif defined(__NetBSD__)
#define OC_OS_NAME "NetBSD"
#elif defined(__DragonFly__)
#define OC_OS_NAME "DragonFly BSD"
#elif defined(__unix__)
#define OC_OS_NAME "Unix-like"
#else
#define OC_OS_NAME "Unknown"
#endif

#if defined(__x86_64__) || defined(_M_X64)
#define OC_ARCH_NAME "x86_64"
#elif defined(__i386__) || defined(_M_IX86)
#define OC_ARCH_NAME "x86"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define OC_ARCH_NAME "aarch64"
#elif defined(__arm__) || defined(_M_ARM)
#define OC_ARCH_NAME "arm"
#elif defined(__riscv) && (__riscv_xlen == 64)
#define OC_ARCH_NAME "riscv64"
#elif defined(__riscv) && (__riscv_xlen == 32)
#define OC_ARCH_NAME "riscv32"
#elif defined(__powerpc64__)
#define OC_ARCH_NAME "ppc64"
#elif defined(__wasm64__)
#define OC_ARCH_NAME "wasm64"
#elif defined(__wasm32__)
#define OC_ARCH_NAME "wasm32"
#else
#define OC_ARCH_NAME "unknown"
#endif

#if defined(__clang__)
#define OC_COMPILER_NAME "Clang"
#elif defined(__GNUC__)
#define OC_COMPILER_NAME "GCC"
#elif defined(_MSC_VER)
#define OC_COMPILER_NAME "MSVC"
#else
#define OC_COMPILER_NAME "Unknown C compiler"
#endif

static uint32_t detect_logical_cpu_count(void)
{
#if defined(_WIN32)
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    return (uint32_t)system_info.dwNumberOfProcessors;
#elif defined(_SC_NPROCESSORS_ONLN)
    const long count = sysconf(_SC_NPROCESSORS_ONLN);
    if (count > 0L && (uint64_t)count <= (uint64_t)UINT32_MAX) {
        return (uint32_t)count;
    }
    return 0U;
#else
    return 0U;
#endif
}

static uint64_t detect_physical_memory_bytes(void)
{
#if defined(_WIN32)
    MEMORYSTATUSEX status;
    status.dwLength = (DWORD)sizeof(status);
    if (GlobalMemoryStatusEx(&status) != 0) return (uint64_t)status.ullTotalPhys;
    return 0U;
#elif defined(_SC_PHYS_PAGES) && defined(_SC_PAGESIZE)
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page_size = sysconf(_SC_PAGESIZE);
    if (pages > 0L && page_size > 0L &&
        (uint64_t)pages <= UINT64_MAX / (uint64_t)page_size) {
        return (uint64_t)pages * (uint64_t)page_size;
    }
    return 0U;
#else
    return 0U;
#endif
}

opencloud_platform_info opencloud_get_platform_info(void)
{
    const opencloud_platform_info info = {
        OC_OS_NAME,
        OC_ARCH_NAME,
        OC_COMPILER_NAME,
        detect_logical_cpu_count(),
        detect_physical_memory_bytes()
    };
    return info;
}
