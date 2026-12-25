#ifndef OPENCLOUD_TCP_H
#define OPENCLOUD_TCP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef intptr_t opencloud_socket;
#define OPENCLOUD_INVALID_SOCKET ((opencloud_socket)-1)

typedef enum opencloud_tcp_result {
    OPENCLOUD_TCP_OK = 0,
    OPENCLOUD_TCP_ERROR_ARGUMENT,
    OPENCLOUD_TCP_ERROR_RESOLVE,
    OPENCLOUD_TCP_ERROR_SOCKET,
    OPENCLOUD_TCP_ERROR_BIND,
    OPENCLOUD_TCP_ERROR_LISTEN,
    OPENCLOUD_TCP_ERROR_CONNECT,
    OPENCLOUD_TCP_ERROR_ACCEPT,
    OPENCLOUD_TCP_TIMEOUT
} opencloud_tcp_result;

/* Blocking IPv4/IPv6 TCP helpers. Returned sockets are owned by the caller. */
opencloud_tcp_result opencloud_tcp_listen(const char *host, const char *service,
                                           int backlog, opencloud_socket *listener);
opencloud_tcp_result opencloud_tcp_accept(opencloud_socket listener,
                                           opencloud_socket *client);
/* Waits at most timeout_ms; returns ACCEPT when the interval elapses. */
opencloud_tcp_result opencloud_tcp_accept_timeout(opencloud_socket listener,
    opencloud_socket *client, uint32_t timeout_ms);
/* Applies send/receive timeouts to an accepted socket. */
opencloud_tcp_result opencloud_tcp_set_io_timeout(opencloud_socket socket_handle,
    uint32_t timeout_ms);
/* Returns the bound TCP port, including when listen() was given service "0". */
uint16_t opencloud_tcp_bound_port(opencloud_socket listener);
opencloud_tcp_result opencloud_tcp_connect(const char *host, const char *service,
                                            opencloud_socket *connection);
void opencloud_tcp_interrupt(opencloud_socket socket_handle);
/* Interrupts blocking I/O without releasing the caller-owned socket. */
void opencloud_tcp_close(opencloud_socket socket_handle);
const char *opencloud_tcp_result_name(opencloud_tcp_result result);

#ifdef __cplusplus
}
#endif
#endif
