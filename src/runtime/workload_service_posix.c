#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include "opencloud/workload_service.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/time.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define STATE_VERSION 2U
#define STATE_MAGIC "OCLDWS2"
#define RPC_MAGIC "OCLDWR1"
#define STATE_HEADER_SIZE 24U
#define STATE_SPEC_SIZE (4U + OPENCLOUD_WORKLOAD_ID_SIZE + OPENCLOUD_WORKLOAD_PATH_SIZE + OPENCLOUD_WORKLOAD_PATH_SIZE + 4U + (OPENCLOUD_WORKLOAD_MAX_ARGS * OPENCLOUD_WORKLOAD_ARG_SIZE) + 4U + 8U)
#define STATE_RECORD_SIZE (STATE_SPEC_SIZE + 4U + 4U + 8U + 8U + 8U + 4U + 4U + OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY)

static void put_u32(unsigned char *p, uint32_t value)
{
    p[0] = (unsigned char)value;
    p[1] = (unsigned char)(value >> 8U);
    p[2] = (unsigned char)(value >> 16U);
    p[3] = (unsigned char)(value >> 24U);
}

static uint32_t get_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8U) |
           ((uint32_t)p[2] << 16U) | ((uint32_t)p[3] << 24U);
}

static void put_u64(unsigned char *p, uint64_t value)
{
    unsigned int i;
    for (i = 0U; i < 8U; ++i) p[i] = (unsigned char)(value >> (i * 8U));
}

static uint64_t get_u64(const unsigned char *p)
{
    uint64_t value = 0U;
    unsigned int i;
    for (i = 0U; i < 8U; ++i) value |= (uint64_t)p[i] << (i * 8U);
    return value;
}

static void encode_spec(unsigned char *p, const opencloud_workload_spec *spec)
{
    size_t offset = 0U;
    put_u32(p + offset, spec->version); offset += 4U;
    (void)memcpy(p + offset, spec->workload_id, sizeof(spec->workload_id)); offset += sizeof(spec->workload_id);
    (void)memcpy(p + offset, spec->executable, sizeof(spec->executable)); offset += sizeof(spec->executable);
    (void)memcpy(p + offset, spec->working_directory, sizeof(spec->working_directory)); offset += sizeof(spec->working_directory);
    put_u32(p + offset, spec->argument_count); offset += 4U;
    (void)memcpy(p + offset, spec->arguments, sizeof(spec->arguments)); offset += sizeof(spec->arguments);
    put_u32(p + offset, spec->cpu_time_limit_seconds); offset += 4U;
    put_u64(p + offset, spec->memory_limit_bytes);
}

