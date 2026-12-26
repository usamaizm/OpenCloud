#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include "opencloud/workload_service.h"

#include <windows.h>
#include <sddl.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
#include <aclapi.h>
#include <stdlib.h>
#include <string.h>

#define STATE_VERSION 2U
#define STATE_MAGIC "OCLDWS2"
#define RPC_MAGIC "OCLDWR1"
#define STATE_HEADER_SIZE 24U
#define STATE_SPEC_SIZE (4U + OPENCLOUD_WORKLOAD_ID_SIZE + OPENCLOUD_WORKLOAD_PATH_SIZE + OPENCLOUD_WORKLOAD_PATH_SIZE + 4U + (OPENCLOUD_WORKLOAD_MAX_ARGS * OPENCLOUD_WORKLOAD_ARG_SIZE) + 4U + 8U)
#define STATE_RECORD_SIZE (STATE_SPEC_SIZE + 4U + 4U + 8U + 8U + 8U + 4U + 4U + OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY)

static wchar_t *wide(const char *value)
{
    int n;
    wchar_t *result;
    if (value == NULL) return NULL;
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, NULL, 0);
    if (n <= 0) return NULL;
    result = (wchar_t *)calloc((size_t)n, sizeof(wchar_t));
    if (result == NULL) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, result, n) != n) {
        free(result);
        return NULL;
    }
    return result;
}

static int is_local_pipe(const wchar_t *name)
{
    return name != NULL &&
        wcsncmp(name, L"\\\\.\\pipe\\", 9U) == 0 &&
        name[9] != L'\0';
}

static int security_attributes(SECURITY_ATTRIBUTES *sa, PSECURITY_DESCRIPTOR *descriptor)
{
    HANDLE token=NULL;
    DWORD needed=0U;
    TOKEN_USER *user=NULL;
    LPWSTR sid_text=NULL;
    wchar_t sddl[512];
    int result=-1;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))goto done;
    (void)GetTokenInformation(token,TokenUser,NULL,0U,&needed);
    if(needed==0U)goto done;
    user=(TOKEN_USER *)malloc(needed);
    if(!user||!GetTokenInformation(token,TokenUser,user,needed,&needed))goto done;
    if(!ConvertSidToStringSidW(user->User.Sid,&sid_text))goto done;
    if(swprintf(sddl,512U,L"O:%lsD:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;%ls)",
                sid_text,sid_text)<0)goto done;
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl,SDDL_REVISION_1,descriptor,NULL))goto done;
    sa->nLength=sizeof(*sa);
    sa->lpSecurityDescriptor=*descriptor;
    sa->bInheritHandle=FALSE;
    result=0;
done:
    if(sid_text)LocalFree(sid_text);
    if(user)free(user);
    if(token)CloseHandle(token);
    return result;
}

static int read_exact(HANDLE h, void *buffer, DWORD length)
{
    BYTE *p=(BYTE *)buffer;
    DWORD offset=0U;
    ULONGLONG started=GetTickCount64();
    while(offset<length){
        DWORD available=0U,n=0U;
        if(!PeekNamedPipe(h,NULL,0U,NULL,&available,NULL))return -1;
        if(available==0U){
            if(GetTickCount64()-started>5000U)return -1;
            Sleep(5U);
            continue;
        }
        if(available>length-offset)available=length-offset;
        if(!ReadFile(h,p+offset,available,&n,NULL)||n==0U)return -1;
        offset+=n;
    }
    return 0;
}

static int write_exact(HANDLE h, const void *buffer, DWORD length)
{
    const BYTE *p=(const BYTE *)buffer;
    DWORD offset=0U;
    ULONGLONG started=GetTickCount64();
    while(offset<length){
        DWORD n=0U;
        if(!WriteFile(h,p+offset,length-offset,&n,NULL)){
            if(GetLastError()!=ERROR_NO_DATA||GetTickCount64()-started>5000U)return -1;
            Sleep(5U);
            continue;
        }
        if(n==0U){
            if(GetTickCount64()-started>5000U)return -1;
            Sleep(5U);
            continue;
        }
        offset+=n;
    }
    return 0;
}

