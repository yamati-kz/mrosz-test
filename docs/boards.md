# ボードごとの設定

[← README に戻る](../README.md)

サンプルは、コードも `prj.conf` も変えずに、`-b` を変えるだけで複数のメーカのボード向けにビルドできる。マイコンやボードで変わる設定は、サンプルではなく `platform/boards/<メーカ>/Kconfig` に書く。

## 設定の置き場所

下ほど強い（後のものが前のものを上書きする）。

| 順 | 場所 | 書くもの |
|---|---|---|
| 1 | `Kconfig.defaults` | 全ボード共通の値（ネットワーク、POSIX、zenoh-pico、C++17、ヒープとバッファの大きさ） |
| 2 | `platform/boards/<メーカ>/Kconfig` | ボードやマイコンごとの差分（Wi-Fi か Ethernet か、RAM に合わせたヒープの大きさなど） |
| 3 | `workspace/<サンプル>/prj.conf` | 使う機能（`CONFIG_MROS_Z_PUBLISHER` など）と、そのサンプルだけの値 |
| 4 | `workspace/<サンプル>/boards/<ボード>.conf` | そのサンプルを、そのボードで動かすときだけの値（例: `parameter_cpp`） |
| 5 | `-DCONFIG_...`、`EXTRA_CONF_FILE` | 環境ごとの値（locator、Wi-Fi の SSID とパスワード） |

- 1 と 2 は、`prj.conf` に `CONFIG_MROS_Z_APP=y` があるときだけ効く。書かずに、これまでどおり `CONFIG_MROS_Z=y` などをすべて自分で書いてもよい
- Zephyr の SoC やボードの定義に既定値がある設定は、1 と 2 より優先される。例: ESP32-S3 の `CONFIG_MAIN_STACK_SIZE` は 4096 になる。このため `CONFIG_MAIN_STACK_SIZE` は `prj.conf` に書いている
- マイコンに依存する C のコードは `platform/` に置く（`platform/wifi/`）。時計のずれのような機種固有の事情は、コードではなく使い方の文書に書く（[clock.md](clock.md)）

## ボード

