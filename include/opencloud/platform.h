#ifndef OPENCLOUD_PLATFORM_H
#define OPENCLOUD_PLATFORM_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Compile-time host information for the initial hosted executable.
 * The returned strings have static storage duration and must not be freed.
 */
typedef struct opencloud_platform_info {
    const char * operating_system;
    const char * architecture;
    const char * compiler;
} opencloud_platform_info;

opencloud_platform_info opencloud_get_platform_info(void);

#ifdef __cplusplus
}
#endif

#endif
