# トラブル対処

[← README に戻る](../README.md)

| 症状 | 対処 |
|---|---|
| `Command 'west' not found` | Zephyr の venv を有効にする（`source ~/zephyrproject/.venv/bin/activate`） |
| `STM32_Programmer_CLI not found` | `west flash -r openocd` |
| openocd で `read_memory ... failed` | 表示されても `wrote ... bytes` と起動ログが出れば書き込めている |
| `net_dhcpv4_start` の incompatible pointer type | `net_if.h` を `dhcpv4.h` より先に include する（修正済み） |
| `ros2 topic echo` の Ctrl+C で `rcl_shutdown already called` | 終了時のメッセージで、受信には影響なし |
| 20〜30 秒ごとに再接続する（zenoh-pico のログに `Closing session because it has expired after 10000ms`） | ボードの lease がルータの keepalive の間隔より短い。`CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）を確認する（[docs/connection.md](connection.md)） |
| 書き込みの直後、Client の最初の呼び出し（`send_goal` など）だけ返事がない（`no response to send_goal`） | 書き込み（リセット）の前のファームが、同じ名前の Server だった。ルータは、古いボードのセッションと Server を、lease 切れ（60〜120 秒）か TCP の切断に気づくまで残すので、新しいボードが古い Server を見つけて呼んでしまう。2 回目以降は通る。直前のファームと名前が重なる試験では、間を空けるか、最初の失敗を許す（1.8.0 と 1.10.2 のどちらでも、実機で 3 回中 3 回起きた） |
| 書き込み・リセットの直後に送った `ros2 param set` に返事がなく、終わらない | 新しいボードの Server がルータに登録される前に送ったため、ルータに残っている書き込み前の古い Server に送られた（#49、実機で確認）。登録は、起動から 1〜2 秒後が多いが、IP アドレスの取得が遅いと 6 秒後のこともあった。秒数で待つより、ボードのログに `service: ...` か、サンプルの周期的な表示が出てから送る。`ros2 service list` には古い Server も出るので、判断に使えない。`ros2 param set` は返事を待つ時間の上限が長い（rmw_zenoh の既定で 600 秒）ので、止まったら Ctrl-C で終わらせて送り直す。スクリプトでは `timeout -s INT -k 2 8 ros2 param set ...` のようにする（SIGTERM では終わらなかった） |
