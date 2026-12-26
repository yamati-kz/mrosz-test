# 使う機能だけをリンクする（FLASH と RAM の削減）

[← README に戻る](../README.md)

mROS Z は、アプリが使う機能の分だけ、mros-z と zenoh-pico のコードがリンクされるようにしている。

注: サイズの値は、H743 の時計の補正（#20、FLASH 1,416 バイト、RAM 64 バイト）を 2026-12-26 に削除する前に測ったもの。

## 設定（prj.conf）

| 設定 | 既定 | 使うもの | zenoh-pico で有効にする機能 |
|---|---|---|---|
| `CONFIG_MROS_Z_PUBLISHER` | y | Publisher、Action Server（feedback、status）、パラメータの `/parameter_events` | `PUBLICATION` |
| `CONFIG_MROS_Z_SUBSCRIPTION` | y | Subscription、Action Client（feedback、status） | `SUBSCRIPTION` |
| `CONFIG_MROS_Z_SERVICE` | y | Service Server、Action Server、パラメータ（`ros2 param` の相手） | `QUERYABLE` |
| `CONFIG_MROS_Z_CLIENT` | y | Service Client、Action Client | `QUERY`、`SUBSCRIPTION`（Server の出入りの監視） |
| `CONFIG_MROS_Z_SCOUTING` | locator が空なら y | locator を空にして、scouting でルータか peer を探す | `SCOUTING`、`LINK_UDP_MULTICAST`、`LINK_UDP_UNICAST` |
| `CONFIG_MROS_Z_TRANSIENT_LOCAL` | n | QoS の transient_local | `ADVANCED_PUBLICATION`、`ADVANCED_SUBSCRIPTION`、`QUERY`、`QUERYABLE`、`MATCHING` |

- 既定はすべて y なので、今までのアプリは、設定を変えずにそのままビルドできる。使わない機能を n にすると小さくなる
- サンプルの prj.conf は、4 つの設定を明示して、使う機能だけを y にしている。例: `pub_string` は `PUBLISHER` だけ y
- zenoh-pico の機能（`CONFIG_ZENOH_PICO_QUERY` など）は、prj.conf に書かない。mros-z の Kconfig が、上の表のとおりに select する。`CONFIG_ZENOH_PICO=y` 自体も、サンプルでは `CONFIG_MROS_Z_APP=y` で入る（[boards.md](boards.md)）
- 無効にした機能を rclcpp 互換の API で使うと、「`CONFIG_MROS_Z_SERVICE=y` が必要です」のように、要る設定を書いたコンパイルのエラーになる（`include/mros_z/features.hpp`）。C の API（`mros_z.h`）では、リンクのエラー（undefined reference）になる
- `CONFIG_MROS_Z_SERVICE=n` でもパラメータの API は使える。ただし、Parameter Services を作らないので、ROS 2（`ros2 param`）からは見えない。`CONFIG_MROS_Z_PUBLISHER=n` のときは `/parameter_events` を publish しない
- locator を空にしないなら、`CONFIG_MROS_Z_SCOUTING` は n のまま（既定）。`mros_z_init()` に空の locator を渡すと、`-EINVAL` で失敗する

### サンプルのネットワークの設定

サンプルの共通の設定（`Kconfig.defaults`）では、IPv6 と DNS のリゾルバを使わない（H743 の `pub_string` で、IPv6 が FLASH 約 26 KB、DNS が約 11 KB）。

- `CONFIG_NET_IPV6=n`: ルータは IPv4 のアドレスで指定する。IPv6 を使うときは y にする
- `CONFIG_DNS_RESOLVER` は書かない（既定は n）。locator を `tcp/192.168.0.11:7447` のように IP アドレスで書けば要らない（実機で確認）。`tcp/orin.local:7447` のようにホスト名を使うときは、`CONFIG_DNS_RESOLVER=y` を足す

## ソースの分け方（src/）

