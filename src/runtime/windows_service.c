#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include "opencloud/windows_service.h"
#include "opencloud/workload_service.h"

#include <windows.h>
#include <winsvc.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static SERVICE_STATUS_HANDLE g_status_handle;
static SERVICE_STATUS g_status;
static HANDLE g_stop_event;
static wchar_t *g_service_name;
static char *g_pipe_path;
static char *g_state_path;

static wchar_t *to_wide(const char *value)
{
    int count;
    wchar_t *result;
    if (value == NULL) return NULL;
    count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, NULL, 0);
    if (count <= 0) return NULL;
    result = (wchar_t *)calloc((size_t)count, sizeof(wchar_t));
    if (result == NULL) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1,
                            result, count) != count) {
        free(result);
        return NULL;
    }
    return result;
}

static int valid_service_name(const wchar_t *name)
{
    const wchar_t *p;
    if (name == NULL || *name == L'\\0') return 0;
    for (p = name; *p != L'\\0'; ++p) {
        if (!((*p >= L'A' && *p <= L'Z') || (*p >= L'a' && *p <= L'z') ||
              (*p >= L'0' && *p <= L'9') || *p == L'_' || *p == L'-' || *p == L'.')) return 0;
    }
    return 1;
}

static char *copy_string(const char *value)
{
    size_t n;
    char *copy;
    if (value == NULL) return NULL;
    n = strlen(value) + 1U;
    copy = (char *)malloc(n);
    if (copy != NULL) memcpy(copy, value, n);
    return copy;
}

static int continue_service(void *context)
{
    HANDLE event = (HANDLE)context;
    return WaitForSingleObject(event, 0U) == WAIT_TIMEOUT;
}

static void report_status(DWORD state, DWORD win32_exit, DWORD checkpoint,
                          DWORD wait_hint)
{
    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwCurrentState = state;
    g_status.dwWin32ExitCode = win32_exit;
    g_status.dwServiceSpecificExitCode = 0U;
    g_status.dwCheckPoint = checkpoint;
    g_status.dwWaitHint = wait_hint;
    g_status.dwControlsAccepted = state == SERVICE_RUNNING
        ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN : 0U;
    if (g_status_handle != NULL)
        (void)SetServiceStatus(g_status_handle, &g_status);
}

static DWORD WINAPI service_control(DWORD control, DWORD event_type,
                                    LPVOID event_data, LPVOID context)
{
    (void)event_type;
    (void)event_data;
    (void)context;
    if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
        report_status(SERVICE_STOP_PENDING, NO_ERROR, 1U, 20000U);
        if (g_stop_event != NULL) (void)SetEvent(g_stop_event);
        return NO_ERROR;
    }
    if (control == SERVICE_CONTROL_INTERROGATE) {
        if (g_status_handle != NULL) (void)SetServiceStatus(g_status_handle, &g_status);
        return NO_ERROR;
    }
    return ERROR_CALL_NOT_IMPLEMENTED;
}

static VOID WINAPI service_main(DWORD argc, LPWSTR *argv)
{
    int result;
    (void)argc;
    (void)argv;
    g_status_handle = RegisterServiceCtrlHandlerExW(g_service_name,
                                                    service_control, NULL);
    if (g_status_handle == NULL) return;
    report_status(SERVICE_START_PENDING, NO_ERROR, 1U, 10000U);
    g_stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (g_stop_event == NULL) {
        report_status(SERVICE_STOPPED, GetLastError(), 0U, 0U);
        return;
    }
    report_status(SERVICE_RUNNING, NO_ERROR, 0U, 0U);
    result = opencloud_workload_supervisor_run(g_pipe_path, g_state_path,
                                               continue_service, g_stop_event);
    CloseHandle(g_stop_event);
    g_stop_event = NULL;
    report_status(SERVICE_STOPPED, result == 0 ? NO_ERROR : ERROR_SERVICE_SPECIFIC_ERROR,
                  0U, 0U);
}

int opencloud_windows_service_run(const char *service_name,
    const char *pipe_path, const char *state_path)
{
    SERVICE_TABLE_ENTRYW table[2];
    int result = 1;
    g_service_name = to_wide(service_name);
    g_pipe_path = copy_string(pipe_path);
    g_state_path = copy_string(state_path);
    if (g_service_name == NULL || !valid_service_name(g_service_name) || g_pipe_path == NULL || g_state_path == NULL)
        goto done;
    table[0].lpServiceName = g_service_name;
    table[0].lpServiceProc = service_main;
    table[1].lpServiceName = NULL;
    table[1].lpServiceProc = NULL;
    result = StartServiceCtrlDispatcherW(table) ? 0 : 1;
done:
    free(g_service_name);
    free(g_pipe_path);
    free(g_state_path);
    g_service_name = NULL;
    g_pipe_path = NULL;
    g_state_path = NULL;
    return result;
}

