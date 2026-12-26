#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include "opencloud/workload_service.h"

#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct service_context {
    const char *pipe_path;
    const char *state_path;
    volatile LONG running;
    int result;
} service_context;

static int keep_running(void *context)
{
    return InterlockedCompareExchange(&((service_context *)context)->running,0,0) != 0;
}
static DWORD WINAPI service_thread(LPVOID context)
{
    service_context *service=(service_context *)context;
    service->result=opencloud_workload_supervisor_run(
        service->pipe_path,service->state_path,keep_running,service);
    return 0U;
}
static void request_init(opencloud_workload_rpc_request *request,
                         opencloud_workload_rpc_operation operation)
{
    memset(request,0,sizeof(*request));
    memcpy(request->magic,"OCLDWR1",8U);
    request->version=OPENCLOUD_WORKLOAD_RPC_VERSION;
    request->operation=(uint32_t)operation;
}
static int wait_for_service(const char *pipe_path,
                            opencloud_workload_rpc_request *request,
                            opencloud_workload_rpc_response *response)
{
    unsigned int i;
    for(i=0U;i<100U;++i){
        if(opencloud_workload_client_call(pipe_path,request,response)==0)return 0;
        Sleep(50U);
    }
    return -1;
}

int main(void)
{
    char pipe_path[160],state_path[MAX_PATH],temp_path[MAX_PATH];
    char system_dir[MAX_PATH],exe[MAX_PATH],ping[MAX_PATH];
    service_context service;
    HANDLE thread;
    opencloud_workload_rpc_request request;
    opencloud_workload_rpc_response *response;
    DWORD n;
    unsigned int i;
    int found=0;

    (void)snprintf(pipe_path,sizeof(pipe_path),"\\\\.\\pipe\\OpenCloud-Workload-%lu",
                   (unsigned long)GetCurrentProcessId());
    n=GetTempPathA(MAX_PATH,temp_path);
    assert(n>0U&&n<MAX_PATH);
    assert(GetTempFileNameA(temp_path,"ocl",0U,state_path)!=0);
    assert(DeleteFileA(state_path));
    n=GetSystemDirectoryA(system_dir,MAX_PATH);
    assert(n>0U&&n<MAX_PATH);
    (void)snprintf(exe,sizeof(exe),"%s\\whoami.exe",system_dir);
    (void)snprintf(ping,sizeof(ping),"%s\\ping.exe",system_dir);

    memset(&service,0,sizeof(service));
    service.pipe_path=pipe_path;
    service.state_path=state_path;
    InterlockedExchange(&service.running,1);
    response=(opencloud_workload_rpc_response *)calloc(1U,sizeof(*response));
    assert(response!=NULL);
    thread=CreateThread(NULL,0U,service_thread,&service,0U,NULL);
    assert(thread!=NULL);

    request_init(&request,OPENCLOUD_WORKLOAD_RPC_LIST);
    assert(wait_for_service(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);

    request_init(&request,OPENCLOUD_WORKLOAD_RPC_SUBMIT);
    opencloud_workload_spec_init(&request.spec);
    strcpy(request.spec.workload_id,"windows-whoami");
    strcpy(request.spec.executable,exe);
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);
    request_init(&request,OPENCLOUD_WORKLOAD_RPC_START);
    strcpy(request.workload_id,"windows-whoami");
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);

    request_init(&request,OPENCLOUD_WORKLOAD_RPC_INSPECT);
    strcpy(request.workload_id,"windows-whoami");
    for(i=0U;i<100U;++i){
        assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
        assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);
        if(response->records[0].state==OPENCLOUD_WORKLOAD_STATE_EXITED){found=1;break;}
        Sleep(50U);
    }
    assert(found);
    assert(response->records[0].output_size>0U);

    request_init(&request,OPENCLOUD_WORKLOAD_RPC_SUBMIT);
    opencloud_workload_spec_init(&request.spec);
    strcpy(request.spec.workload_id,"windows-stop");
    strcpy(request.spec.executable,ping);
    request.spec.argument_count=3U;
    strcpy(request.spec.arguments[0],"-n");
    strcpy(request.spec.arguments[1],"30");
    strcpy(request.spec.arguments[2],"127.0.0.1");
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);
    request_init(&request,OPENCLOUD_WORKLOAD_RPC_START);
    strcpy(request.workload_id,"windows-stop");
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);
    request_init(&request,OPENCLOUD_WORKLOAD_RPC_STOP);
    strcpy(request.workload_id,"windows-stop");
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);

    InterlockedExchange(&service.running,0);
    assert(WaitForSingleObject(thread,10000U)==WAIT_OBJECT_0);
    assert(service.result==0);
    CloseHandle(thread);

    InterlockedExchange(&service.running,1);
    thread=CreateThread(NULL,0U,service_thread,&service,0U,NULL);
    assert(thread!=NULL);
    request_init(&request,OPENCLOUD_WORKLOAD_RPC_LIST);
    assert(wait_for_service(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(response->record_count==2U);
    for(i=0U;i<response->record_count;++i){
        if(strcmp(response->records[i].spec.workload_id,"windows-whoami")==0){
            assert(response->records[i].state==OPENCLOUD_WORKLOAD_STATE_EXITED);
            assert(response->records[i].output_size>0U);
            found=1;
        }
        if(strcmp(response->records[i].spec.workload_id,"windows-stop")==0)
            assert(response->records[i].state==OPENCLOUD_WORKLOAD_STATE_STOPPED);
    }
    assert(found);
    request_init(&request,OPENCLOUD_WORKLOAD_RPC_DELETE);
    strcpy(request.workload_id,"windows-whoami");
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->result==OPENCLOUD_WORKLOAD_MANAGER_OK);
    request_init(&request,OPENCLOUD_WORKLOAD_RPC_LIST);
    assert(opencloud_workload_client_call(pipe_path,&request,response)==0);
    assert(response->record_count==1U);
    assert(strcmp(response->records[0].spec.workload_id,"windows-stop")==0);
    InterlockedExchange(&service.running,0);
    assert(WaitForSingleObject(thread,10000U)==WAIT_OBJECT_0);
    assert(service.result==0);
    CloseHandle(thread);
    {
        unsigned char header[24];
        FILE *state_file=fopen(state_path,"rb");
        assert(state_file!=NULL);
        assert(fread(header,1U,sizeof(header),state_file)==sizeof(header));
        assert(fclose(state_file)==0);
        assert(memcmp(header,"OCLDWS2",8U)==0);
        assert(header[8]==2U&&header[9]==0U&&header[10]==0U&&header[11]==0U);
        assert(header[16]==0x7cU&&header[17]==0x24U&&
               header[18]==0U&&header[19]==0U);
    }

    free(response);
    (void)DeleteFileA(state_path);
    (void)snprintf(temp_path,sizeof(temp_path),"%s.tmp",state_path);
    (void)DeleteFileA(temp_path);
    (void)puts("OpenCloud Windows workload supervisor tests passed.");
    return 0;
}