static void decode_spec(const unsigned char *p, opencloud_workload_spec *spec)
{
    size_t offset = 0U;
    (void)memset(spec, 0, sizeof(*spec));
    spec->version = get_u32(p + offset); offset += 4U;
    (void)memcpy(spec->workload_id, p + offset, sizeof(spec->workload_id)); offset += sizeof(spec->workload_id);
    (void)memcpy(spec->executable, p + offset, sizeof(spec->executable)); offset += sizeof(spec->executable);
    (void)memcpy(spec->working_directory, p + offset, sizeof(spec->working_directory)); offset += sizeof(spec->working_directory);
    spec->argument_count = get_u32(p + offset); offset += 4U;
    (void)memcpy(spec->arguments, p + offset, sizeof(spec->arguments)); offset += sizeof(spec->arguments);
    spec->cpu_time_limit_seconds = get_u32(p + offset); offset += 4U;
    spec->memory_limit_bytes = get_u64(p + offset);
}
static int set_cloexec(int fd)
{
    int flags = fcntl(fd, F_GETFD);
    return flags < 0 ? -1 : fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

static int io_exact(int fd, void *buffer, size_t length, int writing)
{
    unsigned char *p = (unsigned char *)buffer;
    size_t offset = 0U;
    while (offset < length) {
        ssize_t n = writing ? write(fd, p + offset, length - offset)
                            : read(fd, p + offset, length - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        offset += (size_t)n;
    }
    return 0;
}

static uint64_t monotonic_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0U;
    return (uint64_t)ts.tv_sec;
}

static int save_state(const char *path, const opencloud_workload_manager *manager)
{
    char temporary[sizeof(((struct sockaddr_un *)0)->sun_path) + 256U];
    unsigned char header[STATE_HEADER_SIZE];
    unsigned char *records;
    size_t i;
    int fd;
    int result = -1;
    if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) < 0 ||
        strlen(path) + 5U >= sizeof(temporary) ||
        manager->count > OPENCLOUD_WORKLOAD_MANAGER_CAPACITY) return -1;
    records = (unsigned char *)calloc(OPENCLOUD_WORKLOAD_MANAGER_CAPACITY, STATE_RECORD_SIZE);
    if (records == NULL) return -1;
    for (i = 0U; i < manager->count; ++i) {
        const opencloud_workload_record *r = &manager->records[i];
        unsigned char *p = records + i * STATE_RECORD_SIZE;
        size_t offset = STATE_SPEC_SIZE;
        if (r->output_size > OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY) goto done;
        encode_spec(p, &r->spec);
        put_u32(p + offset, (uint32_t)r->state); offset += 4U;
        put_u32(p + offset, (uint32_t)(int32_t)r->exit_code); offset += 4U;
        put_u64(p + offset, r->submitted_at); offset += 8U;
        put_u64(p + offset, r->started_at); offset += 8U;
        put_u64(p + offset, r->finished_at); offset += 8U;
        put_u32(p + offset, (uint32_t)r->output_size); offset += 4U;
        put_u32(p + offset, (uint32_t)(r->output_truncated != 0)); offset += 4U;
        (void)memcpy(p + offset, r->output, r->output_size);
    }
    (void)memset(header, 0, sizeof(header));
    (void)memcpy(header, STATE_MAGIC, sizeof(STATE_MAGIC));
    put_u32(header + 8U, STATE_VERSION);
    put_u32(header + 12U, (uint32_t)manager->count);
    put_u32(header + 16U, STATE_RECORD_SIZE);
    put_u32(header + 20U, 0U);
    (void)unlink(temporary);
    fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL
#ifdef O_NOFOLLOW
              | O_NOFOLLOW
#endif
              , S_IRUSR | S_IWUSR);
    if (fd < 0) goto done;
    if (fchmod(fd, S_IRUSR | S_IWUSR) == 0 &&
        io_exact(fd, header, sizeof(header), 1) == 0 &&
        io_exact(fd, records, manager->count * STATE_RECORD_SIZE, 1) == 0 &&
        fsync(fd) == 0) result = 0;
    if (close(fd) != 0) result = -1;
    if (result == 0 && rename(temporary, path) != 0) result = -1;
    if (result == 0) {
        char parent[4096];
        char *slash;
        int directory_fd;
        size_t path_length = strlen(path);
        if (path_length >= sizeof(parent)) result = -1;
        else {
            (void)memcpy(parent, path, path_length + 1U);
            slash = strrchr(parent, '/');
            if (slash == NULL) (void)strcpy(parent, ".");
            else if (slash == parent) slash[1] = '\0';
            else *slash = '\0';
            directory_fd = open(parent, O_RDONLY);
            if (directory_fd < 0) result = -1;
            else {
                if (fsync(directory_fd) != 0 &&
                    errno != EINVAL && errno != ENOTSUP
#ifdef EOPNOTSUPP
                    && errno != EOPNOTSUPP
#endif
                    ) result = -1;
                close(directory_fd);
            }
        }
    }
    if (result != 0) (void)unlink(temporary);
done:
    free(records);
    return result;
}

