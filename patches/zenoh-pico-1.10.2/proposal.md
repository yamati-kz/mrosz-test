# PR proposals for eclipse-zenoh/zenoh-pico

Drafts. Nothing has been submitted. Both diffs apply to `main` at `9a47465`.

---

## Proposal 1: fix(liveliness): tell remote tokens of different peers apart

Diff: `for-main/0001-liveliness-tokens-per-peer.diff`

### What does this PR do?

- Stores remote liveliness tokens by (peer, token id) instead of by token id alone.
- Undeclares the tokens of a peer when its connection is dropped, so liveliness subscribers get the `DELETE` sample. This covers unicast (closed connection and lease expiry) and multicast (lease expiry and removal of a peer).
- Adds `tests/z_test_peer_tokens.c`: one listening peer and three peers that connect to it, in one process.

### Why is this change needed?

Every session numbers its own tokens, so tokens of two peers can have the same id. `_remote_tokens` is keyed by the id only, and its entries stay after the peer is gone. In peer mode this means:

1. When a second peer declares a token with an id already in use, `_z_liveliness_process_remote_token_declare()` returns `_Z_ERR_KEYEXPR_NOT_MATCH`, and the listening peer drops the connection.
2. When a peer restarts with a different key expression for the same id, for example because the session id is part of the key, it is refused every time it connects. `rmw_zenoh_cpp` nodes do this.
3. When a peer disconnects without undeclaring its tokens, liveliness subscribers are not told.

We saw this with a NUCLEO-H743ZI2 running Zephyr as the listening peer and ROS 2 Jazzy nodes (`rmw_zenoh_cpp`) connecting to it. With 1.10.2, a restarted node did not get through in any of 5 attempts. With this change backported to 1.10.2, it did in 5 of 5.

The new test fails on `main` at its first check (the second peer's token is not reported) and passes with the change. `ctest` (42 of 42) and `z_test_peer_unicast` pass on Linux, and the new test also passes with AddressSanitizer. The version for `main` was not run on hardware, and the multicast paths were only built.

### Related Issues

None found. #1393 fixed the same kind of problem for `_remote_declares`. #1396 changes the signature of `_z_liveliness_process_remote_token_undeclare()` too, so whichever is merged second needs a small rebase.

---

## Proposal 2: fix(transport): log a dropped oversized message as an error

Diff: `for-main/0002-log-dropped-oversized-message-as-error.diff`

### What does this PR do?

Raises the log for a message dropped because it exceeds `Z_FRAG_MAX_SIZE` from `INFO` to `ERROR`, and adds the limit to the text. It changes the unicast and the multicast receive paths. Behavior is otherwise the same.

### Why is this change needed?

A received message larger than `Z_FRAG_MAX_SIZE` is lost, and the application is not told. At the usual log levels nothing is printed, so it looks as if the message was never sent. On an ESP32-S3 with the limit at 4096 bytes, it took us some time to find out why larger messages never arrived.

Checked on Linux over TCP between two peers: messages above the limit print the error and are dropped, and the next message below the limit is received. The multicast path was only built.

### Open question

A sender that keeps sending oversized messages prints one line per message. If that is too noisy, `WARN` would also work for us.

### Related Issues

None found for the log level. #1404 is about the overflow state itself.