static void put32(BYTE *p, uint32_t v)
{
    p[0]=(BYTE)v; p[1]=(BYTE)(v>>8U); p[2]=(BYTE)(v>>16U); p[3]=(BYTE)(v>>24U);
}
static uint32_t get32(const BYTE *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8U) |
           ((uint32_t)p[2]<<16U) | ((uint32_t)p[3]<<24U);
}
static void put64(BYTE *p, uint64_t v)
{
    unsigned int i; for(i=0U;i<8U;++i)p[i]=(BYTE)(v>>(i*8U));
}
static uint64_t get64(const BYTE *p)
{
    uint64_t v=0U; unsigned int i; for(i=0U;i<8U;++i)v|=(uint64_t)p[i]<<(i*8U); return v;
}
static uint64_t now_seconds(void) { return GetTickCount64()/1000U; }

static void encode_spec(BYTE *p, const opencloud_workload_spec *s)
{
    size_t o=0U;
    put32(p+o,s->version);o+=4U;
    memcpy(p+o,s->workload_id,sizeof(s->workload_id));o+=sizeof(s->workload_id);
    memcpy(p+o,s->executable,sizeof(s->executable));o+=sizeof(s->executable);
    memcpy(p+o,s->working_directory,sizeof(s->working_directory));o+=sizeof(s->working_directory);
    put32(p+o,s->argument_count);o+=4U;
    memcpy(p+o,s->arguments,sizeof(s->arguments));o+=sizeof(s->arguments);
    put32(p+o,s->cpu_time_limit_seconds);o+=4U;
    put64(p+o,s->memory_limit_bytes);
}
static void decode_spec(const BYTE *p, opencloud_workload_spec *s)
{
    size_t o=0U; memset(s,0,sizeof(*s));
    s->version=get32(p+o);o+=4U;
    memcpy(s->workload_id,p+o,sizeof(s->workload_id));o+=sizeof(s->workload_id);
    memcpy(s->executable,p+o,sizeof(s->executable));o+=sizeof(s->executable);
    memcpy(s->working_directory,p+o,sizeof(s->working_directory));o+=sizeof(s->working_directory);
    s->argument_count=get32(p+o);o+=4U;
    memcpy(s->arguments,p+o,sizeof(s->arguments));o+=sizeof(s->arguments);
    s->cpu_time_limit_seconds=get32(p+o);o+=4U;
    s->memory_limit_bytes=get64(p+o);
}

static int validate_private_file(HANDLE file)
{
    HANDLE token=NULL;
    DWORD needed=0U;
    TOKEN_USER *user=NULL;
    PSID owner=NULL,system_sid=NULL,admins_sid=NULL,owner_rights_sid=NULL;
    PACL dacl=NULL;
    PSECURITY_DESCRIPTOR descriptor=NULL;
    BOOL present=FALSE,defaulted=FALSE;
    ACL_SIZE_INFORMATION acl_info;
    DWORD i;
    int result=-1;
    if(GetSecurityInfo(file,SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION|DACL_SECURITY_INFORMATION,
        &owner,NULL,&dacl,NULL,&descriptor)!=ERROR_SUCCESS)goto done;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))goto done;
    (void)GetTokenInformation(token,TokenUser,NULL,0U,&needed);
    if(needed==0U)goto done;
    user=(TOKEN_USER *)malloc(needed);
    if(!user||!GetTokenInformation(token,TokenUser,user,needed,&needed))goto done;
    if(owner==NULL||!EqualSid(owner,user->User.Sid))goto done;
    if(!GetSecurityDescriptorDacl(descriptor,&present,&dacl,&defaulted)||
       !present||dacl==NULL||
       !GetAclInformation(dacl,&acl_info,sizeof(acl_info),AclSizeInformation))goto done;
    if(!ConvertStringSidToSidW(L"S-1-5-18",&system_sid)||
       !ConvertStringSidToSidW(L"S-1-5-32-544",&admins_sid)||
       !ConvertStringSidToSidW(L"S-1-3-4",&owner_rights_sid))goto done;
    for(i=0U;i<acl_info.AceCount;++i){
        void *ace=NULL;
        ACCESS_ALLOWED_ACE *allowed;
        PSID sid;
        if(!GetAce(dacl,i,&ace))goto done;
        if(((ACE_HEADER *)ace)->AceType!=ACCESS_ALLOWED_ACE_TYPE)goto done;
        allowed=(ACCESS_ALLOWED_ACE *)ace;
        sid=(PSID)&allowed->SidStart;
        if(!EqualSid(sid,user->User.Sid)&&!EqualSid(sid,system_sid)&&
           !EqualSid(sid,admins_sid)&&!EqualSid(sid,owner_rights_sid))goto done;
    }
    result=0;
