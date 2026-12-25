#ifndef OPENCLOUD_PLATFORM_H
#define OPENCLOUD_PLATFORM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Compile-time host information and basic runtime capacity.
 * Returned strings have static storage duration and must not be freed.
 * A zero CPU count means the platform query was unavailable.
 */
typedef struct opencloud_platform_info {
    const char * operating_system;
    const char * architecture;
    const char * compiler;
    uint32_t logical_cpu_count;
} opencloud_platform_info;

opencloud_platform_info opencloud_get_platform_info(void);

#ifdef __cplusplus
}
#endif

#endif