static int load_state(const char *path, opencloud_workload_manager *manager)
{
    unsigned char header[STATE_HEADER_SIZE];
    unsigned char *records;
    struct stat st;
    uint32_t count;
    size_t i;
    int fd = open(path, O_RDONLY
#ifdef O_NOFOLLOW
                  | O_NOFOLLOW
#endif
                  );
    if (fd < 0) return errno == ENOENT ? 0 : -1;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != geteuid() || (st.st_mode & (S_IRWXG | S_IRWXO)) != 0 ||
        io_exact(fd, header, sizeof(header), 0) != 0 ||
        memcmp(header, STATE_MAGIC, sizeof(STATE_MAGIC)) != 0 ||
        get_u32(header + 8U) != STATE_VERSION ||
        get_u32(header + 16U) != STATE_RECORD_SIZE ||
        get_u32(header + 20U) != 0U) {
        close(fd);
        return -1;
    }
    count = get_u32(header + 12U);
    if (count > OPENCLOUD_WORKLOAD_MANAGER_CAPACITY ||
        st.st_size != (off_t)(STATE_HEADER_SIZE + (size_t)count * STATE_RECORD_SIZE)) {
        close(fd);
        return -1;
    }
    records = (unsigned char *)calloc(count == 0U ? 1U : count, STATE_RECORD_SIZE);
    if (records == NULL) { close(fd); return -1; }
    if (io_exact(fd, records, (size_t)count * STATE_RECORD_SIZE, 0) != 0) {
        free(records); close(fd); return -1;
    }
    close(fd);
    opencloud_workload_manager_init(manager);
    for (i = 0U; i < count; ++i) {
        const unsigned char *p = records + i * STATE_RECORD_SIZE;
        opencloud_workload_record *r = &manager->records[i];
        size_t offset = STATE_SPEC_SIZE;
        uint32_t state;
        uint32_t truncated;
        decode_spec(p, &r->spec);
        state = get_u32(p + offset); offset += 4U;
        r->exit_code = (int32_t)get_u32(p + offset); offset += 4U;
        r->submitted_at = get_u64(p + offset); offset += 8U;
        r->started_at = get_u64(p + offset); offset += 8U;
        r->finished_at = get_u64(p + offset); offset += 8U;
        r->output_size = get_u32(p + offset); offset += 4U;
        truncated = get_u32(p + offset); offset += 4U;
        if (state < OPENCLOUD_WORKLOAD_STATE_ACCEPTED ||
            state > OPENCLOUD_WORKLOAD_STATE_STOPPED ||
            r->output_size > OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY ||
            truncated > 1U ||
            opencloud_workload_validate(&r->spec) != OPENCLOUD_WORKLOAD_OK) {
            free(records); return -1;
        }
        {
            size_t previous;
            for (previous = 0U; previous < i; ++previous) {
                if (strcmp(manager->records[previous].spec.workload_id,
                           r->spec.workload_id) == 0) {
                    free(records);
                    return -1;
                }
            }
        }
        r->state = (opencloud_workload_state)state;
        r->output_truncated = (int)truncated;
        (void)memcpy(r->output, p + offset, r->output_size);
        if (r->state == OPENCLOUD_WORKLOAD_STATE_RUNNING) {
            /* Never signal a persisted PID: it may now belong to another process. */
            r->state = OPENCLOUD_WORKLOAD_STATE_FAILED;
            r->exit_code = -1;
            r->finished_at = 0U;
        }
    }
    manager->count = count;
    free(records);
    return 0;
}

