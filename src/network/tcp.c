#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200112L
#endif
#include "opencloud/tcp.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <sys/select.h>
#include <sys/time.h>
#endif
#if defined(_WIN32)
typedef SOCKET oc_native_socket;
#define OC_BAD_SOCKET INVALID_SOCKET
#define oc_last_error() WSAGetLastError()
#define oc_close_socket closesocket
static INIT_ONCE oc_winsock_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK oc_winsock_initialize(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    WSADATA data;
    (void)once;
    (void)parameter;
    (void)context;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
static int oc_network_init(void)
{
    return InitOnceExecuteOnce(&oc_winsock_once, oc_winsock_initialize, NULL, NULL) != 0;
}
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
typedef int oc_native_socket;
#define OC_BAD_SOCKET (-1)
#define oc_last_error() 0
#define oc_close_socket close
static int oc_network_init(void) { return 1; }
#endif

static opencloud_socket to_public_socket(oc_native_socket socket_value)
{
    return (opencloud_socket)socket_value;
}

static oc_native_socket to_native_socket(opencloud_socket socket_value)
{
    return (oc_native_socket)socket_value;
}

static opencloud_tcp_result make_socket(const struct addrinfo *address,
                                         oc_native_socket *output)
{
    oc_native_socket value = socket(address->ai_family, address->ai_socktype,
                                    address->ai_protocol);
    if (value == OC_BAD_SOCKET) return OPENCLOUD_TCP_ERROR_SOCKET;
    *output = value;
    return OPENCLOUD_TCP_OK;
}

opencloud_tcp_result opencloud_tcp_listen(const char *host, const char *service,
                                           int backlog, opencloud_socket *listener)
{
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *current;
    oc_native_socket value = OC_BAD_SOCKET;
    opencloud_tcp_result result = OPENCLOUD_TCP_ERROR_BIND;
    int lookup;
    if (service == NULL || service[0] == '\0' || listener == NULL || backlog <= 0)
        return OPENCLOUD_TCP_ERROR_ARGUMENT;
    *listener = OPENCLOUD_INVALID_SOCKET;
    if (!oc_network_init()) return OPENCLOUD_TCP_ERROR_SOCKET;
    (void)memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;
    lookup = getaddrinfo(host, service, &hints, &addresses);
    if (lookup != 0) return OPENCLOUD_TCP_ERROR_RESOLVE;
    for (current = addresses; current != NULL; current = current->ai_next) {
        int reuse = 1;
        if (make_socket(current, &value) != OPENCLOUD_TCP_OK) continue;
        (void)setsockopt(value, SOL_SOCKET, SO_REUSEADDR,
#if defined(_WIN32)
                         (const char *)&reuse,
#else
                         &reuse,
#endif
                         (int)sizeof(reuse));
        if (bind(value, current->ai_addr, (int)current->ai_addrlen) == 0) {
            if (listen(value, backlog) == 0) {
                *listener = to_public_socket(value);
                result = OPENCLOUD_TCP_OK;
                value = OC_BAD_SOCKET;
            } else result = OPENCLOUD_TCP_ERROR_LISTEN;
            break;
        }
    }
    if (value != OC_BAD_SOCKET) oc_close_socket(value);
    freeaddrinfo(addresses);
    return result;
}

opencloud_tcp_result opencloud_tcp_accept(opencloud_socket listener,
                                           opencloud_socket *client)
{
    oc_native_socket accepted;
    if (listener == OPENCLOUD_INVALID_SOCKET || client == NULL)
        return OPENCLOUD_TCP_ERROR_ARGUMENT;
    accepted = accept(to_native_socket(listener), NULL, NULL);
    if (accepted == OC_BAD_SOCKET) return OPENCLOUD_TCP_ERROR_ACCEPT;
    *client = to_public_socket(accepted);
    return OPENCLOUD_TCP_OK;
}


uint16_t opencloud_tcp_bound_port(opencloud_socket listener)
{
    struct sockaddr_storage address;
#if defined(_WIN32)
    int address_length = (int)sizeof(address);
#else
    socklen_t address_length = (socklen_t)sizeof(address);
#endif
    char service[16];
    unsigned long port;
#if defined(_WIN32)
    const DWORD service_length = (DWORD)sizeof(service);
#else
    const socklen_t service_length = (socklen_t)sizeof(service);
#endif
    if (listener == OPENCLOUD_INVALID_SOCKET ||
        getsockname(to_native_socket(listener), (struct sockaddr *)&address,
                    &address_length) != 0 ||
        getnameinfo((struct sockaddr *)&address, address_length,
                    NULL, 0, service, service_length, NI_NUMERICSERV) != 0)
        return 0U;
    port = strtoul(service, NULL, 10);
    return (port > 0UL && port <= 65535UL) ? (uint16_t)port : 0U;
}


opencloud_tcp_result opencloud_tcp_accept_timeout(opencloud_socket listener,
    opencloud_socket *client, uint32_t timeout_ms)
{
    fd_set read_set;
    struct timeval timeout;
    int selected;
    if (listener == OPENCLOUD_INVALID_SOCKET || client == NULL)
        return OPENCLOUD_TCP_ERROR_ARGUMENT;
    FD_ZERO(&read_set);
    FD_SET(to_native_socket(listener), &read_set);
    timeout.tv_sec = (long)(timeout_ms / 1000U);
    timeout.tv_usec = (long)((timeout_ms % 1000U) * 1000U);
#if defined(_WIN32)
    selected = select(0, &read_set, NULL, NULL, &timeout);
#else
    selected = select((int)listener + 1, &read_set, NULL, NULL, &timeout);
#endif
    if (selected == 0) return OPENCLOUD_TCP_TIMEOUT;
    if (selected < 0) return OPENCLOUD_TCP_ERROR_ACCEPT;
    return opencloud_tcp_accept(listener, client);
}

opencloud_tcp_result opencloud_tcp_set_io_timeout(opencloud_socket socket_handle,
    uint32_t timeout_ms)
{
    if (socket_handle == OPENCLOUD_INVALID_SOCKET) return OPENCLOUD_TCP_ERROR_ARGUMENT;
#if defined(_WIN32)
    {
        DWORD timeout = (DWORD)timeout_ms;
        if (setsockopt(to_native_socket(socket_handle), SOL_SOCKET, SO_RCVTIMEO,
                (const char *)&timeout, (int)sizeof(timeout)) != 0 ||
            setsockopt(to_native_socket(socket_handle), SOL_SOCKET, SO_SNDTIMEO,
                (const char *)&timeout, (int)sizeof(timeout)) != 0)
            return OPENCLOUD_TCP_ERROR_SOCKET;
    }
#else
    {
        struct timeval timeout;
        timeout.tv_sec = (time_t)(timeout_ms / 1000U);
        timeout.tv_usec = (suseconds_t)((timeout_ms % 1000U) * 1000U);
        if (setsockopt(to_native_socket(socket_handle), SOL_SOCKET, SO_RCVTIMEO,
                &timeout, (socklen_t)sizeof(timeout)) != 0 ||
            setsockopt(to_native_socket(socket_handle), SOL_SOCKET, SO_SNDTIMEO,
                &timeout, (socklen_t)sizeof(timeout)) != 0)
            return OPENCLOUD_TCP_ERROR_SOCKET;
    }
#endif
    return OPENCLOUD_TCP_OK;
}

opencloud_tcp_result opencloud_tcp_connect(const char *host, const char *service,
                                            opencloud_socket *connection)
{
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *current;
    oc_native_socket value = OC_BAD_SOCKET;
    opencloud_tcp_result result = OPENCLOUD_TCP_ERROR_CONNECT;
    if (host == NULL || host[0] == '\0' || service == NULL ||
        service[0] == '\0' || connection == NULL)
        return OPENCLOUD_TCP_ERROR_ARGUMENT;
    *connection = OPENCLOUD_INVALID_SOCKET;
    if (!oc_network_init()) return OPENCLOUD_TCP_ERROR_SOCKET;
    (void)memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(host, service, &hints, &addresses) != 0)
        return OPENCLOUD_TCP_ERROR_RESOLVE;
    for (current = addresses; current != NULL; current = current->ai_next) {
        if (make_socket(current, &value) != OPENCLOUD_TCP_OK) continue;
        if (connect(value, current->ai_addr, (int)current->ai_addrlen) == 0) {
            *connection = to_public_socket(value);
            value = OC_BAD_SOCKET;
            result = OPENCLOUD_TCP_OK;
            break;
        }
        oc_close_socket(value);
        value = OC_BAD_SOCKET;
    }
    if (value != OC_BAD_SOCKET) oc_close_socket(value);
    freeaddrinfo(addresses);
    return result;
}

