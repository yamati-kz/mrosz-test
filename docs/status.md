# 実装と確認の状況

[← README に戻る](../README.md)

実機の結果は、2026-12-26 の構成変更（時計の補正の削除、ディレクトリの移動）より前のものを含む。構成変更の後の版では、すべてのサンプル（NUCLEO-H743ZI2 で 27 本、ESP32-S3 で 28 本）が、実機でそれぞれ一度は通った（[2026-12-27 の節](#構成変更の後の実機確認2026-12-27)）。ルータなしの接続は、構成変更の後には確認していない。いちばん新しい結果は、次の節の Zephyr 4.5.1 での確認。

## Zephyr 4.5.1 での 5 台の確認（2026-12-29〜30）

Zephyr を 4.4.0 から 4.5.1 に上げ、5 台で確認した。相手は orin（ROS 2 Jazzy、rmw_zenoh_cpp）で、ルータ（`rmw_zenohd`）を経由する。件数と条件は [boards](boards.md#全サンプルの確認2026-12-30zephyr-451) にある。

| ボード | ネットワーク | 全サンプル | 5 台同時の約 2 時間の連続動作 | 切断からの復帰 |
|---|---|---|---|---|
| NUCLEO-H743ZI2 | 有線 LAN | 27 本とも合格 | 7,250 件、異常なし | 送信側と受信側で復帰（約 15〜119 秒） |
| ESP32-S3-DevKitC-1 | Wi-Fi | 28 本とも合格 | 7,208 件、異常なし | 送信、受信とも復帰（Wi-Fi を 5〜90 秒、6 回） |
| M5Stack Unit PoE-P4 | 有線 LAN | 27 本とも合格 | 7,215 件、異常なし | 送信側と受信側で復帰（約 33、71 秒） |
| ESP32-P4-Function-EV-Board | 有線 LAN | 27 本とも合格 | 7,216 件、異常なし | 送信側と受信側で復帰（約 10〜109 秒） |
| M5Stack Basic と LAN Module 13.2 | 有線 LAN（W5500） | 27 本とも合格 | 7,215 件、異常なし | 送信側と受信側で復帰（約 33 秒〜9 分） |

- 連続動作は `pub_long_string_sub_crc`（1 秒に 1 回、4343 バイトを往復）で、1 回だけの確認。「異常なし」は、内容の違い、CRC の不一致、動作中の再起動、エラー表示、ping の応答なしがどれも 0 で、orin の受信が 1.6 秒を超えて空かなかったこと
- 切断は、有線のボードでは LAN のケーブルを抜いて戻し、ESP32-S3 ではボードの側から Wi-Fi を切る試験。有線は、どの条件も 1〜2 回だけの確認。有線の 4 台では、ボードの側から自動で切る試験も 4 回ずつ行い、すべて復帰した（[boards](boards.md#通信が切れたときの復帰の修正2026-12-30zephyr-451)）。再起動なしで復帰したが、切れている間のメッセージは届かず、送り直しもされない

この確認で直したもの:

| ボード | 問題 | 対処 |
|---|---|---|
| ESP32-P4 の 2 台 | ログのスレッドのスタックが足りず、起動直後に停止することがあった | 768 から 2048 バイトに増やした |
| M5Stack Basic | RAM が足りず、`multi_threaded_executor` をビルドできなかった | このサンプルだけ、libc のヒープを 12288 から 8192 バイトに減らした |
| すべて（ESP32-S3 で見つかった） | 通信が切れると、受信のエラーをくり返して CPU を使い続け、Wi-Fi ドライバやログが動けなくなる | すぐセッションを開き直すようにした（[boards](boards.md#通信が切れたときの復帰の修正2026-12-30zephyr-451)） |

残っていること:

- `multi_threaded_executor` で、受信の間隔が Unit PoE-P4 で 2.25 秒、ESP32-S3 で 1.17 秒空いた回が 1 回ずつあった（ふだんは最大約 0.1 秒。抜けはない）。2 回ずつやり直しても出ず、原因は分かっていない
- M5Stack Basic で、リンクを切っていないのに送受信が約 10 秒止まったことが 1 回あった。切らずに 2 時間、30 秒の切断を 40 回の記録では再現せず、原因は分かっていない（[boards](boards.md#m5stack-basic-の停止の調査2026-12-31zephyr-451)）
- 2 時間を超える動作、ヒープの使用量の推移、AP の電源断からの復帰
- Unit PoE-P4 のボード側で LAN を抜いたときに、USB の接続が切れて起動し直したことが 1 回あった。ハブ側で抜いた 2 回では起きていない。原因は確かめていない（[boards](boards.md#esp32-p42026-12-29zephyr-451)）

## 構成変更の後の実機確認（2026-12-27）

この節は Zephyr 4.4.0 での結果。

### Topic の基本（`main` の `6a43165`）

| ボード | サンプル | 結果 |
|---|---|---|
| NUCLEO-H743ZI2 | `pub_string` | orin の ROS 2 で 1〜29 番の 29 件を受信、抜けなし |
| NUCLEO-H743ZI2 | `sub_string` | orin から送った通し番号付きの 100 件をすべて受信 |
| NUCLEO-H743ZI2 | `ros2_talker` | 周期は平均 2.014 Hz（`ros2 topic hz` で約 45 秒、間隔 0.495〜0.498 秒）。補正なしの見込み（約 2.013 Hz、[clock](clock.md)）とほぼ同じ |
| ESP32-S3-DevKitC-1 | `pub_string` | H743 の `sub_string` で 1〜47 番の 47 件、orin で 1〜44 番の 44 件を受信、どちらも抜けなし（件数の差は、記録を終えた時刻の違い） |

- どちらのボードの `pub_string` も、最初の 1 件（0 番）は届いていない
- H743 のログには、エラーも警告も出ていない。ESP32-S3 では、影響のない `tid ... is in use!` が 1 行出た（[esp32s3](esp32s3.md)）

### Service、Action、Parameter、Executor、QoS（`main` の `e06d303`）

相手は orin（ROS 2 Jazzy、rmw_zenoh_cpp）。

| サンプル | 確認したこと | NUCLEO-H743ZI2 | ESP32-S3-DevKitC-1 |
|---|---|---|---|
| `service_add_two_ints` | 100 回の呼び出し（負の数、64 ビットの大きな数を含む） | 100 回とも正しい。応答は平均 1.2 ms、最大 2.4 ms | 100 回とも正しい。応答は平均 10.3 ms、最大 87 ms |
| `client_add_two_ints` | orin の `add_two_ints_server` を 1 秒ごとに呼び出す | 32 回とも成功（下の注） | 49 回とも成功 |
| `action_fibonacci` | order 5 と 10 の完了、feedback の数と値、order 47 の拒否、途中の Cancel | すべて合格 | すべて合格 |
| `action_client_fibonacci` | orin の `action_server_member_functions` に、完了と Cancel を交互に送る | 4 回とも成功 | 4 回とも成功 |
| `parameter_cpp` | list、get、describe、4 つの型の `set`、範囲外と型違いの拒否、`set` と読み返しを 100 回 | すべて合格 | すべて合格 |
| `executor` | 1 秒ごとの `/chatter` を約 35 秒受信、`/reply` を 60 件送信 | 欠落 0、60 件とも受信 | 欠落 0、60 件とも受信 |
| `multi_threaded_executor` | `host/check_executor.py` で約 40 秒 | 欠落 0、受信間隔は最大 101 ms、`/work` は 2 つ同時に動作 | 欠落 0、受信間隔は最大 121 ms、`/work` は 2 つ同時に動作 |
| `qos` | `host/check_qos.py` と、ボードが受けた `/config` | すべて合格 | すべて合格 |

- 注: H743 の `client_add_two_ints` は、最初の試験で、最初の 2 回の呼び出しが失敗した（その後の 48 回は成功）。このとき本物の Server はまだ起動しておらず、直前まで ESP32-S3 で動いていた同じ名前の Server がルータに残っていたとみられる（[#49](https://github.com/yamati-kz/mrosz-test/issues/49)）。残っていない状態でやり直すと、Server の起動を待ってから、32 回とも成功した
- `service_add_two_ints` と `parameter_cpp` では、短い間に続けて呼んだため、ボードのログの一部が捨てられた（`messages dropped`）。合否は orin 側の結果で判定した

### 残りのサンプル（`main` の `e06d303`）

どちらのボードでも、すべて合格した（`sub_string`、`ros2_talker`、`esp32s3_wifi_sample` は、ESP32-S3 だけ）。

| サンプル | 確認したこと |
|---|---|
| `echoback_string` | orin が折り返した 14 件を、すべてボードが受信 |
| `echoreply_string` | 40 件（うち 1 件は 500 文字）を送り、同じ内容が 40 件返った |
| `echoreply_wstring` | `host/check_wstring.py` の 7 件（空文字、日本語、絵文字、200 文字を含む） |
| `pub_float32`、`pub_twist`、`pub_imu` | 続けて 12 件を受信。抜けがなく、値（`Imu` は 9 要素の配列 3 つも）がすべて一致 |
| `pub_image` | 続けて 12 件（mono8、32x24、768 バイト）を受信。抜けがなく、属性と全画素が一致 |
| `pub_long_string_sub_crc` | 4343 バイトの String。CRC の一致は H743 で 20 件、ESP32-S3 で 19 件、不一致 0 |
| `sub_uint16`、`sub_pose`、`sub_imu` | 30 件、20 件、20 件を送り、ボードの表示がすべて一致（`UInt16` は 0 と 65535 を含む） |
| `mturtle_teleop` | シリアルから 11 個のキー（うち 1 つは速さの変更）を送り、`Twist` 10 件が一致。`turtlesim` の亀が動いた |
| `ros2_listener` | 50 件をすべて受信 |
| `ros2_action_server`、`ros2_action_server_not_composable` | order 8 の完了（feedback 7 回、結果の値も一致）と、途中の Cancel |
| `cpp_check` | `cpp_check: OK` が 10 回以上出て、`NG` は 0 |
| `sub_string`、`esp32s3_wifi_sample`（ESP32-S3） | 50 件ずつ、すべて受信 |
| `ros2_talker`（ESP32-S3） | 40 件を受信、抜けなし。周期は平均 0.500 秒 |

- 1 秒周期の Publisher は、H743 では平均 0.993 秒、ESP32-S3 では 1.000 秒だった。H743 が約 0.7% 速いのは、時計を補正していないため（[clock](clock.md)）
- `echoreply_*`、`ros2_action_server*` と、ESP32-S3 の `mturtle_teleop` では、ボードのログの一部が捨てられた。残ったログに、異常を示す行はなかった

## できていること

| 区分 | 内容 | 詳細 |
|---|---|---|
| Topic | `String`、`WString`、`Float32`、`UInt16`、`Twist`、`Pose`、`Image`、`Imu` など（`.msg` から生成）。2 KB を超えるメッセージは分割して送る | [messages](messages.md) |
| QoS | Topic の reliability、durability（`transient_local`）、depth | [qos](qos.md) |
| Service / Action | どちらも Server と Client | [service](service.md)、[action](action.md) |
| Parameter | `declare_parameter` などの API と、`ros2 param` からの操作 | [parameter](parameter.md) |
| 実行 | Timer、`spin`、`SingleThreadedExecutor`、`MultiThreadedExecutor`（`CallbackGroup`） | [executor](executor.md) |
| 公式サンプル | ROS 2 公式の talker、listener、Action Server 2 種を、無修正でビルド | [rclcpp-compat](rclcpp-compat.md) |
| 接続 | 下の「つなぎ方」の形 | [connection](connection.md) |
| 軽量化 | 使う機能を `CONFIG_MROS_Z_*` で選ぶ。下の「サイズ」 | [footprint](footprint.md) |
| CI | ホストテストと、サンプルのビルド（`pub_image` を除く） | [CI](../README.md#ci8) |

## つなぎ方

| 形 | 設定 | 実機での確認 |
|---|---|---|
| ルータ（`rmw_zenohd`）経由 | 既定（client）。`CONFIG_MROS_Z_LOCATOR` にルータを書く | H743、ESP32-S3 |
| ボード同士（ルータなし） | 待ち受ける側に `CONFIG_MROS_Z_MODE_PEER=y` | H743 と ESP32-S3。30 分で欠落 0（String、1 秒に 1 通） |
| ROS 2 のノードと直接（ノードが待ち受ける） | client のまま、`CONFIG_MROS_Z_LOCATOR` をノードに向ける | H743 と orin。5 分で欠落 0 |
| scouting で相手を探す（IP を書かない） | `CONFIG_MROS_Z_LOCATOR=""` | H743、ESP32-S3 |
| scouting に返事をして、見つけてもらう | `CONFIG_MROS_Z_MODE_PEER=y` と `CONFIG_MROS_Z_SCOUTING_ANSWER=y` | H743。ESP32-S3 と orin のノードから見つかる。orin の talker から 30 分、1,799 通すべて受信 |

相手側（ROS 2 のノードなど）に要る設定と、確認の条件は [docs/connection.md](connection.md) にある。

## サイズ

使う機能だけをリンクし、IPv6 と DNS のリゾルバを外して減らした（#67）。

| ボード | FLASH | RAM |
|---|---|---|
| NUCLEO-H743ZI2（26 サンプル） | 49〜60 KB 減（19〜27%） | 約 14 KB 減 |
| ESP32-S3（8 サンプル、Wi-Fi のドライバを含む） | 約 68 KB 減 | 約 14 KB 減 |

例: H743 の `pub_string` の FLASH は、224,508 → 165,844 バイト。サンプルごとの値は [docs/footprint.md](footprint.md)。

## サンプル（`workspace/`、28 本）

mros2-mbed と同じ名前のもの:

| mros2-mbed | mros-z | 状態 |
|---|---|---|
| `echoback_string` | `workspace/echoback_string` | 実機確認済み |
| `echoreply_string` | `workspace/echoreply_string` | 実機確認済み |
| `pub_float32` | `workspace/pub_float32` | 実機確認済み |
| `sub_uint16` | `workspace/sub_uint16` | 実機確認済み |
| `pub_twist` | `workspace/pub_twist` | 実機確認済み |
| `sub_pose` | `workspace/sub_pose` | 実機確認済み |
| `pub_image` | `workspace/pub_image` | 実機確認済み（mono8、32x24） |
| `pub_long_string_sub_crc` | `workspace/pub_long_string_sub_crc` | 実機確認済み（4343 バイトの String を分割して publish、orin の `host/sub_long_string_pub_crc.py` が返す CRC32 と一致） |
| `mturtle_teleop` | `workspace/mturtle_teleop` | 実機確認済み（シリアルのキー入力で `/turtle1/cmd_vel` に Twist を publish。orin の標準の `turtlesim` で亀が動くことを確認） |
| `mturtle_teleop_joy` | - | 作業中（`feature/mturtle-teleop-joy`。main には未収録）。[TODO.md](../TODO.md) を参照 |
| `pub_camera_image` | - | 未対応 |

mros-z だけのもの:

| 区分 | サンプル |
|---|---|
| Topic | `pub_string`、`sub_string`、`pub_imu`、`sub_imu`、`echoreply_wstring`、`qos` |
| Service / Action | `service_add_two_ints`、`client_add_two_ints`、`action_fibonacci`、`action_client_fibonacci` |
| Parameter / 実行 | `parameter_cpp`、`executor`、`multi_threaded_executor` |
| 公式サンプルの無修正ビルド | `ros2_talker`、`ros2_listener`、`ros2_action_server`、`ros2_action_server_not_composable` |
| ESP32-S3 | `esp32s3_wifi_sample`（Wi-Fi の設定は、ほかのサンプルにも重ねて使う。[docs/esp32s3.md](esp32s3.md)） |
| その他 | `cpp_check`（C++ のビルドの確認だけ） |

ESP32-S3 では、`mturtle_teleop_joy`（作りかけ）を除くすべてのサンプルが、それぞれ一度は通った（一覧は [docs/esp32s3.md](esp32s3.md)）。このうち `action_client_fibonacci` と `qos` は、最初は失敗し、やり直して通った（#67）。mros2-esp32 だけにある `m5stack_sample`（M5Stack 向け）は未対応。

## 既知の問題

| 問題 | 状態 |
|---|---|
| 送信が続くと、TCP の送信が途中で切れ、以後の送信がすべて失敗し続ける（`zenoh err -100`）。ESP32-S3（Wi-Fi）の起動直後にまれに、H743 では約 4 KB の publish で起きた | mROS Z の側で直した（[README](../README.md#ビルド手順)）。ESP32-S3 の `action_client_fibonacci` は 30 回中 30 回成功（修正前は 28 回中 3 回失敗）。原因は [docs/esp32s3.md](esp32s3.md) |
| ESP32-S3（Wi-Fi）が 30 秒切れると、つなぎ直したあとに送受信が止まることがある | mROS Z の側で直した（[README](../README.md#ビルド手順)）。4.5.1 では、30 秒の切断から 38〜40 秒で復帰する。[docs/esp32s3.md](esp32s3.md) |
| Parameter の `set` で、まれに `abort()` する（[#26](https://github.com/yamati-kz/mrosz-test/issues/26)） | zenoh-pico 1.10.2 では、H743 と ESP32-S3 のどちらでも再現しない（起動直後からの `set` 160 回ずつと、約 2 時間の連続運転で `set` 9,000 回以上ずつ）。原因は未特定のまま、2026-12-28 に Issue を閉じた。再発したら開き直す。[docs/parameter.md](parameter.md) |
| NUCLEO-H743ZI2 の時計が約 1% 速い（[#20](https://github.com/yamati-kz/mrosz-test/issues/20)） | ST-LINK が出す 8 MHz のずれが原因。mROS Z では補正しない。対処は [docs/clock.md](clock.md) |
| peer のボードで、切れた相手の情報が残る（[#64](https://github.com/yamati-kz/mrosz-test/issues/64)） | mROS Z の側で直した（[README](../README.md#ビルド手順)） |

ほかの課題（未確認の項目、未対応の機能）は [TODO.md](../TODO.md) にある。

## これまでの流れ

| 時期（2026 年） | 主な内容 |
|---|---|
| 12/1〜12/5 | 雛形を作り、H743 と ROS 2 の間で String の送受信を確認 |
| 12/7〜12/8 | CI、`.msg` からの生成、Service、Action、`SingleThreadedExecutor`、公式 Action Server の無修正ビルド |
| 12/9〜12/14 | mros2 系に合わせたディレクトリ構成（`platform/`、`workspace/`）、`mturtle_teleop`、大きなメッセージの分割送信 |
| 12/15 | 接続切れと再接続のくり返しを修正（lease、#42）。zenoh-pico を fork の 1.8.0 から本家の 1.10.2 へ移行（#46） |
| 12/16 | Parameter、QoS、`MultiThreadedExecutor`、`wstring` |
| 12/17〜12/19 | ESP32-S3 + Wi-Fi、ルータなしの接続（peer）、scouting で相手を探す（#12） |
| 12/19〜12/21 | FLASH と RAM の削減（#65、#67）、scouting に返事をする（#66）、zenoh-pico への修正（#68、#69） |
| 12/22〜12/26 | 送信の不具合の原因を特定して修正、zenoh-pico を変更しない形へ移行、NXP と Renesas のビルド確認、ディレクトリ構成の整理（`interfaces/`、`platform/boards/`） |
| 12/29〜12/30 | Zephyr 4.5.1 へ更新、ESP32-P4 の 2 台と M5Stack Basic に対応（#93、#94）、5 台で全サンプルと約 2 時間の連続動作を確認（#95） |
| 12/30〜12/31 | 通信が切れたときの復帰を修正（#98）、切断を自動で試す道具（#100）、M5Stack Basic の停止の調査（再現せず） |
