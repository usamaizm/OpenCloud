#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "opencloud/workload.h"

#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

static HANDLE handle_from_value(int64_t value)
{
    return (HANDLE)(intptr_t)value;
}

static int64_t value_from_handle(HANDLE handle)
{
    return (int64_t)(intptr_t)handle;
}

static int utf8_to_wide(const char *input, wchar_t *output, int capacity)
{
    int count;
    if (input == NULL || output == NULL || capacity <= 0) return 0;
    count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input, -1, output, capacity);
    return count > 0;
}

static int append_wchar(wchar_t *buffer, size_t capacity, size_t *used, wchar_t value)
{
    if (*used + 1U >= capacity) return 0;
    buffer[(*used)++] = value;
    buffer[*used] = L'\0';
    return 1;
}

/* Quote one argv element using the Microsoft C runtime command-line rules.
 * CreateProcess receives a command line, not an argv array; this preserves
 * embedded quotes, whitespace and trailing backslashes without invoking a shell.
 */
static int append_quoted_argument(wchar_t *buffer, size_t capacity, size_t *used,
                                  const wchar_t *argument)
{
    size_t slashes = 0U;
    const wchar_t *p;
    if (!append_wchar(buffer, capacity, used, L'"')) return 0;
    for (p = argument; ; ++p) {
        if (*p == L'\\') {
            ++slashes;
            continue;
        }
        if (*p == L'"') {
            size_t i;
            for (i = 0U; i < slashes * 2U + 1U; ++i)
                if (!append_wchar(buffer, capacity, used, L'\\')) return 0;
            if (!append_wchar(buffer, capacity, used, L'"')) return 0;
            slashes = 0U;
            continue;
        }
        if (*p == L'\0') {
            size_t i;
            for (i = 0U; i < slashes * 2U; ++i)
                if (!append_wchar(buffer, capacity, used, L'\\')) return 0;
            break;
        }
        {
            size_t i;
            for (i = 0U; i < slashes; ++i)
                if (!append_wchar(buffer, capacity, used, L'\\')) return 0;
        }
        slashes = 0U;
        if (!append_wchar(buffer, capacity, used, *p)) return 0;
    }
    return append_wchar(buffer, capacity, used, L'"');
}

static int build_environment(wchar_t *environment, size_t capacity)
{
    wchar_t windows_directory[MAX_PATH + 1U];
    size_t root_length;
    size_t needed;
    UINT directory_length = GetWindowsDirectoryW(windows_directory, MAX_PATH + 1U);
    if (directory_length == 0U || directory_length > MAX_PATH) return 0;
    root_length = wcslen(windows_directory);
    needed = root_length * 2U + 64U;
    if (needed > capacity) return 0;
    if (swprintf(environment, capacity, L"SystemRoot=%ls", windows_directory) < 0) return 0;
    {
        size_t used = wcslen(environment) + 1U;
        if (swprintf(environment + used, capacity - used,
                     L"PATH=%ls\\System32;%ls", windows_directory, windows_directory) < 0)
            return 0;
        used += wcslen(environment + used) + 1U;
        if (used >= capacity) return 0;
        environment[used] = L'\0';
    }
    return 1;
}

static void close_output(opencloud_workload_process *process)
{
    HANDLE output = handle_from_value(process->output_handle);
    if (output != NULL && output != INVALID_HANDLE_VALUE) (void)CloseHandle(output);
    process->output_handle = -1;
}

static void close_process_handles(opencloud_workload_process *process)
{
    HANDLE child = handle_from_value(process->process_handle);
    HANDLE job = handle_from_value(process->job_handle);
    if (child != NULL && child != INVALID_HANDLE_VALUE) (void)CloseHandle(child);
    if (job != NULL && job != INVALID_HANDLE_VALUE) (void)CloseHandle(job);
    process->process_handle = -1;
    process->job_handle = -1;
}