| ファイル | 内容 | リンクされる条件 |
|---|---|---|
| `mros_z_core.c` | セッション、ノードの liveliness token、`mros_z_init()` / `mros_z_fini()` | 常に |
| `mros_z_publisher.c` | Publisher | `CONFIG_MROS_Z_PUBLISHER` |
| `mros_z_subscription.c` | Subscription | `CONFIG_MROS_Z_SUBSCRIPTION` |
| `mros_z_string.c` | `std_msgs/String` の C API（`mros_z_create_publisher_string` など） | その関数を使ったとき（rclcpp 互換の API は使わない） |
| `mros_z_service.c` | Service Server | `CONFIG_MROS_Z_SERVICE` |
| `mros_z_client.c` | Service Client | `CONFIG_MROS_Z_CLIENT` |
| `mros_z_scout.c` | peer のボードが scouting に返事をする | `CONFIG_MROS_Z_SCOUTING_ANSWER` |
| `rmw_zenoh_compat.c` | rmw_zenoh の key expression、attachment など | 使った関数だけ（`-ffunction-sections` と `--gc-sections`） |

決まり（`src/mros_z_internal.h` の冒頭にも書いた）:

- core から、各機能の関数を直接呼ばない。直接呼ぶと、使わない機能と、zenoh-pico のその部分までリンクされる。`mros_z_fini()` は、各機能が最初の create のときに登録した終了処理（`mros_z_register_fini`）を呼ぶ
- Entity の配列（`CONFIG_MROS_Z_MAX_PUBLISHERS` 個の Publisher など）は、機能ごとのファイルに置く。使わない機能の配列は、リンクされず、RAM も使わない
- Publisher、Subscription、Service は、key expression（192 バイト）を保持しない。zenoh-pico が declare のときに複製するため。Client は、呼び出しのたびに使うので保持する
- application/cdr の encoding は、番号（7）から作る。`CONFIG_ZENOH_PICO_ENCODING_VALUES` を有効にしなくてよい（測ると、サイズは変わらなかった。ENCODING_VALUES を使わない設定にできることが目的）
- `CONFIG_ZENOH_PICO_MATCHING` は、transient_local のときだけ有効にする（mros-z は matching listener を使わない）

- 宣言（liveliness token、Publisher、Subscriber、Queryable）の送信が zenoh-pico の `_Z_ERR_TRANSPORT_TX_FAILED`（-100）で失敗したときは、待って最大 5 回まで繰り返す（`mros_z_should_retry`）。ESP32-S3（Wi-Fi）でつないだ直後にまれに起きていた失敗は、zenoh-pico への修正（0003、[esp32s3.md](esp32s3.md)）で直した。この繰り返しは、ほかの理由の失敗に備えて残している。FLASH は約 0.3〜0.5 KB 増える

## サイズ

### NUCLEO-H743ZI（main → このブランチ）

FLASH は text + data、RAM は data + bss（`arm-zephyr-eabi-size`）。機能の列は、prj.conf で y にしたもの（P: Publisher、S: Subscription、V: Service、C: Client）。

| サンプル | 機能 | FLASH（前） | FLASH（後） | 差 | RAM（前） | RAM（後） | 差 |
|---|---|---:|---:|---:|---:|---:|---:|
| `action_client_fibonacci` | S C | 241,120 | 190,032 | -51,088 (-21%) | 345,498 | 331,625 | -13,873 |
| `action_fibonacci` | P V | 240,756 | 183,676 | -57,080 (-24%) | 345,658 | 331,841 | -13,817 |
| `client_add_two_ints` | C | 229,408 | 178,304 | -51,104 (-22%) | 345,498 | 331,449 | -14,049 |
| `echoback_string` | P S | 232,996 | 176,576 | -56,420 (-24%) | 345,478 | 331,237 | -14,241 |
| `echoreply_string` | P S | 231,428 | 175,012 | -56,416 (-24%) | 345,478 | 331,237 | -14,241 |
| `echoreply_wstring` | P S | 232,128 | 175,712 | -56,416 (-24%) | 345,478 | 331,237 | -14,241 |
| `executor` | P S | 233,264 | 176,848 | -56,416 (-24%) | 345,478 | 331,237 | -14,241 |
| `mturtle_teleop` | P | 233,028 | 174,040 | -58,988 (-25%) | 345,689 | 331,264 | -14,425 |
| `multi_threaded_executor` | P S | 234,740 | 178,324 | -56,416 (-24%) | 370,750 | 356,509 | -14,241 |
| `parameter_cpp` | P V | 260,716 | 203,624 | -57,092 (-22%) | 387,262 | 373,389 | -13,873 |
| `pub_float32` | P | 232,896 | 172,408 | -60,488 (-26%) | 345,478 | 331,061 | -14,417 |
| `pub_image` | P | 232,640 | 172,144 | -60,496 (-26%) | 345,478 | 331,061 | -14,417 |
| `pub_imu` | P | 234,484 | 173,992 | -60,492 (-26%) | 345,478 | 331,061 | -14,417 |
| `pub_long_string_sub_crc` | P S | 249,460 | 193,040 | -56,420 (-23%) | 357,958 | 343,717 | -14,241 |
| `pub_string` | P | 224,508 | 165,520 | -58,988 (-26%) | 345,449 | 331,032 | -14,417 |
| `pub_twist` | P | 234,160 | 173,672 | -60,488 (-26%) | 345,478 | 331,061 | -14,417 |
| `qos` | P S | 261,992 | 212,900 | -49,092 (-19%) | 346,474 | 332,233 | -14,241 |
| `ros2_action_server` | P V | 240,984 | 183,904 | -57,080 (-24%) | 362,530 | 348,713 | -13,817 |
| `ros2_action_server_not_composable` | P V | 240,728 | 183,648 | -57,080 (-24%) | 362,530 | 348,713 | -13,817 |
| `ros2_listener` | S | 223,776 | 165,772 | -58,004 (-26%) | 345,478 | 330,373 | -15,105 |
| `ros2_talker` | P | 228,012 | 167,520 | -60,492 (-27%) | 345,478 | 331,061 | -14,417 |
| `service_add_two_ints` | V | 227,704 | 169,608 | -58,096 (-26%) | 345,498 | 330,817 | -14,681 |
| `sub_imu` | S | 229,060 | 171,060 | -58,000 (-25%) | 345,478 | 330,373 | -15,105 |
| `sub_pose` | S | 228,432 | 170,432 | -58,000 (-25%) | 345,478 | 330,373 | -15,105 |
| `sub_string` | S | 223,860 | 165,856 | -58,004 (-26%) | 345,478 | 330,373 | -15,105 |
| `sub_uint16` | S | 228,188 | 170,188 | -58,000 (-25%) | 345,478 | 330,373 | -15,105 |

