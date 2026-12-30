# ESP32-S3 + Wi-Fi

[← README に戻る](../README.md)

## esp32s3_wifi_sample（ESP32-S3 + Wi-Fi）

ESP32-S3-DevKitC-1 を Wi-Fi でつなぎ、`/chatter` の `std_msgs/msg/String` を受信する。NUCLEO-H743ZI2 の `pub_string` を、同じ Zenoh ルータ経由で受けられる。

```
[NUCLEO-H743ZI2 pub_string] --Ethernet--> [zenoh ルータ] --Wi-Fi の AP--> [ESP32-S3 esp32s3_wifi_sample]
```

### 準備

```bash
# 1. Wi-Fi に要る Espressif のバイナリ（blob）を取得する（最初の 1 回だけ。リポジトリには入らない）
west blobs fetch hal_espressif

# 2. SSID とパスワードを、リポジトリの外に置く
mkdir -p ~/.config/mros-z
cp mros-z/workspace/esp32s3_wifi_sample/wifi.conf.example ~/.config/mros-z/wifi.conf
chmod 600 ~/.config/mros-z/wifi.conf
nano ~/.config/mros-z/wifi.conf
```

- SSID とパスワードは、ビルドディレクトリ（`.config` など）とファームウェアに平文で残る。配布しない
- AP は 2.4 GHz と WPA2-PSK に対応していること（ESP32-S3 は 5 GHz に対応していない）。帯域ごとに SSID が分かれているルータでは、2.4 GHz 側の SSID を書く
- Zephyr SDK に、ESP32-S3 用のツールチェーン（`xtensa-espressif_esp32s3_zephyr-elf`）が要る

### ビルド、書き込み、ログ

```bash
west build -p -d build_esp32s3 -b esp32s3_devkitc/esp32s3/procpu mros-z/workspace/esp32s3_wifi_sample -- \
  -DEXTRA_CONF_FILE=$HOME/.config/mros-z/wifi.conf \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -d build_esp32s3 --esp-device /dev/ttyUSB0
picocom -q -b 115200 /dev/ttyUSB0
```

- 「UART」側の USB 端子を使う。`/dev/ttyUSB0` は例で、実際の名前は `ls /dev/serial/by-id` で調べる。ほかのボードもつながっているときは、必ず `--esp-device` を付ける
- ビルド、書き込み、ログの判定は、`tools/hw_test.sh <サンプル> -b esp32s3_devkitc/esp32s3/procpu` でまとめて実行できる。ポートは CP2102N を自動で探し、`wifi.conf` も自動で足す（[boards.md](boards.md)）。起動時のログに出る SSID は、画面と `.after` のログでは伏せる。元のログ（`/tmp/hw_test_*.log`）には残る
- 受信できれば、`I heard: 'Hello mros-z (C++): N'` が出る

### 実機確認の結果（2026-12-17）

ESP32-S3-DevKitC-1 v1.0（チップのリビジョン v0.1、フラッシュ 16 MB）と NUCLEO-H743ZI2 を、orin の Zenoh ルータにつないだ。

| 確認したこと | 結果 |
|---|---|
| H743 の `pub_string` → ESP32-S3（5 分） | 300 件中 300 件を受信。抜け、重複、順序の乱れなし |
| ESP32-S3 の `pub_string` → H743 の `sub_string`（5 分） | 296 件中 296 件を受信（番号 1〜296）。抜け、重複、順序の乱れなし |
| ESP32-S3 の `pub_string` → orin の `ros2 topic echo`（同時に受信） | 同じく 296 件中 296 件 |
| orin の `ros2 topic pub`（2 Hz、25 秒） → ESP32-S3 | 47 件を受信（送信数は数えていない） |
| `ros2 node list` | `/esp32s3_node` と `/mros_z_node` が見える |
| リセットのくり返し（10 回） | 10 回とも接続。リセットから受信開始まで 4〜10 秒 |
| AP が見つからないとき | 約 2.4 秒ごとにやり直し、60 秒でエラーを出して終わる（リセットするまで接続しない） |
| メモリ（試験用のビルドで測定） | カーネルのヒープは最大 46,632 バイト（120,000 バイト中）、libc のヒープは最大 928 バイト |

### Wi-Fi の切断（2026-12-30、Zephyr 4.5.1）