opencloud_workload_result opencloud_workload_start(
    const opencloud_workload_spec *spec, opencloud_workload_process *process)
{
    SECURITY_ATTRIBUTES security;
    HANDLE pipe_read = NULL, pipe_write = NULL, input_handle = NULL, job = NULL;
    HANDLE inherited_handles[2];
    SIZE_T attribute_bytes = 0U;
    DWORD inherited_handle_count = 2U;
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = NULL;
    int attributes_initialized = 0;
    STARTUPINFOEXW startup;
    PROCESS_INFORMATION information;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    wchar_t executable[OPENCLOUD_WORKLOAD_PATH_SIZE];
    wchar_t working_directory[OPENCLOUD_WORKLOAD_PATH_SIZE];
    wchar_t argument[OPENCLOUD_WORKLOAD_ARG_SIZE];
    wchar_t command_line[32768];
    wchar_t environment[2048];
    size_t used = 0U;
    uint32_t i;
    opencloud_workload_result validation;

    if (process == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    validation = opencloud_workload_validate(spec);
    if (validation != OPENCLOUD_WORKLOAD_OK) return validation;
    if (process->active) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    process->output_handle = -1;
    process->process_handle = -1;
    process->job_handle = -1;
    if (!utf8_to_wide(spec->executable, executable, (int)(sizeof(executable) / sizeof(executable[0]))) ||
        (spec->working_directory[0] != '\0' &&
         !utf8_to_wide(spec->working_directory, working_directory,
                       (int)(sizeof(working_directory) / sizeof(working_directory[0])))) ||
        !build_environment(environment, sizeof(environment) / sizeof(environment[0])))
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;

    command_line[0] = L'\0';
    if (!append_quoted_argument(command_line, sizeof(command_line) / sizeof(command_line[0]),
                                &used, executable))
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
    for (i = 0U; i < spec->argument_count; ++i) {
        if (!utf8_to_wide(spec->arguments[i], argument,
                          (int)(sizeof(argument) / sizeof(argument[0]))) ||
            !append_wchar(command_line, sizeof(command_line) / sizeof(command_line[0]),
                          &used, L' ') ||
            !append_quoted_argument(command_line, sizeof(command_line) / sizeof(command_line[0]),
                                    &used, argument))
            return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
    }

    (void)memset(&security, 0, sizeof(security));
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    if (!CreatePipe(&pipe_read, &pipe_write, &security, 0U) ||
        !SetHandleInformation(pipe_read, HANDLE_FLAG_INHERIT, 0U))
        goto system_error;
    input_handle = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (input_handle == INVALID_HANDLE_VALUE) { input_handle = NULL; goto system_error; }
    inherited_handles[0] = pipe_write;
    inherited_handles[1] = input_handle;

    (void)memset(&startup, 0, sizeof(startup));
    (void)memset(&information, 0, sizeof(information));
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput = pipe_write;
    startup.StartupInfo.hStdError = pipe_write;
    startup.StartupInfo.hStdInput = input_handle;

    (void)InitializeProcThreadAttributeList(NULL, inherited_handle_count, 0U, &attribute_bytes);
    if (attribute_bytes == 0U) goto system_error;
    attributes = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0U, attribute_bytes);
    if (attributes == NULL) goto system_error;
    if (!InitializeProcThreadAttributeList(attributes, inherited_handle_count, 0U, &attribute_bytes))
        goto system_error;
    attributes_initialized = 1;
    if (!UpdateProcThreadAttribute(attributes, 0U, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   inherited_handles, sizeof(inherited_handles), NULL, NULL))
        goto system_error;
    startup.lpAttributeList = attributes;

    job = CreateJobObjectW(NULL, NULL);
    if (job == NULL) goto system_error;
    (void)memset(&limits, 0, sizeof(limits));
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (spec->cpu_time_limit_seconds != 0U) {
        limits.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_PROCESS_TIME;
        limits.BasicLimitInformation.PerProcessUserTimeLimit.QuadPart =
            (LONGLONG)spec->cpu_time_limit_seconds * 10000000LL;
    }
    if (spec->memory_limit_bytes != 0U) {
        limits.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        limits.ProcessMemoryLimit = (SIZE_T)spec->memory_limit_bytes;
    }
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation,
                                 &limits, sizeof(limits)))
        goto system_error;

    if (!CreateProcessW(executable, command_line, NULL, NULL, TRUE,
                        CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT |
                        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
                        environment,
                        spec->working_directory[0] != '\0' ? working_directory : NULL,
                        &startup.StartupInfo, &information))
        goto system_error;
    if (!AssignProcessToJobObject(job, information.hProcess)) {
        (void)TerminateProcess(information.hProcess, 1U);
        (void)CloseHandle(information.hThread);
        (void)CloseHandle(information.hProcess);
        goto system_error;
    }
    if (ResumeThread(information.hThread) == (DWORD)-1) {
        (void)TerminateJobObject(job, 1U);
        (void)CloseHandle(information.hThread);
        (void)CloseHandle(information.hProcess);
        goto system_error;
    }
    (void)CloseHandle(information.hThread);
    (void)CloseHandle(pipe_write);
    pipe_write = NULL;
    (void)CloseHandle(input_handle);
    input_handle = NULL;
    (void)DeleteProcThreadAttributeList(attributes);
    (void)HeapFree(GetProcessHeap(), 0U, attributes);
    attributes = NULL;

    process->native_id = (int64_t)information.dwProcessId;
    process->process_handle = value_from_handle(information.hProcess);
    process->job_handle = value_from_handle(job);
    process->output_handle = value_from_handle(pipe_read);
    process->active = 1;
    return OPENCLOUD_WORKLOAD_OK;