| メーカ | ボード（`-b`） | ネットワーク | 差分 | 確認 |
|---|---|---|---|---|
| ST | `nucleo_h743zi` | Ethernet | なし（共通の値のまま） | 実機、CI（`pub_image` を除くサンプル） |
| Espressif | `esp32s3_devkitc/esp32s3/procpu` | Wi-Fi | `platform/boards/espressif/Kconfig.esp32s3` | 実機、CI（代表のサンプル。Wi-Fi の blob なし）。[esp32s3.md](esp32s3.md) |
| Espressif | `esp32p4_function_ev_board/esp32p4/hpcore` | Ethernet | `platform/boards/espressif/Kconfig.esp32p4` | 実機（ESP32-P4-Function-EV-Board v1.5.2、M5Stack Unit PoE-P4）。[全サンプル](#全サンプルの確認2026-12-30zephyr-451)。CI（代表のサンプルと `parameter_cpp`） |
| Espressif | `esp32_devkitc/esp32/procpu` と `m5stack_basic_lan.overlay` | Ethernet（W5500） | `platform/boards/espressif/Kconfig.esp32` | 実機（M5Stack Basic と LAN Module 13.2）。[全サンプル](#全サンプルの確認2026-12-30zephyr-451)。CI（代表のサンプルと `parameter_cpp`、`multi_threaded_executor`） |
| NXP | `frdm_mcxn947/mcxn947/cpu0` | Ethernet | `platform/boards/nxp/Kconfig.mcxn947` | **ビルドだけ**（CI は代表のサンプル） |
| Renesas | `ek_ra8m1` | Ethernet | なし（共通の値のまま） | **ビルドだけ**（CI は代表のサンプル） |

### 実機確認の結果（2026-12-26、設定を `platform/boards/` へ分けた版）

| ボード | 確認したこと | 結果 |
|---|---|---|
| H743 | `pub_string` → orin の `ros2 topic echo` | 1〜20 番を抜けなく受信 |
| H743 | orin の `rclpy` → `sub_string`（通し番号、100 件） | 100 件中 100 件 |
| H743 | orin の `ros2 service call` → `service_add_two_ints` | 5 回とも正しい応答 |
| ESP32-S3 | `pub_string` → H743 の `sub_string` と orin（同時に受信） | H743 は 1〜44 番、orin は 1〜40 番を抜けなく受信（記録を止めた時刻が違う）。0 番はどちらにも届かない（[esp32s3.md](esp32s3.md)） |

ほかのサンプルは、H743 で、最終的な設定値（`.config`）が分ける前と同じことだけを確認した。

### ESP32-P4（2026-12-29、Zephyr 4.5.1）

ESP32-P4-Function-EV-Board v1.5.2 と M5Stack Unit PoE-P4 は、どちらもチップ v1.3 で、Ethernet（IP101）のピンも同じなので、同じファームで動く。Wi-Fi は使わない。Zephyr のボード定義は 4.5.0 からある（4.4.0 には無い）。ルータは orin の `rmw_zenohd`。

| 送信 | 受信 | ボードからボード（1 秒に 1 通） | orin の `ros2 topic pub` → ボード | ボード → orin の `ros2 topic echo` |
|---|---|---|---|---|
| EV Board | Unit PoE-P4 | 1〜37 番を抜けなく受信 | 40 件中 40 件 | 8〜30 番を抜けなく受信 |
| Unit PoE-P4 | EV Board | 2〜39 番を抜けなく受信 | 40 件中 40 件 | 9〜32 番を抜けなく受信 |

- 約 40 秒ずつの確認。下の「ログのスレッドのスタック」の修正の後も、同じ組み合わせで、ボード間は 38 件ずつ、orin からは 40 件ずつ、抜けなし
- PoE での給電は未確認
- コンソールと書き込みは USB Serial/JTAG。`tools/hw_test.sh` での書き込みは未確認（`esptool` で 0x2000 に書いた）
- **起動ローダの表示の後、`*** Booting Zephyr` が出ずに止まる場合**: EV Board で、別のファームから書き換えた直後に起きた。CPU のコア 1 が停止したまま残り、Zephyr のシステムタイマー（コア 1 の停止中は止まる設定）が進まないため、Ethernet の初期化の待ちから抜けない（JTAG で確認）。通常のリセットでは直らず、`esptool --after watchdog-reset` で書き込むと直った。その後は通常のリセットでも起動する

**LAN の切断からの復帰（2026-12-30）**: LAN のケーブルを抜いて戻すと、2 台とも、送信側（`pub_string`）でも受信側（`sub_string`）でも、再起動なしで復帰した。1 秒に 1 通、相手は orin。

| ボード | 役割 | 切れていた時間（ping） | 再開まで（ping が戻ってから） | 届かなかった件数 |
|---|---|---|---|---|
| Unit PoE-P4 | 送信 | 約 33 秒 | 約 3 秒 | 36 件 |
| Unit PoE-P4 | 受信 | 約 71 秒 | 約 2 秒 | 73 件 |
| EV Board | 送信 | 約 40 秒 | 約 1 秒 | 41 件 |
| EV Board | 受信（1 回目） | 約 10 秒 | 約 6 秒 | 15 件 |
| EV Board | 受信（2 回目） | 約 65 秒 | 約 2 秒 | 67 件 |

- 切れている間のメッセージは届かず、送り直しもされない。再開後の約 90 秒以上は、どの回も抜けなし
- 送信側では、復帰するまで `z_publisher_put failed: zenoh err -100` が続き、ログの一部が捨てられた
- この前に、Unit PoE-P4 のボード側で LAN を抜いたとき、USB の接続が約 2 秒切れて、起動し直したことが 1 回あった（表には入れていない。再起動の後は、自動で送信を再開した）。スイッチングハブ側で抜いた 2 回では起きていないので、LAN の切断そのものが原因ではないとみられる。抜く力で USB の接触が切れた可能性があるが、確かめていない

**ログのスレッドのスタック**: 既定の 768 バイトでは、起動直後に停止することがあった（`service_add_two_ints` を 10 回ずつ起動して、成功は Unit PoE-P4 が 2 回、EV Board が 1 回）。ログのスレッドの余りは 116 バイトしかなく、同じスタックに割り込みの退避領域が重なるとあふれる。止まったボードでは、スタックのすぐ下にあるログの変数が壊れ、不正なアドレスへ飛んでいた（JTAG で確認）。`Kconfig.esp32p4` で 2048 に増やすと、14 回ずつの起動がすべて成功し、余りは 1396 バイトになった。

### Service、Action、Parameter、長いメッセージ（2026-12-29、Zephyr 4.5.1）

相手は orin。P4 は、H743 と同時に試すため `CONFIG_MROS_Z_DOMAIN_ID=10` でビルドした（上のスタックの修正の後の版）。

| サンプル | 確認したこと | H743 | Unit PoE-P4 | EV Board |
|---|---|---|---|---|
| `service_add_two_ints` | 100 回の呼び出し（負の数、64 ビットの大きな数を含む） | 100 回（平均 1.1 ms） | 100 回（平均 1.2 ms） | 100 回（平均 1.4 ms） |
| `client_add_two_ints` | orin の Server を 1 秒ごとに約 35 秒呼び出す | 合格 | 合格 | 合格（下の注） |
| `pub_long_string_sub_crc` | 4343 バイトの String を約 32 秒 | 32 件、CRC の不一致 0 | 32 件、不一致 0 | 32 件、不一致 0 |
| `parameter_cpp` | list、get、describe、4 つの型の `set`、範囲外と型違いの拒否、`set` と読み返しを 100 回 | 合格（下の注） | 合格 | 合格 |
| `action_fibonacci` | order 5 の完了と feedback、order 47 の拒否、途中の Cancel | 合格 | 合格 | 合格 |

- 注: H743 の `parameter_cpp` は、書き込んだ直後の最初の 1 回だけ応答がなかった（6 回とも。2 回目からは成功）。EV Board の `client_add_two_ints` も、起動直後の最初の 1 回だけ失敗した。リセット前や直前の試験の Server がルータに残る現象（[#49](https://github.com/yamati-kz/mrosz-test/issues/49)）とみられるが、原因は確かめていない

### M5Stack Basic と LAN Module 13.2（2026-12-29、Zephyr 4.5.1）

チップは ESP32-D0WDQ6-V3、フラッシュ 16 MB。モジュールの切り替えは CS = G5、RST = G0、INT = G35。Zephyr に M5Stack Basic のボード定義が無いので、`esp32_devkitc/esp32/procpu` にピンの設定を足してビルドする。

```bash
west build -p -b esp32_devkitc/esp32/procpu mros-z/workspace/pub_string -- \
  -DEXTRA_DTC_OVERLAY_FILE=$PWD/mros-z/platform/boards/espressif/m5stack_basic_lan.overlay
```

| サンプル | 確認したこと | 結果 |
|---|---|---|
| `pub_string` | H743、Unit PoE-P4、EV Board、orin で同時に受信 | 3 台とも 0〜30 番、orin は 0〜27 番を抜けなく受信 |
| `sub_string` | orin の `ros2 topic pub`（1 秒に 2 通）と H743 の `pub_string` を同時に受信 | orin から 40 件中 40 件、H743 から 2〜31 番を抜けなく受信 |
| `sub_string` | リセットを 8 回 | 8 回とも起動して受信 |
| `service_add_two_ints` | orin から 100 回の呼び出し | 100 回とも正しい応答（平均 9.2 ms） |
| `pub_long_string_sub_crc` | 4343 バイトの String を orin と往復 | 32 件、CRC の不一致 0 |
| `client_add_two_ints` | orin の Server を 1 秒ごとに約 35 秒呼び出す | 34 回とも成功 |
| `action_fibonacci` | order 5 の完了と feedback、order 47 の拒否、途中の Cancel | 合格 |
| `parameter_cpp` | list、get、describe、4 つの型の `set`、範囲外と型違いの拒否、`set` と読み返しを 100 回 | 合格 |
| `parameter_cpp` | リセットを 8 回 | 8 回とも起動 |

- 書き込みは `esptool` で 0x1000 に行った。`tools/hw_test.sh` では未確認
- RAM: libc のヒープとスタックを置く後半の領域（93 KB）に入れるため、zenoh-pico のスレッドのスタックを 4 本から 2 本に減らした（1.10.2 で使うのは 1 本）。`parameter_cpp` は、さらに `CONFIG_MAIN_STACK_SIZE` を 12288 にした（`boards/esp32_devkitc_esp32_procpu.conf`）。main の余りは 7,840 バイト
- ログのスレッドのスタックは、既定の 1024 バイトだと余りが 128 バイトだったので、2048 に増やした（余り 1,152 バイト）
- MAC アドレスは overlay に固定で書いてある。同じネットワークで 2 台以上使うときは変える
- LAN のケーブルを約 40 秒抜いて戻すと、再起動なしで復帰した（1 回だけの確認、`pub_string`）。リンクが戻ってから 1 秒ほどで送信が届き始めた。その間の 41〜80 番の 40 件は届かず、送り直しもされない。その後の約 90 秒は抜けなし
- 切断中は、H743 と同じく、シリアルのログが約 20 秒途切れた（[2026-12-30 の修正](#通信が切れたときの復帰の修正2026-12-30zephyr-451)の前の結果）。その後は、復帰するまで `z_publisher_put failed: zenoh err -100` と `net_ctx: DROP: src addr is unspecified` が続く
- その前の 1 回は、ケーブルを抜いたころに本体の電源が途切れて起動し直した（`POWERON_RESET`、原因は未確認）ので、結果に入れていない。起動し直した後は、自動で送信を再開した
- 受信側（`sub_string`、H743 が送信）でも、約 33 秒抜いて戻すと、再起動なしで復帰した（1 回だけの確認）。リンクが戻ってから約 13 秒後に受信を再開し、38〜82 番の 45 件は届かなかった（orin には抜けなく届いている）。その後の約 75 秒は抜けなし
- 連続動作: `pub_long_string_sub_crc` を約 2 時間動かした（1 回だけの確認、1 秒に 1 回、4343 バイトを orin と往復）。orin が受信した 7,216 件はすべて同じ内容で、M5Stack に返した CRC も 7,216 件すべて一致した。orin の受信が 1.6 秒を超えて空いたことは無く、再起動も 0 回。5 秒ごとの ping は 1,444 回とも応答あり。ヒープの使用量の推移は測っていない
- `multi_threaded_executor` は、Executor のスレッドのスタックが加わって内蔵 RAM に 1,440 バイト入りきらなかったので、libc のヒープを 12288 から 8192 バイトに減らした（`boards/esp32_devkitc_esp32_procpu.conf`）。後半の領域（93 KB）の使用率は 97.2%
- 2 時間を超える動作、液晶と SD カードの併用は未確認

### NUCLEO-H743ZI2（2026-12-29、Zephyr 4.5.1）

Zephyr を 4.4.0 から 4.5.1 に上げた版で確認した。ルータは orin の `rmw_zenohd`。

| サンプル | 確認したこと | 結果 |
|---|---|---|
| `pub_string` | orin の `ros2 topic echo` で受信 | 4〜26 番の 23 件を抜けなく受信 |
| `sub_string` | orin の `ros2 topic pub`（1 秒に 2 通）を受信 | 40 件中 40 件 |
| `sub_string` | Unit PoE-P4 の `pub_string` を受信 | 675〜698 番の 24 件を抜けなく受信 |

- エラーと警告のログはなし。約 30 秒ずつの確認
- LAN のケーブルを約 15 秒抜いて戻すと、再起動なしで復帰した（1 回だけの確認、`pub_string`）。ping が戻ってから約 15 秒後に、送信が orin へ届き始めた。その間の 55〜88 番の 34 件は届かず、送り直しもされない。その後は抜けなし
- 切断中は、シリアルのログも約 25 秒途切れた（後からまとめて出て、59 件のログが捨てられた。[2026-12-30 の修正](#通信が切れたときの復帰の修正2026-12-30zephyr-451)の前の結果）。ログが止まっていても、プログラムは動いていることがある。つなぎ直した直後の `z_publisher_put failed: zenoh err -100` は、ルータに再接続するまで続く
- 受信側の切断は、[下の修正](#通信が切れたときの復帰の修正2026-12-30zephyr-451)を入れた版で確認した

### ESP32-S3（2026-12-30、Zephyr 4.5.1）

ESP32-S3（v0.1、フラッシュ 16 MB）と Wi-Fi。4.5.1 に上げて Wi-Fi のバイナリ（blob）も取り直した版で確認した。ルータは orin の `rmw_zenohd`。

| サンプル | 確認したこと | 結果 |
|---|---|---|
| `pub_string` | orin で受信 | 3〜32 番の 30 件を抜けなく受信 |
| `sub_string` | orin からの送信（1 秒に 2 通）を受信 | 40 件中 40 件 |
| `sub_string` | 同時に H743 の `pub_string` を受信 | 32778〜32816 番の 39 件を抜けなく受信 |

- 約 30〜40 秒ずつの確認。書き込みは `tools/hw_test.sh`
- Wi-Fi は 2 回の起動とも自動でつながった。起動から IP アドレスの取得まで約 3 秒と約 6 秒
- エラーの表示は、影響のない `tid ... is in use!` の 1 行だけ（[esp32s3.md](esp32s3.md)）

### 全サンプルの確認（2026-12-30、Zephyr 4.5.1）

H743、ESP32-S3、Unit PoE-P4、EV Board、M5Stack Basic の 5 台で、`main`（`ed633f0`）のサンプル 27 本を試した。ESP32-S3 だけは `esp32s3_wifi_sample` を足した 28 本。相手は orin（ROS 2 Jazzy、rmw_zenoh_cpp）で、混ざらないようボードごとに `CONFIG_MROS_Z_DOMAIN_ID` を分け、5 台を同時に動かした。**5 台とも、すべてのサンプルが合格した**（下の注の 1 件は、設定を変えた後）。

| サンプル | 合格の条件 | H743 | ESP32-S3 | Unit PoE-P4 | EV Board | M5Stack Basic |
|---|---|---|---|---|---|---|
| `pub_string` | 番号の抜けなし | 26 件 | 26 件 | 26 件 | 26 件 | 25 件 |
| `ros2_talker` | 番号の抜けなし（周期） | 51 件（0.498 秒） | 51 件（0.500 秒） | 51 件（0.500 秒） | 51 件（0.500 秒） | 51 件（0.500 秒） |
| `service_add_two_ints` | 100 回とも正しい応答（平均） | 1.4 ms | 10.1 ms | 1.3 ms | 1.5 ms | 9.1 ms |
| `client_add_two_ints` | 約 35 秒、失敗 0 | 35 回 | 24 回 | 34 回 | 34 回 | 34 回 |
| `pub_long_string_sub_crc` | 4343 バイト、CRC の不一致 0 | 32 件 | 26 件 | 30 件 | 30 件 | 31 件 |

次のサンプルは、5 台とも同じ条件で合格した。

| サンプル | 合格の条件 |
|---|---|
| `sub_string`、`ros2_listener`（ESP32-S3 は `esp32s3_wifi_sample` も） | 40 件を送り、ボードの表示が 40 件とも順番どおりに一致 |
| `sub_uint16`、`sub_pose`、`sub_imu` | 30 件、20 件、20 件を送り、表示した値がすべて一致（`UInt16` は 0 と 65535 を含む） |
| `pub_float32`、`pub_twist`、`pub_imu`、`pub_image` | 約 20 秒の受信で抜けがなく、値（`Image` は全画素）がすべて一致 |
| `echoreply_string` | 40 件（うち 1 件は 500 文字）が、同じ内容で返る |
| `echoback_string` | orin が折り返したメッセージを受信 |
| `echoreply_wstring` | `host/check_wstring.py` の 7 件 |
| `executor` | `/chatter` を抜けなく受信、`/reply` を 60 件中 60 件 |
| `multi_threaded_executor` | `/chatter`（0.1 秒ごと）を約 30 秒抜けなく受信、`/work` の 12 件がすべて終わり、2 つ同時に動く |
| `qos` | `host/check_qos.py` と、ボードが受けた `/config` |
| `parameter_cpp` | list、get、describe、4 つの型の `set`、範囲外と型違いの拒否、`set` と読み返しを 100 回 |
| `action_fibonacci`、`ros2_action_server`、`ros2_action_server_not_composable` | order 5 の完了と feedback、範囲外の拒否、途中の Cancel |
| `action_client_fibonacci` | orin の Server に、完了と Cancel を交互に 5 回以上、失敗 0 |
| `mturtle_teleop` | シリアルから送ったキーの `Twist` 10 件がすべて一致（`turtlesim` は使っていない） |
| `cpp_check` | `OK` が 10 回以上、`NG` は 0 |

- 約 10〜60 秒ずつの確認。試験中の再起動はなし。エラーと警告の表示は、ESP32-S3 の影響のない `tid ... is in use!` だけ。短い間に続けて送る試験では、ログの一部が捨てられた（`messages dropped`）
- 注: M5Stack Basic の `multi_threaded_executor` は、最初は RAM が足りずビルドできなかった。設定を変えた後に合格した（上の M5Stack Basic の節）
- M5Stack Basic の `action_client_fibonacci` は、最初の 2 回は、Goal の途中で orin の Server を止めた試験側の誤りで不合格になった。Server を先に止めないようにすると、6 回とも成功
- `multi_threaded_executor` の `/chatter` の受信の間隔は、ふだんは最大約 0.1 秒だが、Unit PoE-P4 で 2.25 秒、ESP32-S3 で 1.17 秒空いた回が 1 回ずつあった（抜けはない）。2 回ずつやり直しても出ず、原因は分かっていない
- 同じサンプルをすぐに書き直すと、ルータに残った前の接続を orin がつながったと見て、ボードがつながる前に送ることがある（[#49](https://github.com/yamati-kz/mrosz-test/issues/49)）。ESP32-S3 で 1 回、このために `/work` の最初の 2 件が届かなかった
- `tools/hw_test.sh` は使わず、P4 は 0x2000、M5Stack Basic は 0x1000、ESP32-S3 は 0x0 に `esptool` で書いた

### 5 台同時の約 2 時間の連続動作（2026-12-30、Zephyr 4.5.1）

`pub_long_string_sub_crc` を 5 台で同時に約 2 時間動かした（1 回だけの確認）。1 秒に 1 回、4343 バイトを orin へ送り、orin が返す CRC をボードで照合する。Domain ID はボードごとに分けた。ESP32-S3 は Wi-Fi、ほかは有線 LAN。

| | H743 | ESP32-S3 | Unit PoE-P4 | EV Board | M5Stack Basic |
|---|---|---|---|---|---|
| orin が受信（内容の違い） | 7,250 件（0） | 7,208 件（0） | 7,215 件（0） | 7,216 件（0） | 7,215 件（0） |
| ボードで CRC が一致（不一致） | 7,250 件（0） | 7,208 件（0） | 7,215 件（0） | 7,216 件（0） | 7,215 件（0） |
| 5 秒ごとの ping（応答なし） | 1,442 回（0） | 1,425 回（0） | 1,442 回（0） | 1,442 回（0） | 1,442 回（0） |

- 5 台とも、動作中の再起動、エラー表示、シリアルの切断は 0 回。orin の受信が 1.6 秒を超えて空いたことも無い
- ボードの送信の数は、受信より 11〜15 件多い。記録の終わりに orin 側を約 15 秒早く止めたためと、起動直後の、orin とつながる前の送信のため
- H743 は、300 秒に約 302 件と、ほかのボードより約 0.5% 速く送った。時計が速い既知のずれ（[clock](clock.md)）と同じ向きで、大きさも近い
- ヒープの使用量の推移、2 時間を超える動作、動作中の LAN と Wi-Fi の切断は、この試験では見ていない

### 通信が切れたときの復帰の修正（2026-12-30、Zephyr 4.5.1）

ESP32-S3 の Wi-Fi を切る試験で、復帰に時間がかかる不具合が見つかった。

- 原因: ネットワークが切れると、Zephyr は TCP の接続を閉じ、`recv()` は待たずに失敗し続ける。zenoh-pico（client）はこれを受信のタイムアウトと区別せずにすぐ読み直すので、CPU を使い続ける。優先度の低いスレッド（ESP32-S3 の Wi-Fi ドライバ、ログ）が動けず、有線のボードでもログが途切れていた
- 修正: `src/mros_z_zenoh_hooks.c` で、タイムアウト以外の受信のエラーなら、すぐセッションを開き直す（zenoh-pico は変更しない）。切れると `connection closed, reopening the session` が 1 行出る

修正した版での確認（どれも再起動なし。1 秒に 1 通、相手は orin）:

| ボード | 役割 | 切断 | 復帰 | 届かなかった件数 |
|---|---|---|---|---|
| ESP32-S3 | 送信と受信を同時に | Wi-Fi を 5、15、30（3 回）、90 秒 | 6 回とも復帰（[esp32s3](esp32s3.md#wi-fi-の切断2026-12-30zephyr-451)） | 切れている間と、つなぎ直しの間の分 |
| H743 | 送信 | LAN を約 66 秒 | ping が戻ってから約 2 秒 | 68 件 |
| EV Board | 送信 | LAN を約 69 秒 | ping が戻ってから約 1 秒 | 71 件 |
| M5Stack Basic | 送信 | LAN を約 9 分 | ping が戻ってから約 1 秒 | 552 件 |
| Unit PoE-P4 | 送信と受信を同時に | LAN を約 67 秒 | ping が戻ってから 1〜2 秒 | 送信 68、受信 69 件 |
| H743 | 送信と受信を同時に | LAN を約 119 秒 | ping が戻ってから約 1 秒 | 送信 121、受信 119 件 |
| EV Board | 送信と受信を同時に | LAN を約 109 秒 | ping が戻ってから 1 秒以内 | 送信 110、受信 109 件 |
| M5Stack Basic | 送信と受信を同時に | LAN を約 110 秒 | ping が戻ってから 1〜2 秒 | 送信 111、受信 112 件 |

- 有線の 4 台は、どの行も 1 回だけの確認で、LAN のケーブルをハブ側で抜いて戻した。切断中のシリアルのログの途切れは、約 2 秒以下になった（修正前は、H743 が約 25 秒、EV Board が約 35 秒、M5Stack Basic が約 20 秒）
- 普段の動作への影響の確認: H743 の `pub_long_string_sub_crc` で 51 件とも CRC が一致。切断の前の約 10 分は、H743、EV Board、M5Stack Basic とも抜けなし
- ルータなし（peer）の接続は、この修正の対象外

**ボードの側から自動で切る試験**: 試験用のアプリ（今は [`tools/link_cut_test.py`](#通信の切断の試験toolslink_cut_testpy) で動かせる）から `net_if_carrier_off()` と `net_if_carrier_on()` を呼ぶと、ケーブルを抜かずに同じ処理を起こせる。有線の 4 台で、送信と受信を同時に動かし、4 回ずつ切った。16 回とも再起動なしで復帰した。

| 切断 | 途切れた時間（4 台の送信と受信） | 再開まで（ping が戻ってから） |
|---|---|---|
| 5 秒 | 8〜10 秒 | 2〜4 秒 |
| 30 秒（2 回） | 54〜58 秒 | 24〜27 秒 |
| 110 秒 | 110〜112 秒 | 2 秒以内 |

- 110 秒の結果は、手で抜いた約 110〜119 秒の結果とほぼ同じ。5 秒と 30 秒は、この方法だけの結果で、同じ条件（送信と受信を同時に、修正した版）では手で抜いて比べていない
- 30 秒の切断で復帰が遅いのは、前の接続がルータに残っている間、つなぎ直しが断られるためとみられる（[esp32s3](esp32s3.md#負荷と-wi-fi-の切断2026-12-24)）。ルータ側のログは見ていない
- この方法で分かるのは、リンクが切れた後のソフトの動きだけ。コネクタの接触や、抜いたときに電源が途切れる問題は、手で抜かないと見つからない

### 実機テストの道具（`tools/hw_test.sh`）

`-b` のボードで、書き込みの方法とシリアルポートの既定値が決まる。`tools/hw_sweep.sh` にも同じ `-b` と `-p` を渡せる。

| ボード（`-b`） | 書き込み | シリアルポートの既定 | 確認 |
|---|---|---|---|
| `nucleo_*`（省略時は `nucleo_h743zi`） | `west flash -r openocd` | `/dev/ttyACM0` | 実機（H743） |
| `esp32s3_devkitc/esp32s3/procpu` | `west flash --esp-device <ポート>` | `/dev/serial/by-id` の CP2102N | 実機 |
| その他（NXP、Renesas など） | `west flash`（west の既定の runner） | なし（`-p` が必須） | **未確認** |

- ESP32-S3 では、ビルドに `~/.config/mros-z/wifi.conf` を自動で足す（場所は環境変数 `WIFI_CONF` で変えられる）
- `/dev/ttyACM*` の番号は、電源や USB をつなぎ直すと変わる。2026-12-31 に全体の電源が入り直したあとは、`/dev/ttyACM0` が Unit PoE-P4、H743 が `/dev/ttyACM3` になった。複数のボードをつないでいるときは、`ls -l /dev/serial/by-id` で確かめ、`-p` に by-id の名前を渡す（H743 は `*STLINK*`）
- その他のボードで `-p` を必須にしているのは、つながっている別のボードのログを読んで、誤って合格にしないため

### 通信の切断の試験（`tools/link_cut_test.py`）

有線 LAN のボードで、通信が切れたあとの復帰を、ケーブルに触れずに確かめる。試験用のアプリ（`tests/zephyr/link_cut`）をビルドして書き込み、ボードの側からリンクを 5、30、30、110 秒切って戻す。その間、ボードと orin で 1 秒に 1 通ずつ送り合う。1 台で約 7 分かかる。

```bash
tools/link_cut_test.py                     # NUCLEO-H743ZI2（ポートは ST-LINK を自動で探す）
tools/link_cut_test.py -b esp32p4_function_ev_board/esp32p4/hpcore -p /dev/serial/by-id/<ポート>
tools/link_cut_test.py -b esp32_devkitc/esp32/procpu -p /dev/serial/by-id/<ポート> -- \
    -DEXTRA_DTC_OVERLAY_FILE=$PWD/platform/boards/espressif/m5stack_basic_lan.overlay
tools/link_cut_test.py -c "5 30" -t 30     # 切る秒数と、再開までの上限の秒数（既定 35）を変える
```

- 合格の条件: 切るたびに、切っている間は届かず、つないでから上限の秒数以内に送信と受信の両方が再開すること。つながっている間に、抜けと 5 秒を超える停止が無いこと。ボードの再起動とシリアルの途切れが無いこと
- 複数のボードで同時に動かすときは、`-d` の Domain ID をボードごとに変える
- 終了コードは `hw_test.sh` と同じ（0=合格、1=不合格、2=ビルド・書き込み・準備の失敗）。相手役は、ssh で orin に渡して動かすので、置いておく必要はない
- Wi-Fi のボード（ESP32-S3）には使えない。ケーブルやコネクタ、抜いたときの電源の問題は、手で抜かないと見つからない

実機での確認（2026-12-30、Zephyr 4.5.1。H743、Unit PoE-P4、EV Board、M5Stack Basic で同時に、4 回ずつ切断）:

| 切断 | つないでから再開まで（4 台の送信と受信） |
|---|---|
| 5 秒 | 3〜5 秒 |
| 30 秒（2 回） | 23〜28 秒 |
| 110 秒 | 2 秒以内 |

- 4 台とも合格。書き込みも、この道具（`west flash`）で 4 台とも行えた
- **M5Stack Basic で、未解明の停止が 1 回あった**。この前に流した 1 回目で、リンクを切っていないのに、送信と受信の両方が約 10 秒止まった。ボードからの 10 件は、あとでまとめて届いた（抜けなし）。受信は、戻る前に次の切断が始まった。ほかの 3 台は、同じ回で止まっていない。2 回目では起きなかった。あとで約 3 時間調べたが、再現していない（[次の節](#m5stack-basic-の停止の調査2026-12-31zephyr-451)）
- 1 回目の記録から、判定の不備も直した（つながっている間の停止を見逃す、書き込み前の古いログを数える、シリアルの遅れで時刻がずれる）。直した判定では、1 回目の記録は M5Stack Basic だけが不合格になる

### M5Stack Basic の停止の調査（2026-12-31、Zephyr 4.5.1）

上の約 10 秒の停止を、条件を変えて調べた。**再現せず、場所も原因も分かっていない**。直したものも無い。

| 記録 | M5Stack Basic（ボード→ROS 2 / ROS 2→ボード） | 抜け | 2.5 秒を超える停止 |
|---|---|---|---|
| リンクを切らずに 2 時間 | 7,199 / 7,198 件 | 0 | 0 回 |
| 30 秒の切断を 40 回（約 1 時間） | 1,551 / 1,512 件。40 回とも再開（つないでから 22.8〜27.2 秒） | 切断と再開待ちの分だけ（1 回に 53〜56 件） | 0 回 |

- どちらも、1 秒に 1 通ずつ両方向に送り合った。再起動は無く、ボード側の TCP の再送も 0 回。切らない記録では、W5500 にも、60 秒ごとの確認で、読み残しや処理待ちの割り込みは無かった
- 比べるために、H743 と Unit PoE-P4 を、リンクを切らずに同時に記録した。どちらも、抜けも 2.5 秒を超える停止も 0
- EV Board は記録できなかった。ping には応答したが、シリアルには何も出ず、ルータにもつながっていなかった。その前に、ボード、orin、PC の電源が一斉に入り直している。原因は調べていない
- 停止は、30 秒の切断から再開した約 5 秒後に起きていた。40 回で 0 回でも、1 回の切断あたり最大 7% ほどの確率で起きる可能性は残る（95% の上限の目安）
- 停止した回とは、条件が違う。そのときは、有線の 4 台を同時に 5、30、30、110 秒切り、つないだあと 40 秒で次を切った。今回切ったのは M5Stack Basic だけで、30 秒だけ、間隔は 60 秒。4 台を同時に切る条件での長い記録は、まだ行っていない

調べるのに使った道具（記録に使ったものを、リポジトリに入れるときに整理した）:

- `CONFIG_LINK_CUT_W5500_MONITOR=y`（`tests/zephyr/link_cut`）: 受信が 2.5 秒以上止まっている間、W5500 と TCP の状態を 1 秒ごとに `MON` の行に出す。W5500 のボード専用
- `tools/link_cut_log.py`: 複数のボードと、ルータ側の TCP の状態を同時に記録し、停止、抜け、再開までの時間を数える。書き込みは行わない
- 整理した版は、M5Stack Basic（`MON` あり）と H743（なし）で約 2 分半ずつ動かし、5 秒と 30 秒の切断からの再開と、記録、集計を確かめた

```bash
# ~/mros-z_ws で実行する（venv を有効にしておく）。切らない場合は LINK_CUT_SECONDS を "" にする
west build -p always -b esp32_devkitc/esp32/procpu -d build_link_cut_mon mros-z/tests/zephyr/link_cut -- \
    -DEXTRA_DTC_OVERLAY_FILE=../../../platform/boards/espressif/m5stack_basic_lan.overlay \
    '-DCONFIG_MROS_Z_LOCATOR="tcp/192.168.0.11:7447"' -DCONFIG_MROS_Z_DOMAIN_ID=4 \
    -DCONFIG_LINK_CUT_W5500_MONITOR=y '-DCONFIG_LINK_CUT_SECONDS="30 30 30"' -DCONFIG_LINK_CUT_SETTLE_SECONDS=60
west flash -d build_link_cut_mon --esp-device /dev/serial/by-id/<ポート>
mros-z/tools/link_cut_log.py -s 300 -o ~/link_cut_log m5=4:/dev/serial/by-id/<ポート>   # 名前=Domain ID:ポート
```

型番ごとの差分は `platform/boards/<メーカ>/Kconfig.<系列>` に分け、`Kconfig` から `rsource` で読み込む。ビルド対象のボードは `platform/boards/<メーカ>/targets` に書く（[architecture.md](architecture.md)）。

## ボードを追加する

1. まず、何も足さずにビルドする

   ```bash
   west build -p -b <ボード名> mros-z/workspace/pub_string
   ```

2. ビルドの最後に出る RAM の使用率を見る。足りないか余裕がなければ、`platform/boards/<メーカ>/Kconfig.<系列>` に差分を書き、同じ場所の `Kconfig` に `rsource "Kconfig.<系列>"` を足す（`Kconfig` は、作るだけで読み込まれる）

   ```
   if SOC_MCXN947_CPU0

   configdefault HEAP_MEM_POOL_SIZE
   	default 120000

   endif
   ```

   条件には、マイコンの違いなら `SOC_...`、基板の違いなら `BOARD_...` を使う

3. `build/zephyr/.config` で、書いた値になっているか確かめる（上の「優先される」場合に気付くため）
4. ハードウェア乱数（`CONFIG_ENTROPY_GENERATOR`）と、Ethernet か Wi-Fi のドライバが Zephyr にあるか確かめる
5. `platform/boards/<メーカ>/targets` にボード名を足す
6. `.github/workflows/ci.yml` の `matrix.include` に、代表のサンプルを足す
