#ifndef OPENCLOUD_WINDOWS_SERVICE_H
#define OPENCLOUD_WINDOWS_SERVICE_H

#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif

int opencloud_windows_service_install(const char *service_name,
    const char *display_name, const char *pipe_path, const char *state_path);
int opencloud_windows_service_uninstall(const char *service_name);
int opencloud_windows_service_run(const char *service_name,
    const char *pipe_path, const char *state_path);

#ifdef __cplusplus
}
#endif
#endif
#endif
