#define _POSIX_C_SOURCE 200809L
#include "opencloud/workload.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static int child_limit(int resource, rlim_t value) { struct rlimit l; l.rlim_cur=value; l.rlim_max=value; return setrlimit(resource,&l); }
static void close_output(opencloud_workload_process *p) { if(p->output_handle>=0) (void)close((int)p->output_handle); p->output_handle=-1;p->process_handle=-1;p->job_handle=-1; }
opencloud_workload_result opencloud_workload_start(const opencloud_workload_spec *s, opencloud_workload_process *p) {
 pid_t child; int fds[2]; char *av[OPENCLOUD_WORKLOAD_MAX_ARGS+2U]; char *env[]={"PATH=/usr/bin:/bin","LANG=C",NULL}; uint32_t i; opencloud_workload_result v;
 if(!p) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT; v=opencloud_workload_validate(s); if(v!=OPENCLOUD_WORKLOAD_OK)return v;
 if(p->active) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
 p->output_handle=-1;
 if(pipe(fds)!=0)return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
 { int flags=fcntl(fds[0],F_GETFL,0); if(flags<0||fcntl(fds[0],F_SETFL,flags|O_NONBLOCK)<0){close(fds[0]);close(fds[1]);return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;} }
 av[0]=(char*)s->executable; for(i=0;i<s->argument_count;i++)av[i+1]=(char*)s->arguments[i]; av[s->argument_count+1]=NULL;
 child=fork(); if(child<0){close(fds[0]);close(fds[1]);return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;}
 if(child==0){struct rlimit core={0U,0U}; (void)setpgid(0,0); close(fds[0]); if(dup2(fds[1],STDOUT_FILENO)<0||dup2(fds[1],STDERR_FILENO)<0)_exit(126);close(fds[1]);
 if(setrlimit(RLIMIT_CORE,&core)!=0)_exit(126);
 if(s->cpu_time_limit_seconds&&child_limit(RLIMIT_CPU,(rlim_t)s->cpu_time_limit_seconds)!=0)_exit(126);
#ifdef RLIMIT_AS
 if(s->memory_limit_bytes&&child_limit(RLIMIT_AS,(rlim_t)s->memory_limit_bytes)!=0)_exit(126);
#else
 if(s->memory_limit_bytes)_exit(126);
#endif
 if(s->working_directory[0]&&chdir(s->working_directory)!=0)_exit(126);execve(s->executable,av,env);_exit(errno==ENOENT?127:126);}
 close(fds[1]);(void)setpgid(child,child);p->native_id=(int64_t)child;p->output_handle=(int64_t)fds[0];p->active=1;return OPENCLOUD_WORKLOAD_OK;
}
opencloud_workload_result opencloud_workload_read_output(opencloud_workload_process *p,void *b,size_t cap,size_t *n){
 ssize_t r;if(!p||!n||(!b&&cap))return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;*n=0;if(p->output_handle<0||!cap)return OPENCLOUD_WORKLOAD_OK;
 do{r=read((int)p->output_handle,b,cap);}while(r<0&&errno==EINTR);if(r>0)*n=(size_t)r;else if(r==0)close_output(p);else if(errno!=EAGAIN&&errno!=EWOULDBLOCK)return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;return OPENCLOUD_WORKLOAD_OK;
}
opencloud_workload_result opencloud_workload_poll(opencloud_workload_process *p,int *running,int *code){
 int st;pid_t r;if(!p||!running||!code)return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;if(!p->active){*running=0;return OPENCLOUD_WORKLOAD_OK;}
 do{r=waitpid((pid_t)p->native_id,&st,WNOHANG);}while(r<0&&errno==EINTR);if(r==0){*running=1;return OPENCLOUD_WORKLOAD_OK;}if(r<0)return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
 p->active=0;*running=0;*code=WIFEXITED(st)?WEXITSTATUS(st):(WIFSIGNALED(st)?128+WTERMSIG(st):255);return OPENCLOUD_WORKLOAD_OK;
}
static int signal_workload(pid_t process_id, int signal_number)
{
 if(kill(-process_id,signal_number)==0)return 0;
 /*
  * Some sandboxed hosts deny process-group signaling (EPERM) even when
  * signaling the child directly is permitted. Fall back to the leader for
  * both an absent group and a denied group operation.
  */
 if(errno!=ESRCH&&errno!=EPERM)return -1;
 if(kill(process_id,signal_number)==0||errno==ESRCH)return 0;
 return -1;
}
opencloud_workload_result opencloud_workload_stop(opencloud_workload_process *p){
 unsigned int i;int run=0,code=0;if(!p)return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;if(!p->active)return OPENCLOUD_WORKLOAD_OK;
 if(signal_workload((pid_t)p->native_id,SIGTERM)!=0)return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
 for(i=0;i<20;i++){struct timespec d={0,50000000L};if(opencloud_workload_poll(p,&run,&code)!=OPENCLOUD_WORKLOAD_OK)return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;if(!run)return OPENCLOUD_WORKLOAD_OK;(void)nanosleep(&d,NULL);}
 if(signal_workload((pid_t)p->native_id,SIGKILL)!=0)return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
 while(waitpid((pid_t)p->native_id,NULL,0)<0){if(errno==EINTR)continue;if(errno==ECHILD)break;return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;}p->active=0;return OPENCLOUD_WORKLOAD_OK;
}
