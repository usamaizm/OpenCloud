#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include "opencloud/windows_service.h"
#include "opencloud/workload_service.h"

#include <windows.h>
#include <winsvc.h>
#include <sddl.h>
#include <aclapi.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *option_value(int argc, char **argv, const char *name)
{
    int i;
    for (i = 0; i + 1 < argc; ++i)
        if (strcmp(argv[i], name) == 0) return argv[i + 1];
    return NULL;
}

static int service_host(int argc, char **argv)
{
    const char *name, *pipe, *state;
    if (argc < 4 || strcmp(argv[1], "workload") != 0 ||
        strcmp(argv[2], "service") != 0 || strcmp(argv[3], "run") != 0)
        return -1;
    name = option_value(argc, argv, "--name");
    pipe = option_value(argc, argv, "--socket");
    state = option_value(argc, argv, "--state");
    if (name == NULL || pipe == NULL || state == NULL) return 2;
    return opencloud_windows_service_run(name, pipe, state);
}

static int wait_for_state(SC_HANDLE service, DWORD wanted, DWORD timeout_ms)
{
    ULONGLONG deadline = GetTickCount64() + timeout_ms;
    SERVICE_STATUS_PROCESS status;
    DWORD needed;
    do {
        if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                                  (BYTE *)&status, sizeof(status), &needed))
            return -1;
        if (status.dwCurrentState == wanted) return 0;
        Sleep(100U);
    } while (GetTickCount64() < deadline);
    return -1;
}

int main(int argc, char **argv)
{
    char temp[MAX_PATH], directory[MAX_PATH], state[MAX_PATH];
    char pipe[128] = "\\\\.\\pipe\\OpenCloudWorkloadServiceTest";
    wchar_t wide_directory[MAX_PATH];
    PSECURITY_DESCRIPTOR descriptor = NULL;
    PACL dacl = NULL;
    SC_HANDLE manager = NULL, service = NULL;
    SERVICE_STATUS status;
    opencloud_workload_rpc_request request;
    opencloud_workload_rpc_response *response;
    FILE *file;
    int n, host_result;
    BOOL dacl_present = FALSE, dacl_defaulted = FALSE;
    if (argc > 1) {
        host_result = service_host(argc, argv);
        if (host_result >= 0) return host_result;
    }
    manager = OpenSCManagerW(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
    if (manager == NULL) {
        (void)puts("Skipping Windows Service integration test: service installation requires an elevated administrator token.");
        return 77;
    }
    CloseServiceHandle(manager);
    manager = NULL;
    assert(GetEnvironmentVariableA("ProgramData", temp, (DWORD)sizeof(temp)) != 0U);
    n = snprintf(directory, sizeof(directory), "%s\\OpenCloudServiceTest-%lu",
                 temp, (unsigned long)GetCurrentProcessId());
    assert(n > 0 && (size_t)n < sizeof(directory));
    assert(CreateDirectoryA(directory, NULL));
    n = snprintf(state, sizeof(state), "%s\\workloads.state", directory);
    assert(n > 0 && (size_t)n < sizeof(state));
    assert(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, directory, -1,
                               wide_directory, MAX_PATH) > 0);
    assert(ConvertStringSecurityDescriptorToSecurityDescriptorW(
        L"D:P(A;OICI;FA;;;LS)(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)",
        SDDL_REVISION_1, &descriptor, NULL));
    assert(GetSecurityDescriptorDacl(descriptor, &dacl_present, &dacl, &dacl_defaulted));
    assert(dacl_present && dacl != NULL);
    assert(SetNamedSecurityInfoW(wide_directory, SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        NULL, NULL, dacl, NULL) == ERROR_SUCCESS);
    LocalFree(descriptor);

    assert(opencloud_windows_service_install("OpenCloudWorkloadServiceTest",
        "OpenCloud Workload Service Test", pipe, state) == 0);
    manager = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    assert(manager != NULL);
    service = OpenServiceA(manager, "OpenCloudWorkloadServiceTest",
        SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS);
    assert(service != NULL);
    assert(StartServiceA(service, 0U, NULL));
    assert(wait_for_state(service, SERVICE_RUNNING, 20000U) == 0);

    memset(&request, 0, sizeof(request));
    memcpy(request.magic, "OCLDWR1", 8U);
    request.version = OPENCLOUD_WORKLOAD_RPC_VERSION;
    request.operation = OPENCLOUD_WORKLOAD_RPC_LIST;
    response = (opencloud_workload_rpc_response *)malloc(sizeof(*response));
    assert(response != NULL);
    assert(opencloud_workload_client_call(pipe, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(response->record_count == 0U);
    free(response);

    assert(ControlService(service, SERVICE_CONTROL_STOP, &status));
    assert(wait_for_state(service, SERVICE_STOPPED, 20000U) == 0);
    CloseServiceHandle(service);
    service = NULL;
    CloseServiceHandle(manager);
    manager = NULL;
    assert(opencloud_windows_service_uninstall("OpenCloudWorkloadServiceTest") == 0);

    file = fopen(state, "rb");
    assert(file != NULL);
    {
        char magic[8];
        assert(fread(magic, 1U, sizeof(magic), file) == sizeof(magic));
        assert(memcmp(magic, "OCLDWS2", sizeof(magic)) == 0);
    }
    assert(fclose(file) == 0);
    assert(DeleteFileA(state));
    assert(RemoveDirectoryA(directory));
    (void)puts("OpenCloud Windows Service integration tests passed.");
    return 0;
}
