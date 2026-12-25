# Node Identity and Trust

**Status:** Local Ed25519 identity provisioning is implemented. Network enrollment and mutual-TLS transport are not yet implemented.

## Create an identity

Create the identity directory first and restrict it to the OpenCloud service account:

```sh
mkdir -p ./node-identity
chmod 700 ./node-identity
opencloud identity init --dir ./node-identity --id server-01
opencloud identity fingerprint --dir ./node-identity
```

The command creates:
- `node-key.pem`: Ed25519 private key (created with owner-only POSIX mode 0600).
- `node-cert.pem`: self-signed X.509 certificate, suitable for exchanging as a public identity document.

The private key is not encrypted with a passphrase. Its confidentiality depends on directory and file access controls. On Windows, ensure the identity directory has a restrictive NTFS ACL for the service account; the current implementation does not set a custom Windows DACL. Do not copy or publish the private key.

The certificate fingerprint is SHA-256, displayed as colon-separated hexadecimal. Compare fingerprints through an independent trusted channel before adding a peer to a future trust store.

## Trust boundary

A self-signed certificate proves possession of the corresponding private key only after a verifier has securely pinned or otherwise trusted that certificate. A fingerprint is not an authorization policy. Do not trust a certificate merely because a remote peer supplied it.

The current implementation does not yet establish TLS connections, authenticate peers over a network, enroll nodes, rotate/revoke credentials, or maintain a trust store. Do not expose the experimental agent to untrusted networks.

## Planned protocol

The network layer will use a maintained TLS implementation and mutual certificate authentication. OpenCloud will not implement custom encryption, key exchange, signatures, or a home-grown wire protocol. Enrollment, pinning, authorization, replay protection, certificate rotation, and revocation must be specified before remote control is enabled.
