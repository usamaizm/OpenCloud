# Mutual-TLS Node Transport

**Status:** A reusable TLS 1.3 channel over an already-connected TCP socket is implemented. This is a transport primitive, not a complete cluster protocol or enrollment service.

## Trust setup

Each node provisions its own identity:

```sh
mkdir -p ./node-a-identity ./node-b-identity
chmod 700 ./node-a-identity ./node-b-identity
opencloud identity init --dir ./node-a-identity --id node-a
opencloud identity init --dir ./node-b-identity --id node-b
opencloud identity fingerprint --dir ./node-a-identity
opencloud identity fingerprint --dir ./node-b-identity
```

Exchange only the public `node-cert.pem` files and their SHA-256 fingerprints through an independent trusted channel. Each peer must keep its own private key secret. Never trust a certificate or fingerprint received only over the connection being authenticated.

## Transport API

The `opencloud_tls_channel_accept()` and `opencloud_tls_channel_connect()` functions wrap an already-connected TCP socket. Both sides present their own certificate and private key, load the other side's certificate as a trust anchor, require peer authentication, and compare the presented certificate's SHA-256 fingerprint against the operator-provided pin. TLS 1.3 is required. The API leaves socket creation, connection timeouts, reconnect policy, and socket ownership to the caller.

After a successful handshake, use `opencloud_tls_channel_read()` and `opencloud_tls_channel_write()` to exchange application data. The channel does not define message framing; callers must use a bounded, versioned framing protocol and must not assume one read corresponds to one write.

## Important limitations

- No automatic enrollment, certificate rotation, revocation, or trust-store management.
- No listener/client socket implementation or CLI cluster commands yet.
- No application protocol, authorization model, replay policy, or remote workload controls.
- Socket handles must fit the descriptor type accepted by OpenSSL's `SSL_set_fd`; platform socket adapters must validate this.
- A TLS-authenticated peer is not automatically authorized to perform administrative actions.

Treat this as a low-level transport component. Do not expose remote management until enrollment, authorization, message framing, rate limits, audit logging, and lifecycle behavior are implemented and reviewed.
