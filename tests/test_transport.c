#include "opencloud/identity.h"
#include "opencloud/protocol.h"
#include "opencloud/tcp.h"
#include "opencloud/transport.h"

#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

static void append_file(FILE *output, const char *path)
{
    FILE *input = fopen(path, "rb");
    char buffer[4096];
    size_t count;
    assert(input != NULL);
    while ((count = fread(buffer, 1U, sizeof(buffer), input)) > 0U)
        assert(fwrite(buffer, 1U, count, output) == count);
    assert(ferror(input) == 0);
    (void)fclose(input);
}

typedef struct server_args {
    opencloud_socket listener;
    const char *identity_dir;
    const char *peer_bundle;
    char *authenticated_fingerprint;
    const char *expected_fingerprint;
    int result;
} server_args;

static void *server_main(void *opaque)
{
    server_args *args = (server_args *)opaque;
    opencloud_tls_channel channel = {0};
    opencloud_message message;
    char payload[64] = {0};
    opencloud_socket accepted = OPENCLOUD_INVALID_SOCKET;
    args->result = (int)opencloud_tcp_accept(args->listener, &accepted);
    if (args->result == (int)OPENCLOUD_TCP_OK)
        args->result = (int)opencloud_tls_channel_accept_bundle(
            &channel, (intptr_t)accepted, args->identity_dir,
            args->peer_bundle, args->authenticated_fingerprint,
            OPENCLOUD_IDENTITY_FINGERPRINT_MAX);
    if (args->result == (int)OPENCLOUD_TRANSPORT_OK) {
        if (strcmp(args->authenticated_fingerprint, args->expected_fingerprint) != 0)
            args->result = (int)OPENCLOUD_TRANSPORT_ERROR_PEER;
        else args->result = (int)opencloud_protocol_receive(
            &channel, &message, payload, sizeof(payload));
        if (args->result == (int)OPENCLOUD_TRANSPORT_OK &&
            (message.type != 7U || message.payload_length != 12U ||
             memcmp(payload, "hello, node!", 12U) != 0))
            args->result = (int)OPENCLOUD_TRANSPORT_ERROR_PEER;
        opencloud_tls_channel_close(&channel);
    }
    opencloud_tcp_close(accepted);
    return NULL;
}

int main(void)
{
    (void)signal(SIGPIPE, SIG_IGN);
    const char *a_dir = "opencloud-tls-a";
    const char *b_dir = "opencloud-tls-b";
    const char *extra_dir = "opencloud-tls-extra";
    const char *extra_cert = "opencloud-tls-extra/node-cert.pem";
    const char *bundle_path = "opencloud-tls-bundle.pem";
    const char *a_cert = "opencloud-tls-a/node-cert.pem";
    const char *b_cert = "opencloud-tls-b/node-cert.pem";
    char a_fp[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    char b_fp[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    opencloud_socket listener = OPENCLOUD_INVALID_SOCKET;
    opencloud_socket connection = OPENCLOUD_INVALID_SOCKET;
    char service[16];
    uint16_t port;
    pthread_t server_thread;
    server_args args;
    opencloud_tls_channel client = {0};

    (void)mkdir(a_dir, 0700);
    (void)mkdir(b_dir, 0700);
    (void)mkdir(extra_dir, 0700);
    assert(opencloud_identity_create(a_dir, "test-node-a") == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_create(b_dir, "test-node-b") == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_create(extra_dir, "test-node-extra") == OPENCLOUD_IDENTITY_OK);
    {
        FILE *bundle = fopen(bundle_path, "wb");
        assert(bundle != NULL);
        append_file(bundle, a_cert);
        append_file(bundle, extra_cert);
        (void)fclose(bundle);
    }
    assert(opencloud_identity_fingerprint(a_dir, a_fp, sizeof(a_fp)) == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_fingerprint(b_dir, b_fp, sizeof(b_fp)) == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_tcp_listen("127.0.0.1", "0", 4, &listener) == OPENCLOUD_TCP_OK);
    {
        opencloud_socket no_client = OPENCLOUD_INVALID_SOCKET;
        assert(opencloud_tcp_accept_timeout(listener, &no_client, 10U) ==
            OPENCLOUD_TCP_TIMEOUT);
    }
    port = opencloud_tcp_bound_port(listener);
    assert(port != 0U);
    (void)snprintf(service, sizeof(service), "%u", (unsigned int)port);

    args.listener = listener;
    args.identity_dir = b_dir;
    args.peer_bundle = bundle_path;
    {
        static char authenticated[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
        args.authenticated_fingerprint = authenticated;
    }
    args.expected_fingerprint = a_fp;
    args.result = (int)OPENCLOUD_TRANSPORT_ERROR_TLS;
    assert(pthread_create(&server_thread, NULL, server_main, &args) == 0);

    assert(opencloud_tcp_connect("127.0.0.1", service, &connection) == OPENCLOUD_TCP_OK);
    assert(opencloud_tls_channel_connect(&client, (intptr_t)connection,
        a_dir, b_cert, b_fp) == OPENCLOUD_TRANSPORT_OK);
    assert(opencloud_protocol_send(&client, 7U, "hello, node!", 12U) ==
           OPENCLOUD_TRANSPORT_OK);
    opencloud_tls_channel_close(&client);
    opencloud_tcp_close(connection);
    opencloud_tcp_close(listener);
    assert(pthread_join(server_thread, NULL) == 0);
    assert(args.result == (int)OPENCLOUD_TRANSPORT_OK);

    (void)remove("opencloud-tls-a/node-key.pem");
    (void)remove(a_cert);
    (void)remove("opencloud-tls-b/node-key.pem");
    (void)remove(b_cert);
    (void)remove("opencloud-tls-extra/node-key.pem");
    (void)remove(extra_cert);
    (void)remove(bundle_path);
    (void)rmdir(a_dir);
    (void)rmdir(b_dir);
    (void)rmdir(extra_dir);
    (void)puts("OpenCloud TLS protocol integration test passed.");
    return 0;
}
