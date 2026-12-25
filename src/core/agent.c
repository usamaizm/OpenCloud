#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "opencloud/agent.h"

#include <time.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

static void sleep_one_second(void)
{
#if defined(_WIN32)
    Sleep(1000U);
#else
    const struct timespec delay = {1, 0};
    (void)nanosleep(&delay, NULL);
#endif
}

int opencloud_agent_run(
    opencloud_node *node,
    opencloud_agent_continue_fn should_continue,
    opencloud_agent_heartbeat_fn on_heartbeat,
    void *context
)
{
    unsigned int elapsed = 0U;
    if (node == NULL || should_continue == NULL || on_heartbeat == NULL) return 2;
    if (opencloud_node_start(node) != OPENCLOUD_NODE_OK) return 2;

    while (should_continue(context) != 0) {
        if (elapsed == 0U) on_heartbeat(node, context);
        sleep_one_second();
        if (should_continue(context) == 0) break;
        ++elapsed;
        if (elapsed >= node->config.heartbeat_interval_seconds) elapsed = 0U;
    }
    if (opencloud_node_stop(node) != OPENCLOUD_NODE_OK) return 1;
    return 0;
}