static int validate_parent_directory(const char *path)
{
    char parent[4096];
    char *slash;
    struct stat st;
    size_t length;
    if (path == NULL) return -1;
    length = strlen(path);
    if (length == 0U || length >= sizeof(parent)) return -1;
    (void)memcpy(parent, path, length + 1U);
    slash = strrchr(parent, '/');
    if (slash == NULL) {
        (void)strcpy(parent, ".");
    } else if (slash == parent) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    if (stat(parent, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;
    if ((st.st_mode & (S_IWGRP | S_IWOTH)) != 0 &&
        (st.st_mode & S_ISVTX) == 0) return -1;
    return 0;
}

static int make_listener(const char *path)
{
    struct sockaddr_un address;
    int fd;
    struct stat socket_stat;
    if (path == NULL || strlen(path) == 0U || strlen(path) >= sizeof(address.sun_path) ||
        validate_parent_directory(path) != 0)
        return -1;
    (void)memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)strncpy(address.sun_path, path, sizeof(address.sun_path) - 1U);
    if (lstat(path, &socket_stat) == 0) {
        int probe;
        int probe_error;
        if (!S_ISSOCK(socket_stat.st_mode) || socket_stat.st_uid != geteuid() ||
            (socket_stat.st_mode & (S_IRWXG | S_IRWXO)) != 0) return -1;
        probe = socket(AF_UNIX, SOCK_STREAM, 0);
        if (probe < 0) return -1;
        if (connect(probe, (struct sockaddr *)&address, sizeof(address)) == 0) {
            close(probe);
            return -1;
        }
        probe_error = errno;
        close(probe);
        if (probe_error != ECONNREFUSED && probe_error != ENOENT) return -1;
        if (unlink(path) != 0) return -1;
    } else if (errno != ENOENT) return -1;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (set_cloexec(fd) != 0) { close(fd); return -1; }
    (void)umask(0077);
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) != 0) {
        close(fd);
        return -1;
    }
    if (chmod(path, S_IRUSR | S_IWUSR) != 0 || listen(fd, 16) != 0 ||
        lstat(path, &socket_stat) != 0 || !S_ISSOCK(socket_stat.st_mode) ||
        socket_stat.st_uid != geteuid() ||
        (socket_stat.st_mode & (S_IRWXG | S_IRWXO)) != 0) {
        close(fd);
        (void)unlink(path);
        return -1;
    }
    return fd;
}

static void copy_record(opencloud_workload_rpc_response *response,
                        const opencloud_workload_record *record)
{
    response->records[0] = *record;
    response->records[0].process.native_id = 0;
    response->records[0].process.active = 0;
    response->records[0].process.output_handle = -1;
    response->records[0].process.process_handle = -1;
    response->records[0].process.job_handle = -1;
    response->record_count = 1U;
}

static int handle_request(opencloud_workload_manager *manager,
                          const opencloud_workload_rpc_request *request,
                          opencloud_workload_rpc_response *response)
{
    opencloud_workload_manager_result result = OPENCLOUD_WORKLOAD_MANAGER_OK;
    const opencloud_workload_record *record;
    size_t i;
    (void)memset(response, 0, sizeof(*response));
    (void)memcpy(response->magic, RPC_MAGIC, sizeof(RPC_MAGIC));
    response->version = OPENCLOUD_WORKLOAD_RPC_VERSION;
    if (memcmp(request->magic, RPC_MAGIC, sizeof(RPC_MAGIC)) != 0 ||
        request->version != OPENCLOUD_WORKLOAD_RPC_VERSION) return -1;
    if (request->operation != OPENCLOUD_WORKLOAD_RPC_SUBMIT &&
        request->operation != OPENCLOUD_WORKLOAD_RPC_LIST &&
        (memchr(request->workload_id, '\0', sizeof(request->workload_id)) == NULL ||
         request->workload_id[0] == '\0')) {
        response->result = OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
        return 0;
    }
    switch ((opencloud_workload_rpc_operation)request->operation) {
    case OPENCLOUD_WORKLOAD_RPC_SUBMIT:
        result = opencloud_workload_manager_submit(manager, &request->spec,
                                                    monotonic_seconds());
        break;
    case OPENCLOUD_WORKLOAD_RPC_START:
        result = opencloud_workload_manager_start(manager, request->workload_id,
                                                   monotonic_seconds());
        break;
    case OPENCLOUD_WORKLOAD_RPC_STOP:
        result = opencloud_workload_manager_stop(manager, request->workload_id,
                                                  monotonic_seconds());
        break;
    case OPENCLOUD_WORKLOAD_RPC_DELETE:
        result = opencloud_workload_manager_delete(manager, request->workload_id);
        break;
    case OPENCLOUD_WORKLOAD_RPC_INSPECT:
    case OPENCLOUD_WORKLOAD_RPC_LOGS:
        record = opencloud_workload_manager_find(manager, request->workload_id);
        if (record == NULL) result = OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
        else copy_record(response, record);
        break;
    case OPENCLOUD_WORKLOAD_RPC_LIST:
        response->record_count = (uint32_t)manager->count;
        for (i = 0U; i < manager->count; ++i) {
            response->records[i] = manager->records[i];
            response->records[i].process.native_id = 0;
            response->records[i].process.active = 0;
            response->records[i].process.output_handle = -1;
            response->records[i].process.process_handle = -1;
            response->records[i].process.job_handle = -1;
        }
        break;
    default:
        result = OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
        break;
    }
    response->result = (uint32_t)result;
    return 0;
}

