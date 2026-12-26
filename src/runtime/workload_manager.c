#include "opencloud/workload_manager.h"

#include <string.h>
#define OUTPUT_DRAIN_CHUNK 512U

void opencloud_workload_manager_init(opencloud_workload_manager *manager)
{
    if (manager != NULL) (void)memset(manager, 0, sizeof(*manager));
}

const opencloud_workload_record *opencloud_workload_manager_find(
    const opencloud_workload_manager *manager, const char *workload_id)
{
    size_t i;
    if (manager == NULL || workload_id == NULL || workload_id[0] == '\0') return NULL;
    for (i = 0U; i < manager->count; ++i) {
        if (strcmp(manager->records[i].spec.workload_id, workload_id) == 0)
            return &manager->records[i];
    }
    return NULL;
}

opencloud_workload_manager_result opencloud_workload_manager_submit(
    opencloud_workload_manager *manager, const opencloud_workload_spec *spec,
    uint64_t now_seconds)
{
    opencloud_workload_record *record;
    if (manager == NULL || spec == NULL) return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
    if (opencloud_workload_validate(spec) != OPENCLOUD_WORKLOAD_OK)
        return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
    if (opencloud_workload_manager_find(manager, spec->workload_id) != NULL)
        return OPENCLOUD_WORKLOAD_MANAGER_ERROR_EXISTS;
    if (manager->count >= OPENCLOUD_WORKLOAD_MANAGER_CAPACITY)
        return OPENCLOUD_WORKLOAD_MANAGER_ERROR_CAPACITY;
    record = &manager->records[manager->count++];
    (void)memset(record, 0, sizeof(*record));
    record->spec = *spec;
    record->state = OPENCLOUD_WORKLOAD_STATE_ACCEPTED;
    record->submitted_at = now_seconds;
    return OPENCLOUD_WORKLOAD_MANAGER_OK;
}

opencloud_workload_manager_result opencloud_workload_manager_delete(
    opencloud_workload_manager *manager, const char *workload_id)
{
    size_t i;
    if (manager == NULL || workload_id == NULL || workload_id[0] == '\0')
        return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
    for (i = 0U; i < manager->count; ++i) {
        if (strcmp(manager->records[i].spec.workload_id, workload_id) != 0)
            continue;
        if (manager->records[i].state == OPENCLOUD_WORKLOAD_STATE_RUNNING)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE;
        if (i + 1U < manager->count) {
            memmove(&manager->records[i], &manager->records[i + 1U],
                    (manager->count - i - 1U) * sizeof(manager->records[0]));
        }
        --manager->count;
        (void)memset(&manager->records[manager->count], 0,
                     sizeof(manager->records[manager->count]));
        return OPENCLOUD_WORKLOAD_MANAGER_OK;
    }
    return OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
}

opencloud_workload_manager_result opencloud_workload_manager_start(
    opencloud_workload_manager *manager, const char *workload_id,
    uint64_t now_seconds)
{
    size_t i;
    if (manager == NULL || workload_id == NULL) return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
    for (i = 0U; i < manager->count; ++i) {
        opencloud_workload_record *record = &manager->records[i];
        opencloud_workload_result result;
        if (strcmp(record->spec.workload_id, workload_id) != 0) continue;
        if (record->state != OPENCLOUD_WORKLOAD_STATE_ACCEPTED)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE;
        result = opencloud_workload_start(&record->spec, &record->process);
        if (result != OPENCLOUD_WORKLOAD_OK) {
            record->state = OPENCLOUD_WORKLOAD_STATE_FAILED;
            record->finished_at = now_seconds;
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND;
        }
        record->state = OPENCLOUD_WORKLOAD_STATE_RUNNING;
        record->started_at = now_seconds;
        return OPENCLOUD_WORKLOAD_MANAGER_OK;
    }
    return OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
}

opencloud_workload_manager_result opencloud_workload_manager_refresh(
    opencloud_workload_manager *manager, const char *workload_id,
    uint64_t now_seconds)
{
    size_t i;
    if (manager == NULL || workload_id == NULL) return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
    for (i = 0U; i < manager->count; ++i) {
        opencloud_workload_record *record = &manager->records[i];
        int running = 0;
        int exit_code = 0;
        if (strcmp(record->spec.workload_id, workload_id) != 0) continue;
        if (record->state != OPENCLOUD_WORKLOAD_STATE_RUNNING)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE;
        if (opencloud_workload_manager_collect_output(manager, workload_id) != OPENCLOUD_WORKLOAD_MANAGER_OK)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND;
        if (opencloud_workload_poll(&record->process, &running, &exit_code) != OPENCLOUD_WORKLOAD_OK)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND;
        if (opencloud_workload_manager_collect_output(manager, workload_id) != OPENCLOUD_WORKLOAD_MANAGER_OK)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND;
        if (running == 0) {
            record->exit_code = exit_code;
            record->state = OPENCLOUD_WORKLOAD_STATE_EXITED;
            record->finished_at = now_seconds;
        }
        return OPENCLOUD_WORKLOAD_MANAGER_OK;
    }
    return OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
}

