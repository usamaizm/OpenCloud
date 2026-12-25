#ifndef OPENCLOUD_AGENT_H
#define OPENCLOUD_AGENT_H

#include "opencloud/node.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*opencloud_agent_continue_fn)(void *context);
typedef void (*opencloud_agent_heartbeat_fn)(
    const opencloud_node *node,
    void *context
);

/* Runs a foreground heartbeat loop until should_continue returns zero.
 * The callback is polled at one-second intervals; no network traffic occurs.
 */
int opencloud_agent_run(
    opencloud_node *node,
    opencloud_agent_continue_fn should_continue,
    opencloud_agent_heartbeat_fn on_heartbeat,
    void *context
);

#ifdef __cplusplus
}
#endif

#endif