void opencloud_tcp_interrupt(opencloud_socket socket_handle)
{
    if (socket_handle == OPENCLOUD_INVALID_SOCKET) return;
#if defined(_WIN32)
    (void)shutdown(to_native_socket(socket_handle), SD_BOTH);
#else
    (void)shutdown(to_native_socket(socket_handle), SHUT_RDWR);
#endif
}

void opencloud_tcp_close(opencloud_socket socket_handle)
{
    if (socket_handle == OPENCLOUD_INVALID_SOCKET) return;
    oc_close_socket(to_native_socket(socket_handle));
}

const char *opencloud_tcp_result_name(opencloud_tcp_result result)
{
    switch (result) {
    case OPENCLOUD_TCP_OK: return "ok";
    case OPENCLOUD_TCP_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_TCP_ERROR_RESOLVE: return "address resolution failed";
    case OPENCLOUD_TCP_ERROR_SOCKET: return "socket initialization or creation failed";
    case OPENCLOUD_TCP_ERROR_BIND: return "bind failed";
    case OPENCLOUD_TCP_ERROR_LISTEN: return "listen failed";
    case OPENCLOUD_TCP_ERROR_CONNECT: return "connect failed";
    case OPENCLOUD_TCP_ERROR_ACCEPT: return "accept failed";
    case OPENCLOUD_TCP_TIMEOUT: return "accept timed out";
    default: return "unknown TCP error";
    }
}