int opencloud_workload_supervisor_run(
    const char *socket_path, const char *state_path,
    opencloud_workload_service_continue_fn should_continue, void *context)
{
    opencloud_workload_manager *manager = NULL;
    struct sockaddr_un address;
    int listener;
    int lock_fd = -1;
    struct flock state_lock;
    char lock_path[4096];
    int dirty = 0;
    if (socket_path == NULL || state_path == NULL || should_continue == NULL ||
        strlen(socket_path) >= sizeof(address.sun_path)) return 2;
    if (snprintf(lock_path, sizeof(lock_path), "%s.lock", state_path) < 0 ||
        strlen(state_path) + 5U >= sizeof(lock_path) ||
        validate_parent_directory(state_path) != 0 ||
        validate_parent_directory(socket_path) != 0) return 2;
    manager = (opencloud_workload_manager *)calloc(1U, sizeof(*manager));
    if (manager == NULL) return 1;
    lock_fd = open(lock_path, O_RDWR | O_CREAT
#ifdef O_NOFOLLOW
                   | O_NOFOLLOW
#endif
                   , S_IRUSR | S_IWUSR);
    (void)memset(&state_lock, 0, sizeof(state_lock));
    state_lock.l_type = F_WRLCK;
    state_lock.l_whence = SEEK_SET;
    if (lock_fd < 0 || set_cloexec(lock_fd) != 0 ||
        fcntl(lock_fd, F_SETLK, &state_lock) != 0) {
        if (lock_fd >= 0) close(lock_fd);
        free(manager);
        return 1;
    }
    {
        struct stat lock_stat;
        if (fstat(lock_fd, &lock_stat) != 0 || !S_ISREG(lock_stat.st_mode) ||
            lock_stat.st_uid != geteuid() ||
            (lock_stat.st_mode & (S_IRWXG | S_IRWXO)) != 0) {
            close(lock_fd);
            free(manager);
            return 1;
        }
    }
    opencloud_workload_manager_init(manager);
    if (load_state(state_path, manager) != 0) { close(lock_fd); free(manager); return 1; }
    if (save_state(state_path, manager) != 0) { close(lock_fd); free(manager); return 1; }
    (void)signal(SIGPIPE, SIG_IGN);
    listener = make_listener(socket_path);
    if (listener < 0) { close(lock_fd); free(manager); return 1; }
    while (should_continue(context)) {
        struct pollfd pfd;
        int ready;
        size_t i;
        pfd.fd = listener; pfd.events = POLLIN; pfd.revents = 0;
        ready = poll(&pfd, 1U, 200);
        if (ready > 0 && (pfd.revents & POLLIN) != 0) {
            int client = accept(listener, NULL, NULL);
            if (client >= 0) {
                struct timeval timeout = {2, 0};
                opencloud_workload_rpc_request *request =
                    (opencloud_workload_rpc_request *)calloc(1U, sizeof(*request));
                opencloud_workload_rpc_response *response =
                    (opencloud_workload_rpc_response *)calloc(1U, sizeof(*response));
                (void)set_cloexec(client);
                (void)setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
                (void)setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
                if (request != NULL && response != NULL &&
                    io_exact(client, request, sizeof(*request), 0) == 0 &&
                    handle_request(manager, request, response) == 0) {
                    if (request->operation == OPENCLOUD_WORKLOAD_RPC_SUBMIT ||
                        request->operation == OPENCLOUD_WORKLOAD_RPC_START ||
                        request->operation == OPENCLOUD_WORKLOAD_RPC_STOP ||
                        request->operation == OPENCLOUD_WORKLOAD_RPC_DELETE) dirty = 1;
                    (void)io_exact(client, response, sizeof(*response), 1);
                }
                free(request); free(response); close(client);
            }
        }
        for (i = 0U; i < manager->count; ++i) {
            opencloud_workload_record *r = &manager->records[i];
            if (r->state == OPENCLOUD_WORKLOAD_STATE_RUNNING) {
                size_t before = r->output_size;
                int was_truncated = r->output_truncated;
                if (opencloud_workload_manager_refresh(manager, r->spec.workload_id,
                                                       monotonic_seconds()) == OPENCLOUD_WORKLOAD_MANAGER_OK) {
                    if (before != r->output_size || was_truncated != r->output_truncated ||
                        r->state != OPENCLOUD_WORKLOAD_STATE_RUNNING) dirty = 1;
                }
            }
        }
        if (dirty) {
            if (save_state(state_path, manager) != 0) {
                close(listener); (void)unlink(socket_path); close(lock_fd); free(manager); return 1;
            }
            dirty = 0;
        }
    }
    {
        size_t i;
        int shutdown_error = 0;
        for (i = 0U; i < manager->count; ++i) {
            opencloud_workload_record *record = &manager->records[i];
            if (record->state == OPENCLOUD_WORKLOAD_STATE_RUNNING) {
                opencloud_workload_manager_result stop_result =
                    opencloud_workload_manager_stop(
                        manager, record->spec.workload_id, monotonic_seconds());
                if (stop_result != OPENCLOUD_WORKLOAD_MANAGER_OK) {
                    (void)fprintf(stderr,
                        "OpenCloud: failed to stop workload '%s' during shutdown: %s (errno=%d: %s)\n",
                        record->spec.workload_id,
                        opencloud_workload_manager_result_name(stop_result),
                        errno, strerror(errno));
                    shutdown_error = 1;
                }
            }
        }
        close(listener);
        (void)unlink(socket_path);
        {
            int save_result = save_state(state_path, manager);
            int result = (shutdown_error == 0 && save_result == 0) ? 0 : 1;
            close(lock_fd);
            free(manager);
            return result;
        }
    }
}