opencloud_workload_manager_result opencloud_workload_manager_stop(
    opencloud_workload_manager *manager, const char *workload_id,
    uint64_t now_seconds)
{
    size_t i;
    if (manager == NULL || workload_id == NULL) return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
    for (i = 0U; i < manager->count; ++i) {
        opencloud_workload_record *record = &manager->records[i];
        int output_error = 0;
        if (strcmp(record->spec.workload_id, workload_id) != 0) continue;
        if (record->state == OPENCLOUD_WORKLOAD_STATE_ACCEPTED) {
            record->state = OPENCLOUD_WORKLOAD_STATE_STOPPED;
            record->finished_at = now_seconds;
            return OPENCLOUD_WORKLOAD_MANAGER_OK;
        }
        if (record->state != OPENCLOUD_WORKLOAD_STATE_RUNNING)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE;

        /* A broken log pipe must never prevent termination of the workload. */
        if (opencloud_workload_manager_collect_output(manager, workload_id) !=
            OPENCLOUD_WORKLOAD_MANAGER_OK) output_error = 1;
        if (opencloud_workload_stop(&record->process) != OPENCLOUD_WORKLOAD_OK)
            return OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND;
        if (opencloud_workload_manager_collect_output(manager, workload_id) !=
            OPENCLOUD_WORKLOAD_MANAGER_OK) output_error = 1;

        record->state = OPENCLOUD_WORKLOAD_STATE_STOPPED;
        record->finished_at = now_seconds;
        return output_error ? OPENCLOUD_WORKLOAD_MANAGER_ERROR_OUTPUT
                            : OPENCLOUD_WORKLOAD_MANAGER_OK;
    }
    return OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
}

opencloud_workload_manager_result opencloud_workload_manager_collect_output(opencloud_workload_manager *m,const char *id){
 size_t i;unsigned char buf[OUTPUT_DRAIN_CHUNK];if(!m||!id)return OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT;
 for(i=0;i<m->count;i++){opencloud_workload_record *r=&m->records[i];if(strcmp(r->spec.workload_id,id))continue;
 if(r->state!=OPENCLOUD_WORKLOAD_STATE_RUNNING)return OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE;
 for(;;){size_t n=0,room;opencloud_workload_result output_result=opencloud_workload_read_output(&r->process,buf,sizeof(buf),&n);if(output_result!=OPENCLOUD_WORKLOAD_OK)return OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND;if(!n)break;
 room=OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY-r->output_size;if(n>room){if(room)memcpy(r->output+r->output_size,buf,room);r->output_size+=room;r->output_truncated=1;}else{memcpy(r->output+r->output_size,buf,n);r->output_size+=n;}}
 return OPENCLOUD_WORKLOAD_MANAGER_OK;}return OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND;
}

const char *opencloud_workload_state_name(opencloud_workload_state state)
{
    switch (state) {
    case OPENCLOUD_WORKLOAD_STATE_UNUSED: return "unused";
    case OPENCLOUD_WORKLOAD_STATE_ACCEPTED: return "accepted";
    case OPENCLOUD_WORKLOAD_STATE_RUNNING: return "running";
    case OPENCLOUD_WORKLOAD_STATE_EXITED: return "exited";
    case OPENCLOUD_WORKLOAD_STATE_FAILED: return "failed";
    case OPENCLOUD_WORKLOAD_STATE_STOPPED: return "stopped";
    default: return "unknown";
    }
}

const char *opencloud_workload_manager_result_name(opencloud_workload_manager_result result)
{
    switch (result) {
    case OPENCLOUD_WORKLOAD_MANAGER_OK: return "ok";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_EXISTS: return "workload already exists";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND: return "workload not found";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_CAPACITY: return "manager capacity reached";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE: return "invalid workload state";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND: return "workload backend error";
    case OPENCLOUD_WORKLOAD_MANAGER_ERROR_OUTPUT: return "workload output capture error";
    default: return "unknown manager error";
    }
}
