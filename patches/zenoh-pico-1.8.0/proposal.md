# Proposal: abort() during auto-reconnect on `1.8.0_patch`

To: the maintainer of takasehideki/zenoh-pico.
From: yamati-kz (mROS Z: yamati-kz/mrosz-test).
Date: 2026-12-15.

This fork has Issues disabled, so this is meant to be the description of a pull request to `1.8.0_patch`. It could also be posted somewhere else that you prefer, for example the mROS-base/mros-z repository.

## Summary

With `Z_FEATURE_AUTO_RECONNECT` and multi-thread enabled, zenoh-pico 1.8.0 can `abort()` while reconnecting to the router. The failure is an assertion in `_z_svec_get`.

- **Cause:** `_z_reopen()` keeps re-sending a cached declaration in a busy loop after the new connection has failed. Meanwhile, the lease task that `_z_reopen()` has just started clears the same transport.
- **Upstream:** this is no longer an issue upstream. Since 1.9.0, the reconnect task clears the transport and goes back to reconnecting when a re-send fails, and it resumes the other tasks only after the declarations are sent. Your `cqif-zephyr-1.10.1` branch already contains this behavior.
- **Proposal:** a small backport of the same idea to `1.8.0_patch`. It is one file, `src/net/session.c`, with +26 and −7 lines. The patch is attached: `0001-fix-session-do-not-spin-in-_z_reopen-when-re-sending.patch`, based on 1193d97a.

We would also like your advice on whether mROS Z should move to `cqif-zephyr-1.10.1` instead. See "Questions" at the end.

## Environment

| | |
|---|---|
| Board | NUCLEO-H743ZI2 (STM32H743), Zephyr 4.4.0, Ethernet |
| zenoh-pico | takasehideki/zenoh-pico `1.8.0_patch` @ 1193d97a (client mode, TCP, multi-thread) |
| Router | `rmw_zenohd` of rmw_zenoh_cpp 0.2.13 (ROS 2 Jazzy) on a Jetson Orin Nano, default config |
| Application | mROS Z sample `mturtle_teleop_joy`: publishes `geometry_msgs/Twist` at 10 Hz |

## How it was found

The board reconnected every 20–30 s. The reason is that zenoh-pico's default `Z_TRANSPORT_LEASE` (10 s) is shorter than the keep-alive interval of `rmw_zenohd`. With lease 60000 ms and `keep_alive: 2`, the router sends a keep-alive only every 30 s.

During these reconnects, the board aborted after anywhere from 75 s to a few minutes. mROS Z now sets the lease to 60 s, so reconnects are rare. However, the abort itself is still there. To reproduce it quickly, we set the board's lease to 2 s and started and stopped a ROS 2 subscriber on the router side every 25 s. With this setup, it aborted in all 4 runs, after 23 s to 12 min.

## Root cause (from hardware traces)

We traced it with two debug tools:

- A wrapper around `__assert_no_args` (`-Wl,--wrap`) that prints the stack.
- A RAM ring buffer of events in `_zp_unicast_failed` and `_z_reopen`, dumped at the assert. Plain `printk` changed the timing enough to hide the bug.

The sequence:

1. Lease task A detects the lease expiry and runs `_zp_unicast_failed` → `_z_reopen()`. `_z_open()` succeeds.
2. `_z_reopen()` starts a new lease task B and a new read task. Then it re-sends the cached declarations.
3. The router closes the new TCP connection right after the handshake. `rmw_zenohd` logs `ERROR ... Error syncing transport with peer <board zid>: Transport with peer <board zid> is closed` at the same second. We saw this in both traced aborts. Our guess is that the board reuses its ZID while the router is still closing the previous transport.
4. `_z_send_n_msg` returns `_Z_ERR_TRANSPORT_TX_FAILED` (-100), because the socket `send()` returns `ENOTCONN`. The loop in `_z_reopen()` does `continue` without advancing, so task A re-sends the same message without waiting. One run counted about 610,000 tries.
5. Lease task B detects the failure (lease expiry or `Send keep alive failed.`). It runs `_zp_unicast_failed`, which calls `_z_transport_clear()`. That frees the wbuf and drops `_mutex_tx`.
6. Task A writes into the cleared wbuf: `_z_transport_tx_send_n_msg` → `_z_wbuf_write` → `_z_svec_get`, and `assert(i < v->_len)` fails → `abort()`.