system_error:
    if (attributes != NULL) {
        if (attributes_initialized) (void)DeleteProcThreadAttributeList(attributes);
        (void)HeapFree(GetProcessHeap(), 0U, attributes);
    }
    if (pipe_read != NULL) (void)CloseHandle(pipe_read);
    if (pipe_write != NULL) (void)CloseHandle(pipe_write);
    if (input_handle != NULL) (void)CloseHandle(input_handle);
    if (job != NULL) (void)CloseHandle(job);
    return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
}

opencloud_workload_result opencloud_workload_read_output(
    opencloud_workload_process *process, void *buffer, size_t capacity, size_t *received)
{
    HANDLE output;
    DWORD available = 0U, count = 0U;
    DWORD requested;
    if (process == NULL || received == NULL || (buffer == NULL && capacity != 0U))
        return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    *received = 0U;
    output = handle_from_value(process->output_handle);
    if (output == NULL || output == INVALID_HANDLE_VALUE || capacity == 0U)
        return OPENCLOUD_WORKLOAD_OK;
    if (!PeekNamedPipe(output, NULL, 0U, NULL, &available, NULL)) {
        if (GetLastError() == ERROR_BROKEN_PIPE) {
            close_output(process);
            return OPENCLOUD_WORKLOAD_OK;
        }
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    }
    if (available == 0U) return OPENCLOUD_WORKLOAD_OK;
    requested = capacity > (size_t)MAXDWORD ? MAXDWORD : (DWORD)capacity;
    if (requested > available) requested = available;
    if (!ReadFile(output, buffer, requested, &count, NULL)) {
        if (GetLastError() == ERROR_BROKEN_PIPE) {
            close_output(process);
            return OPENCLOUD_WORKLOAD_OK;
        }
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    }
    *received = (size_t)count;
    return OPENCLOUD_WORKLOAD_OK;
}

opencloud_workload_result opencloud_workload_poll(
    opencloud_workload_process *process, int *running, int *exit_code)
{
    DWORD wait_result, code = 0U;
    HANDLE child;
    if (process == NULL || running == NULL || exit_code == NULL)
        return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (!process->active) {
        *running = 0;
        return OPENCLOUD_WORKLOAD_OK;
    }
    child = handle_from_value(process->process_handle);
    wait_result = WaitForSingleObject(child, 0U);
    if (wait_result == WAIT_TIMEOUT) {
        *running = 1;
        return OPENCLOUD_WORKLOAD_OK;
    }
    if (wait_result != WAIT_OBJECT_0 || !GetExitCodeProcess(child, &code))
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    *exit_code = (int)code;
    *running = 0;
    process->active = 0;
    close_process_handles(process);
    return OPENCLOUD_WORKLOAD_OK;
}

opencloud_workload_result opencloud_workload_stop(opencloud_workload_process *process)
{
    HANDLE child, job;
    DWORD wait_result;
    if (process == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (!process->active) return OPENCLOUD_WORKLOAD_OK;
    child = handle_from_value(process->process_handle);
    job = handle_from_value(process->job_handle);
    if (job != NULL && job != INVALID_HANDLE_VALUE) {
        if (!TerminateJobObject(job, 1U)) return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    } else if (!TerminateProcess(child, 1U)) {
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    }
    wait_result = WaitForSingleObject(child, 1000U);
    if (wait_result != WAIT_OBJECT_0 && wait_result != WAIT_TIMEOUT)
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    if (wait_result == WAIT_TIMEOUT) {
        if (job != NULL && job != INVALID_HANDLE_VALUE) (void)CloseHandle(job);
        process->job_handle = -1;
        (void)TerminateProcess(child, 1U);
        wait_result = WaitForSingleObject(child, 1000U);
        if (wait_result != WAIT_OBJECT_0) return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    }
    process->active = 0;
    close_process_handles(process);
    return OPENCLOUD_WORKLOAD_OK;
}