int opencloud_workload_client_call(
    const char *socket_path, const opencloud_workload_rpc_request *request,
    opencloud_workload_rpc_response *response)
{
    struct sockaddr_un address;
    int fd;
    int result = -1;
    struct stat socket_stat;
    if (socket_path == NULL || request == NULL || response == NULL ||
        strlen(socket_path) >= sizeof(address.sun_path) ||
        lstat(socket_path, &socket_stat) != 0 || !S_ISSOCK(socket_stat.st_mode) ||
        socket_stat.st_uid != geteuid() ||
        (socket_stat.st_mode & (S_IRWXG | S_IRWXO)) != 0) return -1;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (set_cloexec(fd) != 0) { close(fd); return -1; }
    {
        struct timeval timeout = {3, 0};
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    }
    (void)memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)strncpy(address.sun_path, socket_path, sizeof(address.sun_path) - 1U);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0 &&
        io_exact(fd, (void *)request, sizeof(*request), 1) == 0 &&
        io_exact(fd, response, sizeof(*response), 0) == 0 &&
        memcmp(response->magic, RPC_MAGIC, sizeof(RPC_MAGIC)) == 0 &&
        response->version == OPENCLOUD_WORKLOAD_RPC_VERSION &&
        response->record_count <= OPENCLOUD_WORKLOAD_MANAGER_CAPACITY)
        result = 0;
    close(fd);
    return result;
}
