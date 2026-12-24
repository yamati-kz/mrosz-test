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
- `tools/hw_test.sh` は、ESP32-S3 には対応していない（書き込みが OpenOCD に固定）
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

確認していないこと: 受信中に AP やルータが切れたあとの復帰、長時間の連続動作、PSRAM の有無と利用、速い周期や大きなメッセージの publish、送信と受信の同時実行。

### ESP32-S3 から publish する

既存の `pub_string` を、コードを変えずに使える。このサンプルの `prj.conf` と `wifi.conf` を、ビルドのときに重ねる。

```bash
W=$PWD/mros-z/workspace
west build -p -d build_esp32s3_pub -b esp32s3_devkitc/esp32s3/procpu $W/pub_string -- \
  "-DEXTRA_CONF_FILE=$W/esp32s3_wifi_sample/prj.conf;$W/esp32s3_wifi_sample/boards/esp32s3_devkitc_esp32s3_procpu.conf;$HOME/.config/mros-z/wifi.conf" \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -d build_esp32s3_pub --esp-device /dev/ttyUSB0
```

- 起動直後に送った最初の 1 件（番号 0）は、H743 にも orin にも届かなかった。受け手とつながる前に送ったためとみられる
- `node name 'mros_z_node' is ignored` の警告が出るのは、ノード名に `CONFIG_MROS_Z_NODE_NAME`（`esp32s3_node`）を使うため。動作に影響はない
- 同じ重ね方で、次の 10 サンプルが、実機でそれぞれ一度は通った（2026-12-20〜21、#67）: `echoback_string`、`echoreply_string`、`ros2_talker`、`ros2_listener`、`service_add_two_ints`、`client_add_two_ints`、`action_fibonacci`、`action_client_fibonacci`、`qos`、`parameter_cpp`。`action_client_fibonacci` と `qos` は、最初は失敗し、やり直して通った。ほかのサンプルは確認していない
- まれに、起動の後の送信がすべて失敗し続ける問題（`zenoh err -100`）があった。2026-12-22 に原因が分かり、zenoh-pico への修正（`zephyr/patches/zenoh-pico/0003-tcp-zephyr-send-all-bytes.patch`）で直した
  - 原因: 起動直後は宣言を続けて送るので、TCP の送信待ちの上限（送信ウィンドウ。この設定では 40 × 128 ÷ 3 ＝ 1,706 バイト）に届くことがある。このとき Zephyr の `send()` は入る分だけを受け付けるが、zenoh-pico は残りを捨てて -100 を返していた。記録した失敗では、229 バイトのうち 227 バイトだけが受け付けられ、その後に接続が切れて、以後の送信がすべて `ENOTCONN` で失敗した。続きの送信でメッセージの区切りがずれ、ルータが接続を切ったとみられる（ルータ側のログは見ていない）
  - 修正: 全部受け付けられるまで `send()` を繰り返す
  - 確認: `action_client_fibonacci` を実機でリセットしながら 30 回動かし、30 回とも成功（修正前は、送信の記録用のコードを足した版で 28 回中 3 回失敗）。上限を 1,280 バイトに下げて起きやすくした設定では、修正前は 2 回とも失敗、修正後は 10 回とも成功（どちらも記録用のコードを足した版）

**うまくいかないとき**

- `Wi-Fi connection failed or lost` をくり返す: SSID の間違いか、5 GHz 側の SSID を書いていることが多い。`CONFIG_WIFI_LOG_LEVEL_DBG=y` を足すと理由が出る（201 は AP が見つからない）。このログはドライバのもので、パスワードは出ない。`CONFIG_NET_L2_WIFI_MGMT_LOG_LEVEL_DBG` は**パスワードがログに出る**ので使わない
- 起動時の `<err> os: tid ... is in use!`: 動作に影響はない。Wi-Fi ドライバが動的スレッドの機能を有効にするため、zenoh-pico がスレッドを作るときに毎回 1 行出る（使用中のスタックは解放しない、という表示）

### 設定

- IP アドレスは DHCP で受け取る。ボード側で固定するときは、`CONFIG_MROS_Z_IPV4_ADDR` を使う（[network.md](network.md)）
- `CONFIG_MROS_Z_WIFI=y` にすると、`mros_z_platform_network_connect()` が先に AP へ接続する。切れたときは、ドライバが自動でつなぎ直す設定にした（受信中に切れた場合の復帰は未確認）
- メモリは、内蔵 RAM だけで動くよう H743 のサンプルより減らした。静的な使用量は 335,416 バイト（DRAM 399,108 バイトの 84%、ヒープ 120,000 バイトを含む。2026-12-17 時点）。その後の #67 で、測った 8 サンプルでは約 14 KB 減った（[footprint.md](footprint.md)）
- フラッシュは 8 MB、PSRAM は使わない設定で、16 MB のボードでもそのまま動いた。容量を合わせるときは、`west build` に `-S espressif-flash-16M` などを付ける（未確認）