試験用のアプリ（1 秒に 1 通ずつ、送信と受信を同時に行う。リポジトリには入れていない）で、ボードの側から Wi-Fi を切り、決めた時間の後につなぎ直した。[通信が切れたときの復帰の修正](boards.md#通信が切れたときの復帰の修正2026-12-30zephyr-451)を入れた版で、6 回とも再起動なしで復帰した。

| 切断 | 送信の復帰まで | 受信の復帰まで | 届かなかった件数（送信 / 受信） |
|---|---|---|---|
| 5 秒 | 10 秒 | 11 秒 | 9 / 10 件 |
| 15 秒 | 22 秒 | 22 秒 | 21 / 21 件 |
| 30 秒（3 回） | 38〜39 秒 | 39〜40 秒 | 37〜38 / 38〜39 件 |
| 90 秒 | 91 秒 | 92 秒 | 90 / 91 件 |

- 時間は、切れる直前の最後の 1 件から、再開した最初の 1 件まで
- 修正の前は、5 秒の指定でも、CPU が使われ続けて切断の処理が進まず、実際には約 40 秒切れた。送信の復帰まで約 61 秒（1 回だけの確認）
- 2026-12-24（Zephyr 4.4.0）の結果と比べると、30 秒の切断は早く戻る（前は 55〜63 秒）。5 秒の切断は、前は欠落なしだったが、今は切れるとすぐ接続が閉じるので、その間のメッセージは届かない
- AP の電源を切る試験はしていない

### 負荷と Wi-Fi の切断（2026-12-24）

試験用のアプリ（送受信の周期と大きさを変えられるもの。リポジトリには入れていない）と、orin の `rclpy` の相手役で、通し番号と中身を確かめた。

| 確認したこと | 結果 |
|---|---|
| 100 バイトの送信、10〜200 回/秒 | 指定どおり届き、欠落・破損なし（各 8 秒） |
| 100 バイトの送信、500 回/秒の指定 | 約 149 回/秒に下がる。届いた分に欠落なし。`esp32_wifi: Failed to send packet` が多数出る |
| 1000 バイトの送信、100 回/秒の指定 | 約 86 回/秒（約 690 kbps）。欠落なし |
| 4000 バイトの送信、5 回/秒 | 欠落なし |
| 8000 バイトの送信、10 回/秒の指定 | 約 4.6 回/秒。欠落なし |
| 12000 バイトの送信、1 回/秒 | 届いた（8 件） |
| 16000 バイトの送信 | **`abort()` で止まる。** C++ のヒープ（`CONFIG_COMMON_LIBC_MALLOC_ARENA_SIZE` = 32 KB）の不足とみられる（未確定） |
| 100 バイトの受信、200 回/秒 | 1400 件中 1400 件 |
| 8000 バイトの受信 | **届かない。** 下の「メッセージの大きさの上限」を参照 |
| 送受信を同時に、100 バイトを約 50 回/秒ずつ | 欠落・破損なし（9 秒） |
| 送受信を同時に、4000 バイトを 5 回/秒ずつ | 欠落・破損なし（9 秒） |
| 2 時間の連続動作（100 バイトを 10 回/秒ずつ、送受信を同時に） | 送信 72,000 件、受信 72,000 件とも、欠落・破損なし。`abort()`、再起動、送信の失敗は 0 件。カーネルのヒープは約 48 KB のまま増えず、最大 59,116 バイト（120,000 バイト中） |
| Wi-Fi の切断 5 秒 | 約 7 秒で復帰。欠落なし（TCP の接続が残る） |
| Wi-Fi の切断 15 秒 | 送信は約 22 秒で復帰 |
| Wi-Fi の切断 30 秒（12 回） | 12 回とも、切れてから 55〜63 秒で復帰。その間のメッセージは届かない |
| Wi-Fi の切断 90 秒 | 切れてから約 98 秒で復帰 |

- 切断は、ボードの側で `esp_wifi_disconnect()` を呼んで作った。AP の電源を切る試験はしていない
- **30 秒以上の切断から戻るには、切れてから最大で約 60 秒かかる。** ルータは切れた相手の接続を lease（60 秒）が切れるまで残し、その間は同じボードのつなぎ直しを断るため（`max_links: 1`）
- `CONFIG_MROS_Z_ZENOH_LEASE_MS` を短くして早めることはできない。ルータの keepalive は 30 秒ごとなので、短くすると何もなくても切れる（[connection.md](connection.md)）
- 切れている間は、`publish()` が最大で約 10 秒戻らないことがある

**メッセージの大きさの上限**

**ESP32-S3 では、1 つのメッセージを 4000 バイト以下にして使う。** この範囲を、下の「つなぎ直しの不具合」を直した版で確かめた（2026-12-24、`std_msgs/msg/String`。大きさは文字列の長さ）。すべて欠落・破損なしで、`abort()` もなかった。

| 確認したこと | 結果 |
|---|---|
| 送信だけ、4096 バイトを 5 回/秒 | 52 件中 52 件 |
| 送信だけ、4096 バイトをできるだけ速く | 約 8 回/秒（約 270 kbps）、82 件中 82 件。`esp32_wifi: Failed to send packet` が出る |
| 受信だけ、2000 バイト・4000 バイトを 10 回/秒 | それぞれ 100 件中 100 件 |
| 送受信を同時に、1000・2000・2100・4000 バイトを 10 回/秒ずつ | 大きさごとに、受信は 100 件中 100 件、送信も全件 |
| 送受信を同時に、3000 バイトを 5 回/秒ずつ | 受信は 50 件中 50 件、送信も全件 |
| 送受信を同時に、4000 バイトを 5 回/秒ずつ（30 秒） | 受信は 150 件中 150 件、送信は 152 件中 152 件 |
| 受信の境目（3990〜4100 バイトを 1 バイトずつ増やす） | 4021 バイトまで届き、4022 バイトからは届かない |
| 上限を超えた後の、100 バイトの受信 | 50 件中 50 件（超えた分だけが捨てられ、接続は切れない） |

- 受信の上限は `CONFIG_ZENOH_PICO_FRAG_MAX_SIZE`（既定 4096）で決まる。Zenoh と CDR のヘッダなどを含めた大きさなので、文字列はそれより 75 バイトほど短くなる。差は、トピックや型で変わることがある
- 上限を超えた受信は、zenoh-pico がメッセージごと捨てる。以前は何も表示されなかったが、mROS Z が次のエラーを出すようにした（2026-12-24、ESP32-S3 で確認。`src/mros_z_zenoh_hooks.c`）

  ```
  <err> mros_z: received message dropped: larger than CONFIG_ZENOH_PICO_FRAG_MAX_SIZE (4096), 52 dropped so far
  ```

  続けて捨てたときは、5 秒に 1 回までにまとめる。最後の数は、起動してから捨てた件数の合計。最後に表示した後に捨てた分は、次に捨てるまで表示されない。どのトピックのメッセージかは分からない
- 送信は、12000 バイトまで届いた（上の表。つなぎ直しの不具合を直す前）。受け手が zenoh-pico のボードなら、受け手の上限にもかかる

**つなぎ直しの不具合（修正済み）**

30 秒の切断のあと、一度つながってから、エラーを出さずに送受信が止まることがあった。zenoh-pico の 2 つの問題が原因で、`src/mros_z_zenoh_hooks.c` で避けている（zenoh-pico は変更しない）。

1. ルータに断られても、つながったと扱っていた
2. 期限切れの直前に、ルータが新しい接続を古い接続に加えることがある。古い接続と一緒に閉じられるが、client はそれに気付かず、記録した例では約 35 秒止まった

確認: 30 秒の切断 10 回で、2 の場面が 3 回起き、3 回とも閉じられた直後につなぎ直した。不要なつなぎ直しはなかった。

この確認は、zenoh-pico に修正を当てた版での結果。zenoh-pico を変更しない今の版でも、30 秒の切断 10 回はすべて、切れてから約 62 秒以内に復帰した。2 の場面は 2 回起き、2 回とも閉じられた直後につなぎ直した（2026-12-24）。普段のルータでも、5 秒・15 秒・90 秒の切断を 1 回ずつ試し、すべて復帰した。

確認していないこと: AP の電源断、PSRAM の有無と利用。

### ESP32-S3 から publish する

既存の `pub_string` を、コードを変えずに使える。ESP32-S3 向けの設定（Wi-Fi、小さめのヒープなど）は `platform/boards/espressif/Kconfig` から自動で入るので、`wifi.conf` だけを指定する（[boards.md](boards.md)）。

```bash
W=$PWD/mros-z/workspace
west build -p -d build_esp32s3_pub -b esp32s3_devkitc/esp32s3/procpu $W/pub_string -- \
  -DEXTRA_CONF_FILE=$HOME/.config/mros-z/wifi.conf \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -d build_esp32s3_pub --esp-device /dev/ttyUSB0
```

- 起動直後に送った最初の 1 件（番号 0）は、H743 にも orin にも届かなかった。受け手とつながる前に送ったためとみられる
- `node name 'mros_z_node' is ignored` の警告が出るのは、ノード名に `CONFIG_MROS_Z_NODE_NAME`（`esp32s3_node`）を使うため。動作に影響はない
- 以下の実機の結果は、`esp32s3_wifi_sample` の `prj.conf` を重ねてビルドしていたとき（2026-12-26 に設定を `platform/boards/` へ分ける前）のもの。分けた後の版でも、2026-12-27 に全サンプルが一度は通った（[status](status.md)）
- 同じ重ね方で、次の 10 サンプルが、実機でそれぞれ一度は通った（2026-12-20〜21、#67）: `echoback_string`、`echoreply_string`、`ros2_talker`、`ros2_listener`、`service_add_two_ints`、`client_add_two_ints`、`action_fibonacci`、`action_client_fibonacci`、`qos`、`parameter_cpp`。`action_client_fibonacci` と `qos` は、最初は失敗し、やり直して通った
- 残りの 16 サンプルも、実機でそれぞれ一度は通った（2026-12-24、つなぎ直しの不具合を直す前）: `cpp_check`、`sub_string`、`pub_float32`、`sub_uint16`、`pub_twist`、`sub_pose`、`pub_image`、`pub_imu`、`sub_imu`、`executor`、`multi_threaded_executor`、`echoreply_wstring`（7 件中 7 件）、`pub_long_string_sub_crc`（4343 バイト、CRC の一致 31 件）、`mturtle_teleop`、`ros2_action_server`、`ros2_action_server_not_composable`。`mturtle_teleop_joy` は対象外（作りかけ）
- まれに、起動の後の送信がすべて失敗し続ける問題（`zenoh err -100`）があった。2026-12-22 に原因が分かり、直した（今は `src/mros_z_zenoh_hooks.c`。下の確認は、zenoh-pico に修正 `0003-tcp-zephyr-send-all-bytes.patch`（[#83](https://github.com/yamati-kz/mrosz-test/issues/83)） を当てた版での結果）
  - 原因: 起動直後は宣言を続けて送るので、TCP の送信待ちの上限（送信ウィンドウ。この設定では 40 × 128 ÷ 3 ＝ 1,706 バイト）に届くことがある。このとき Zephyr の `send()` は入る分だけを受け付けるが、zenoh-pico は残りを捨てて -100 を返していた。記録した失敗では、229 バイトのうち 227 バイトだけが受け付けられ、その後に接続が切れて、以後の送信がすべて `ENOTCONN` で失敗した。続きの送信でメッセージの区切りがずれ、ルータが接続を切ったとみられる（ルータ側のログは見ていない）
  - 修正: 全部受け付けられるまで `send()` を繰り返す
  - 確認: `action_client_fibonacci` を実機でリセットしながら 30 回動かし、30 回とも成功（修正前は、送信の記録用のコードを足した版で 28 回中 3 回失敗）。上限を 1,280 バイトに下げて起きやすくした設定では、修正前は 2 回とも失敗、修正後は 10 回とも成功（どちらも記録用のコードを足した版）

**うまくいかないとき**

- ビルドが `Blob for path ... isn't valid` で止まる: Zephyr の版を変えた後に、古い版の Wi-Fi のバイナリが残っている。`west update` では更新されないので、`west blobs fetch hal_espressif` で取り直す。S3 の分だけでは足りず、`hal_espressif` のすべてのチップの分が検査される（4.5.1 で確認）
- `Wi-Fi connection failed or lost` をくり返す: SSID の間違いか、5 GHz 側の SSID を書いていることが多い。`CONFIG_WIFI_LOG_LEVEL_DBG=y` を足すと理由が出る（201 は AP が見つからない）。このログはドライバのもので、パスワードは出ない。`CONFIG_NET_L2_WIFI_MGMT_LOG_LEVEL_DBG` は**パスワードがログに出る**ので使わない
- 起動時の `<err> os: tid ... is in use!`: 動作に影響はない。Wi-Fi ドライバが動的スレッドの機能を有効にするため、zenoh-pico がスレッドを作るときに毎回 1 行出る（使用中のスタックは解放しない、という表示）

### 設定

- IP アドレスは DHCP で受け取る。ボード側で固定するときは、`CONFIG_MROS_Z_IPV4_ADDR` を使う（[network.md](network.md)）
- `CONFIG_MROS_Z_WIFI=y` にすると、`mros_z_platform_network_connect()` が先に AP へ接続する。切れたときは、ドライバが自動でつなぎ直す設定にした（試験では、切断と再接続をアプリから呼んだ。AP が消えたときの自動の再接続は未確認）
- メモリは、内蔵 RAM だけで動くよう H743 のサンプルより減らした。静的な使用量は 335,416 バイト（DRAM 399,108 バイトの 84%、ヒープ 120,000 バイトを含む。2026-12-17 時点）。その後の #67 で、測った 8 サンプルでは約 14 KB 減った（[footprint.md](footprint.md)）
- フラッシュは 8 MB、PSRAM は使わない設定で、16 MB のボードでもそのまま動いた。容量を合わせるときは、`west build` に `-S espressif-flash-16M` などを付ける（未確認）