The asserting thread is a lease task, not the application thread. The relevant code in 1.8.0 is `src/net/session.c:287-290`:

```c
ret = _z_send_n_msg(zs, n_msg, Z_RELIABILITY_RELIABLE, Z_CONGESTION_CONTROL_BLOCK, NULL);
if (ret != _Z_RES_OK) {
    _Z_DEBUG("Send message during reopen failed: %i", ret);
    continue;   // same message again, no wait, iter not advanced
}
```

## The change

The change is a backport of what upstream does since 1.9.0 (`_z_client_reopen_task_fn`).

- **Start the lease task only after the declarations are re-sent.** While they are being sent, no other task can close the new transport.
- **When a re-send fails, start over from the connection.** Stop the read task of the new transport (join it), clear the transport, wait 1 s, and open a new connection. This replaces re-sending the same message on a dead transport.

```diff
 #if Z_FEATURE_MULTI_THREAD == 1
-        if (zs->_lease_task_should_run) {
-            ret = _zp_start_lease_task(zs, zs->_lease_task_attr);
-            ...
-        }
+        // The lease task is started after the declarations are sent again (below), ...
         if (zs->_read_task_should_run) {
 ...
                 if (ret != _Z_RES_OK) {
                     _Z_DEBUG("Send message during reopen failed: %i", ret);
-                    continue;
+                    // stop the read task of this transport, clear it, wait 1 s, connect again
+                    ...
+                    _z_transport_clear(&zs->_tp, true);
+                    ...
+                    z_sleep_s(1);
+                    break;
                 }
 ...
+#if Z_FEATURE_MULTI_THREAD == 1
+        if (ret == _Z_RES_OK && zs->_lease_task_should_run) {
+            ret = _zp_start_lease_task(zs, zs->_lease_task_attr);
+            ...
+        }
+#endif
     } while (ret != _Z_RES_OK);
```

The full patch is in the attached file.

## Test results (hardware, 2026-12-15)

Conditions for all runs: lease 2 s on the board, 40 subscriber start/stop cycles (17 min) per run, and the same firmware apart from the zenoh-pico change.

| zenoh-pico | Runs | abort() | Reception on the ROS 2 side |
|---|---|---|---|
| 1.8.0_patch as is | 4 | **4 of 4** (after 23 s to 12 min) | until the abort |
| only "start the lease task after re-sending" | 1 | 0 | **the whole board stopped from cycle 12** (not investigated) |
| **this patch** (both parts) | 2 (34 min) | **0** | all 80 cycles at 10 Hz (100–101 messages per 10 s) |

With this patch, there were 160 lease expiries and reconnects in 34 min. In 20 of them, re-sending the declarations failed with -100, the same trigger as before. All 20 recovered by connecting again.

**Note:** these runs had one extra `_Z_INFO` line in the failure branch, used to count the cases. The attached patch has that line removed. We checked that it still builds without warnings, but did not run it on hardware again.

## Known limitations

- **The board stopped in the run with only the first part.** The cause is unknown. Our guess: while the declarations are being re-sent there is no lease task, so a blocking `send()` cannot be broken by anyone. This patch has the same property, and the board did not stop in 34 minutes, but we cannot exclude it.
- **The application thread is still not protected.** It sends without the session transport mutex, so an application `put` racing with `_z_transport_clear()` is not covered. This is the same as in the original `_zp_unicast_failed` path, and we did not see it in our runs.
- **Untested conditions:** we tested only the conditions above. We did not test the default lease for a long time, peer mode, or other boards.

## Questions

1. Would you accept this backport into `1.8.0_patch`? If you prefer another form, such as a different branch, an upstream-style rewrite, or only part of the change, please let us know.
2. Is `cqif-zephyr-1.10.1` meant to be used by mROS Z, and is it stable enough to try? It already has upstream's reconnect rewrite and a Kconfig for the transport lease (`CONFIG_ZENOH_PICO_TRANSPORT_LEASE`). If so, moving to it may be better than patching 1.8.0. mROS Z currently overrides `Z_TRANSPORT_LEASE` from its own build because 1.8.0 has no option for it.

## References

- mROS Z issue (in Japanese): https://github.com/yamati-kz/mrosz-test/issues/42. The 4th and 5th comments have the investigation and the test results.
- Upstream reconnect since 1.9.0: `eclipse-zenoh/zenoh-pico` `src/net/session.c`, `_z_client_reopen_task_fn`.