done:
    if(system_sid)LocalFree(system_sid);
    if(admins_sid)LocalFree(admins_sid);
    if(owner_rights_sid)LocalFree(owner_rights_sid);
    if(descriptor)LocalFree(descriptor);
    if(user)free(user);
    if(token)CloseHandle(token);
    return result;
}

static int save_state(const wchar_t *path, const opencloud_workload_manager *m,
                      SECURITY_ATTRIBUTES *sa)
{
    BYTE *data;
    size_t total=STATE_HEADER_SIZE+(size_t)m->count*STATE_RECORD_SIZE;
    size_t i;
    wchar_t *temporary;
    wchar_t suffix[64];
    HANDLE file;
    DWORD written;
    int ok=0;
    temporary=(wchar_t *)calloc(wcslen(path)+64U,sizeof(wchar_t));
    data=(BYTE *)calloc(total==0U?1U:total,1U);
    if(!temporary||!data){free(temporary);free(data);return -1;}
    swprintf(suffix,64U,L".tmp.%lu.%llu",(unsigned long)GetCurrentProcessId(),(unsigned long long)GetTickCount64());
    swprintf(temporary,wcslen(path)+64U,L"%ls%ls",path,suffix);
    memcpy(data,STATE_MAGIC,8U);
    put32(data+8U,STATE_VERSION);put32(data+12U,(uint32_t)m->count);
    put32(data+16U,STATE_RECORD_SIZE);put32(data+20U,0U);
    for(i=0U;i<m->count;++i){
        const opencloud_workload_record *r=&m->records[i];
        BYTE *p=data+STATE_HEADER_SIZE+i*STATE_RECORD_SIZE;
        size_t o=STATE_SPEC_SIZE;
        if(r->output_size>OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY)goto done;
        encode_spec(p,&r->spec);
        put32(p+o,(uint32_t)r->state);o+=4U;
        put32(p+o,(uint32_t)(int32_t)r->exit_code);o+=4U;
        put64(p+o,r->submitted_at);o+=8U;put64(p+o,r->started_at);o+=8U;
        put64(p+o,r->finished_at);o+=8U;put32(p+o,(uint32_t)r->output_size);o+=4U;
        put32(p+o,(uint32_t)(r->output_truncated!=0));o+=4U;
        memcpy(p+o,r->output,r->output_size);
    }
    file=CreateFileW(temporary,GENERIC_WRITE,0,sa,CREATE_NEW,
                     FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(file==INVALID_HANDLE_VALUE)goto done;
    ok=WriteFile(file,data,(DWORD)total,&written,NULL)&&written==(DWORD)total&&FlushFileBuffers(file);
    if(!CloseHandle(file))ok=0;
    if(ok)ok=MoveFileExW(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
done:
    if(!ok)DeleteFileW(temporary);
    free(temporary);free(data);return ok?0:-1;
}

static int load_state(const wchar_t *path, opencloud_workload_manager *m)
{
    HANDLE file;
    DWORD size,got;
    LARGE_INTEGER file_size;
    BYTE *data;
    size_t i;
    file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                     FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(file==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND?0:-1;
    {
        BY_HANDLE_FILE_INFORMATION info;
        if(!GetFileInformationByHandle(file,&info)||
           (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))!=0U||
           validate_private_file(file)!=0){
            CloseHandle(file);return -1;
        }
    }
    if(!GetFileSizeEx(file,&file_size)||
       file_size.QuadPart<(LONGLONG)STATE_HEADER_SIZE||
       file_size.QuadPart>(LONGLONG)(STATE_HEADER_SIZE+
           OPENCLOUD_WORKLOAD_MANAGER_CAPACITY*STATE_RECORD_SIZE)){
        CloseHandle(file);return -1;
    }
    size=(DWORD)file_size.QuadPart;
    data=(BYTE *)malloc(size);
    if(!data){CloseHandle(file);return -1;}
    if(!ReadFile(file,data,size,&got,NULL)||got!=size){free(data);CloseHandle(file);return -1;}
    CloseHandle(file);
    if(memcmp(data,STATE_MAGIC,8U)!=0||get32(data+8U)!=STATE_VERSION||
       get32(data+16U)!=STATE_RECORD_SIZE||get32(data+20U)!=0U){
        free(data);return -1;
    }
    {
        uint32_t count=get32(data+12U);
        if(count>OPENCLOUD_WORKLOAD_MANAGER_CAPACITY||
           size!=STATE_HEADER_SIZE+(size_t)count*STATE_RECORD_SIZE){free(data);return -1;}
        opencloud_workload_manager_init(m);
        for(i=0U;i<count;++i){
            const BYTE *p=data+STATE_HEADER_SIZE+i*STATE_RECORD_SIZE;
            opencloud_workload_record *r=&m->records[i];
            size_t o=STATE_SPEC_SIZE,previous;
            uint32_t state,truncated;
            decode_spec(p,&r->spec);
            state=get32(p+o);o+=4U;r->exit_code=(int32_t)get32(p+o);o+=4U;
            r->submitted_at=get64(p+o);o+=8U;r->started_at=get64(p+o);o+=8U;
            r->finished_at=get64(p+o);o+=8U;r->output_size=get32(p+o);o+=4U;
            truncated=get32(p+o);o+=4U;
            if(state<OPENCLOUD_WORKLOAD_STATE_ACCEPTED||state>OPENCLOUD_WORKLOAD_STATE_STOPPED||
               r->output_size>OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY||truncated>1U||
               opencloud_workload_validate(&r->spec)!=OPENCLOUD_WORKLOAD_OK){free(data);return -1;}
            for(previous=0U;previous<i;++previous)
                if(strcmp(m->records[previous].spec.workload_id,r->spec.workload_id)==0){free(data);return -1;}
            r->state=(opencloud_workload_state)state;r->output_truncated=(int)truncated;
            memcpy(r->output,p+o,r->output_size);
            if(r->state==OPENCLOUD_WORKLOAD_STATE_RUNNING){
                r->state=OPENCLOUD_WORKLOAD_STATE_FAILED;r->exit_code=-1;r->finished_at=0U;
            }
        }
        m->count=count;
    }
    free(data);return 0;
}

static void safe_response_record(opencloud_workload_rpc_response *response,
                                 const opencloud_workload_record *record)
{
    response->records[0]=*record;
    response->records[0].process.native_id=0;
    response->records[0].process.active=0;
    response->records[0].process.output_handle=-1;
    response->records[0].process.process_handle=-1;
    response->records[0].process.job_handle=-1;
    response->record_count=1U;
}
static int handle_request(opencloud_workload_manager *m,
                          const opencloud_workload_rpc_request *q,
                          opencloud_workload_rpc_response *r)
{
    opencloud_workload_manager_result result=OPENCLOUD_WORKLOAD_MANAGER_OK;
    const opencloud_workload_record *record;
    size_t i;
    memset(r,0,sizeof(*r));memcpy(r->magic,RPC_MAGIC,8U);r->version=OPENCLOUD_WORKLOAD_RPC_VERSION;
    if(memcmp(q->magic,RPC_MAGIC,8U)!=0||q->version!=OPENCLOUD_WORKLOAD_RPC_VERSION)return -1;
    if(q->operation!=OPENCLOUD_WORKLOAD_RPC_SUBMIT&&q->operation!=OPENCLOUD_WORKLOAD_RPC_LIST&&
       (memchr(q->workload_id,'\0',sizeof(q->workload_id))==NULL||q->workload_id[0]=='\0')){
        r->result=OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;return 0;
    }
    switch((opencloud_workload_rpc_operation)q->operation){
    case OPENCLOUD_WORKLOAD_RPC_SUBMIT:
        result=opencloud_workload_manager_submit(m,&q->spec,now_seconds());break;
    case OPENCLOUD_WORKLOAD_RPC_START:
        result=opencloud_workload_manager_start(m,q->workload_id,now_seconds());break;
    case OPENCLOUD_WORKLOAD_RPC_STOP:
        result=opencloud_workload_manager_stop(m,q->workload_id,now_seconds());break;
    case OPENCLOUD_WORKLOAD_RPC_DELETE:
        result=opencloud_workload_manager_delete(m,q->workload_id);break;
    case OPENCLOUD_WORKLOAD_RPC_INSPECT:
    case OPENCLOUD_WORKLOAD_RPC_LOGS:
        record=opencloud_workload_manager_find(m,q->workload_id);
        if(!record)result=OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
        else safe_response_record(r,record);
        break;
    case OPENCLOUD_WORKLOAD_RPC_LIST:
        r->record_count=(uint32_t)m->count;
        for(i=0U;i<m->count;++i){
            r->records[i]=m->records[i];
            r->records[i].process.native_id=0;r->records[i].process.active=0;
            r->records[i].process.output_handle=-1;r->records[i].process.process_handle=-1;
            r->records[i].process.job_handle=-1;
        }break;
    default:result=OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;break;
    }
    r->result=(uint32_t)result;return 0;
}

static int refresh_and_save(opencloud_workload_manager *manager,
                            const wchar_t *state_path,
                            SECURITY_ATTRIBUTES *sa,int force_save)
{
    size_t i;
    int dirty=force_save;
    for(i=0U;i<manager->count;++i){
        opencloud_workload_record *record=&manager->records[i];
        if(record->state==OPENCLOUD_WORKLOAD_STATE_RUNNING){
            size_t old_output=record->output_size;
            int old_truncated=record->output_truncated;
            opencloud_workload_state old_state=record->state;
            if(opencloud_workload_manager_refresh(manager,record->spec.workload_id,
                                                  now_seconds())!=OPENCLOUD_WORKLOAD_MANAGER_OK)
                return -1;
            if(record->output_size!=old_output||record->output_truncated!=old_truncated||
               record->state!=old_state)dirty=1;
        }
    }
    return dirty&&save_state(state_path,manager,sa)!=0?-1:0;
}

int opencloud_workload_supervisor_run(const char *pipe_path,const char *state_path,
    opencloud_workload_service_continue_fn should_continue,void *context)
{
    wchar_t *pipe_name=wide(pipe_path),*state_name=wide(state_path),*mutex_name=NULL;
    SECURITY_ATTRIBUTES sa;
    PSECURITY_DESCRIPTOR descriptor=NULL;
    HANDLE mutex= NULL;
    opencloud_workload_manager *manager=NULL;
    int result=1;
    int mutex_owned=0;
    size_t i;
    if(!pipe_name||!state_name||!is_local_pipe(pipe_name)||!should_continue)goto done;
    if(security_attributes(&sa,&descriptor)!=0)goto done;
    {
        unsigned long hash=2166136261UL;
        DWORD full_length;
        wchar_t *canonical_path;
        wchar_t *p;
        full_length=GetFullPathNameW(state_name,0U,NULL,NULL);
        if(full_length==0U)goto done;
        canonical_path=(wchar_t *)calloc((size_t)full_length+1U,sizeof(wchar_t));
        if(!canonical_path)goto done;
        if(GetFullPathNameW(state_name,full_length+1U,canonical_path,NULL)==0U){
            free(canonical_path);
            goto done;
        }
        for(p=canonical_path;*p;++p){
            if(*p==L'/')*p=L'\\';
        }
        (void)CharUpperBuffW(canonical_path,(DWORD)wcslen(canonical_path));
        for(p=canonical_path;*p;++p){hash^=(unsigned long)(*p);hash*=16777619UL;}
        free(canonical_path);
        mutex_name=(wchar_t *)calloc(48U,sizeof(wchar_t));
        if(!mutex_name)goto done;
        swprintf(mutex_name,48U,L"Local\\OpenCloudState-%08lx",hash);
    }
    /* A stable name serializes supervisors for the same state path. */
    mutex=CreateMutexW(&sa,FALSE,mutex_name);
    if(!mutex)goto done;
    {
        DWORD wait_result=WaitForSingleObject(mutex,0);
        if(wait_result!=WAIT_OBJECT_0&&wait_result!=WAIT_ABANDONED)goto done;
        mutex_owned=1;
    }
    manager=(opencloud_workload_manager *)calloc(1U,sizeof(*manager));
    if(!manager)goto done;
    opencloud_workload_manager_init(manager);
    if(load_state(state_name,manager)!=0||save_state(state_name,manager,&sa)!=0)goto done;
    result=0;
    while(should_continue(context)){
        int dirty=0;
        HANDLE pipe=CreateNamedPipeW(pipe_name,PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,
            1U,(DWORD)sizeof(opencloud_workload_rpc_response),
            (DWORD)sizeof(opencloud_workload_rpc_request),200U,&sa);
        if(pipe==INVALID_HANDLE_VALUE){result=1;break;}
        {
            BOOL connected=FALSE;
            while(should_continue(context)){
                if(ConnectNamedPipe(pipe,NULL)){connected=TRUE;break;}
                if(GetLastError()==ERROR_PIPE_CONNECTED){connected=TRUE;break;}
                if(GetLastError()!=ERROR_PIPE_LISTENING)break;
                if(refresh_and_save(manager,state_name,&sa,0)!=0){
                    result=1;
                    break;
                }
                Sleep(50U);
            }
            if(!connected){
                CloseHandle(pipe);
                if(result!=0)break;
                continue;
            }
        }
        {
            opencloud_workload_rpc_request *request=(opencloud_workload_rpc_request *)calloc(1U,sizeof(*request));
            opencloud_workload_rpc_response *response=(opencloud_workload_rpc_response *)calloc(1U,sizeof(*response));
            if(request&&response&&read_exact(pipe,request,(DWORD)sizeof(*request))==0&&
               handle_request(manager,request,response)==0){
                if(request->operation==OPENCLOUD_WORKLOAD_RPC_SUBMIT||
                   request->operation==OPENCLOUD_WORKLOAD_RPC_START||
                   request->operation==OPENCLOUD_WORKLOAD_RPC_STOP||
                   request->operation==OPENCLOUD_WORKLOAD_RPC_DELETE)
                    dirty=1;
                {
                    BYTE ack=0U;
                    if(write_exact(pipe,response,(DWORD)sizeof(*response))==0)
                        (void)read_exact(pipe,&ack,1U);
                }
            }
            free(request);free(response);
        }
        DisconnectNamedPipe(pipe);CloseHandle(pipe);
        if(refresh_and_save(manager,state_name,&sa,dirty)!=0){result=1;break;}
    }
    for(i=0U;i<manager->count;++i)
        if(manager->records[i].state==OPENCLOUD_WORKLOAD_STATE_RUNNING)
            (void)opencloud_workload_manager_stop(manager,manager->records[i].spec.workload_id,now_seconds());
    if(save_state(state_name,manager,&sa)!=0)result=1;
done:
    if(mutex){if(mutex_owned)ReleaseMutex(mutex);CloseHandle(mutex);}
    free(manager);free(mutex_name);free(pipe_name);free(state_name);
    if(descriptor)LocalFree(descriptor);
    return result;
}

int opencloud_workload_client_call(const char *pipe_path,
    const opencloud_workload_rpc_request *request,opencloud_workload_rpc_response *response)
{
    wchar_t *name=wide(pipe_path);
    HANDLE pipe;
    int result=-1;
    BYTE ack=0U;
    if(!name||!is_local_pipe(name)||!request||!response){free(name);return -1;}
    {
        ULONGLONG deadline=GetTickCount64()+3000U;
        pipe=INVALID_HANDLE_VALUE;
        while(GetTickCount64()<deadline){
            if(!WaitNamedPipeW(name,100U)){
                DWORD error=GetLastError();
                if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_SEM_TIMEOUT&&
                   error!=ERROR_PIPE_BUSY)break;
                Sleep(10U);
                continue;
            }
            pipe=CreateFileW(name,GENERIC_READ|GENERIC_WRITE,0,NULL,
                             OPEN_EXISTING,0,NULL);
            if(pipe!=INVALID_HANDLE_VALUE)break;
            {
                DWORD error=GetLastError();
                if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PIPE_BUSY&&
                   error!=ERROR_PIPE_NOT_CONNECTED)break;
            }
            Sleep(10U);
        }
        if(pipe!=INVALID_HANDLE_VALUE){
            if(write_exact(pipe,request,(DWORD)sizeof(*request))==0&&
               read_exact(pipe,response,(DWORD)sizeof(*response))==0&&
               memcmp(response->magic,RPC_MAGIC,8U)==0&&
               response->version==OPENCLOUD_WORKLOAD_RPC_VERSION&&
               response->record_count<=OPENCLOUD_WORKLOAD_MANAGER_CAPACITY){
                ack=0U;
                if(write_exact(pipe,&ack,1U)==0)result=0;
            }
            CloseHandle(pipe);
        }
    }
    free(name);return result;
}