static wchar_t *quote_argument(const wchar_t *value)
{
    size_t length = wcslen(value), i, needed = 3U;
    wchar_t *out, *p;
    size_t slashes = 0U;
    for (i = 0U; i < length; ++i) {
        if (value[i] == L'\\') { ++slashes; continue; }
        needed += value[i] == L'"' ? slashes * 2U + 2U : slashes + 1U;
        slashes = 0U;
    }
    needed += slashes * 2U;
    out = (wchar_t *)calloc(needed, sizeof(wchar_t));
    if (out == NULL) return NULL;
    p = out; *p++ = L'"'; slashes = 0U;
    for (i = 0U; i < length; ++i) {
        if (value[i] == L'\\') { ++slashes; continue; }
        if (value[i] == L'"') {
            size_t n;
            for (n = 0U; n < slashes * 2U + 1U; ++n) *p++ = L'\\';
            *p++ = L'"';
        } else {
            size_t n;
            for (n = 0U; n < slashes; ++n) *p++ = L'\\';
            *p++ = value[i];
        }
        slashes = 0U;
    }
    for (i = 0U; i < slashes * 2U; ++i) *p++ = L'\\';
    *p++ = L'"'; *p = L'\0';
    return out;
}

int opencloud_windows_service_install(const char *service_name,
    const char *display_name, const char *pipe_path, const char *state_path)
{
    wchar_t executable[32768];
    wchar_t *name = to_wide(service_name), *display = to_wide(display_name);
    wchar_t *pipe = to_wide(pipe_path), *state = to_wide(state_path);
    wchar_t *qexe = NULL, *qpipe = NULL, *qstate = NULL, *command = NULL;
    SC_HANDLE manager = NULL, service = NULL;
    SERVICE_FAILURE_ACTIONSW failures;
    SC_ACTION actions[3];
    SERVICE_SID_INFO sid_info;
    DWORD length;
    int result = 1;
    if (!name || !display || !pipe || !state || !valid_service_name(name)) goto done;
    length = GetModuleFileNameW(NULL, executable, (DWORD)(sizeof(executable)/sizeof(executable[0])));
    if (length == 0U || length >= sizeof(executable)/sizeof(executable[0])) goto done;
    qexe = quote_argument(executable);
    qpipe = quote_argument(pipe);
    qstate = quote_argument(state);
    if (!qexe || !qpipe || !qstate) goto done;
    {
        size_t n = wcslen(qexe)+wcslen(name)+wcslen(qpipe)+wcslen(qstate)+64U;
        command = (wchar_t *)calloc(n, sizeof(wchar_t));
        if (!command) goto done;
        (void)swprintf(command,n,L"%ls workload service run --name %ls --socket %ls --state %ls",
                       qexe,name,qpipe,qstate);
    }
    manager = OpenSCManagerW(NULL,NULL,SC_MANAGER_CREATE_SERVICE);
    if (!manager) goto done;
    service = CreateServiceW(manager,name,display,SERVICE_ALL_ACCESS,
        SERVICE_WIN32_OWN_PROCESS,SERVICE_DEMAND_START,SERVICE_ERROR_NORMAL,
        command,L"NT AUTHORITY\\LocalService",NULL,NULL,NULL,NULL);
    if (!service) goto done;
    sid_info.dwServiceSidType = SERVICE_SID_TYPE_UNRESTRICTED;
    if (!ChangeServiceConfig2W(service,SERVICE_CONFIG_SERVICE_SID_INFO,&sid_info)) {
        (void)DeleteService(service);
        goto done;
    }
    actions[0].Type=SC_ACTION_RESTART; actions[0].Delay=5000U;
    actions[1].Type=SC_ACTION_RESTART; actions[1].Delay=15000U;
    actions[2].Type=SC_ACTION_RESTART; actions[2].Delay=60000U;
    memset(&failures,0,sizeof(failures));
    failures.dwResetPeriod=86400U; failures.cActions=3U; failures.lpsaActions=actions;
    if (!ChangeServiceConfig2W(service,SERVICE_CONFIG_FAILURE_ACTIONS,&failures)) {
        (void)DeleteService(service);
        goto done;
    }
    result=0;
done:
    if(service)CloseServiceHandle(service);
    if(manager)CloseServiceHandle(manager);
    free(name);free(display);free(pipe);free(state);
    free(qexe);free(qpipe);free(qstate);free(command);
    return result;
}

int opencloud_windows_service_uninstall(const char *service_name)
{
    wchar_t *name=to_wide(service_name);
    SC_HANDLE manager=NULL,service=NULL;
    SERVICE_STATUS status;
    ULONGLONG deadline;
    int result=1;
    if(!name || !valid_service_name(name)){free(name);return 1;}
    manager=OpenSCManagerW(NULL,NULL,SC_MANAGER_CONNECT);
    if(!manager)goto done;
    service=OpenServiceW(manager,name,SERVICE_STOP|SERVICE_QUERY_STATUS|DELETE);
    if(!service)goto done;
    if(ControlService(service,SERVICE_CONTROL_STOP,&status)||
       GetLastError()==ERROR_SERVICE_NOT_ACTIVE){
        deadline=GetTickCount64()+20000U;
        do{
            if(!QueryServiceStatus(service,&status))goto done;
            if(status.dwCurrentState==SERVICE_STOPPED)break;
            Sleep(100U);
        }while(GetTickCount64()<deadline);
        if(status.dwCurrentState!=SERVICE_STOPPED)goto done;
    }
    if(!DeleteService(service))goto done;
    result=0;
done:
    if(service)CloseServiceHandle(service);
    if(manager)CloseServiceHandle(manager);
    free(name);
    return result;
}