上の「後」は、宣言の再試行を足す前に測った。足した後は、`pub_string` が 165,844（+324）、`action_client_fibonacci` が 190,512（+480）。RAM は変わらない。

`pub_string` の FLASH の内訳（どの変更で減ったか）:

| 段階 | FLASH | RAM |
|---|---:|---:|
| main | 224,508 | 345,449 |
| ソースの分割と機能の設定 | 204,268 | 340,749 |
| IPv6 を使わない | 176,628 | 337,217 |
| DNS のリゾルバを使わない | 165,504 | 332,184 |
| key expression を保持しない | 165,520 | 331,032 |

残りの大きいものは、Zephyr の IP スタックと zenoh-pico（約 47 KB）。

### ESP32-S3-DevKitC（main → このブランチ）

`west build` が出す FLASH と dram0_0_seg（Wi-Fi のドライバを含む）。

| サンプル | FLASH（前） | FLASH（後） | 差 | DRAM（前） | DRAM（後） | 差 |
|---|---:|---:|---:|---:|---:|---:|
| `echoback_string` | 712,756 | 644,976 | -67,780 | 335,416 | 321,352 | -14,064 |
| `echoreply_string` | 712,496 | 644,716 | -67,780 | 335,416 | 321,352 | -14,064 |
| `ros2_talker` | 712,340 | 644,452 | -67,888 | 335,416 | 321,176 | -14,240 |
| `ros2_listener` | 712,044 | 644,284 | -67,760 | 335,416 | 320,440 | -14,976 |
| `service_add_two_ints` | 712,516 | 644,640 | -67,876 | 335,432 | 320,880 | -14,552 |
| `client_add_two_ints` | 712,688 | 644,656 | -68,032 | 335,432 | 321,512 | -13,920 |
| `action_fibonacci` | 713,700 | 645,848 | -67,852 | 335,592 | 321,952 | -13,640 |
| `action_client_fibonacci` | 714,112 | 646,212 | -67,900 | 335,432 | 321,688 | -13,744 |

ESP32-S3 では、どのサンプルも FLASH が約 68 KB、DRAM が約 14 KB 減った。qos と parameter_cpp は、main の値を測っていない。

## 試し方

`tools/hw_test.sh` でサンプルごとに書き込み、ROS 2（rmw_zenoh）を相手に確かめた。`qos` は、相手役の `check_qos.py` を、ボードが起動する前に動かしておく必要がある（late joiner の確認をするため）。`hw_test.sh` は書き込みの後に相手役を動かすので、`qos` だけは、先に `check_qos.py` を動かしてから書き込む。
