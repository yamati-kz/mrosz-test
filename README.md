# mROS Z

[![CI](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml/badge.svg)](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml)

Zephyr RTOS と Zenoh（zenoh-pico）向けの軽量ランタイム。rclcpp 互換の API でマイコンのアプリを書き、ROS 2（rmw_zenoh）のノードと Zenoh で通信する。

> 状態（2026-12-22 時点）
> - **NUCLEO-H743ZI2**: Topic、QoS、Service、Action、Parameter、Executor を実機で確認済み（Parameter には、以前まれに落ちた、原因未特定の問題がある。[既知の問題](#既知の問題)）
> - **ESP32-S3-DevKitC-1（Wi-Fi）**: `mturtle_teleop_joy`（作りかけ）を除くすべてのサンプルが、実機でそれぞれ一度は通った。送受信の 2 時間の連続動作と、Wi-Fi が切れた後の復帰も確認した。まれに送信が失敗し続ける問題は、原因が分かり、zenoh-pico への修正で直した（[既知の問題](#既知の問題)）
> - ルータ経由のほか、ルータなしのボード同士の接続、scouting による相手探しにも対応

## 目次

- [まとめ](#まとめ2026-12-22-時点)
- [ディレクトリ構成](#ディレクトリ構成mros2-mbed--mros2-esp32-に準拠)
- [ビルド手順](#ビルド手順)
- [CI](#ci8)
- [動作確認の構成](#動作確認の構成)
- [トラブル対処](#トラブル対処)
- [詳細ドキュメント（docs/）](#詳細ドキュメントdocs)
- [関連ファイル](#関連ファイル)

## まとめ（2026-12-22 時点）

### 方針

1. 本家 [mROS-base/mros-z](https://github.com/mROS-base/mros-z) の README に沿う（Zephyr と zenoh-pico による、rmw_zenoh 経由の ROS 2 相互接続。rclcpp 互換の API）
2. [mros2-mbed](https://github.com/mROS-base/mros2-mbed) / [mros2-esp32](https://github.com/mROS-base/mros2-esp32) と同等のディレクトリ構造にする（`platform/`、`workspace/`、`LICENSE` など）
3. 軽量にする。アプリが使う機能の分だけをリンクする（[docs/footprint.md](docs/footprint.md)）

### できていること

| 区分 | 内容 | 詳細 |
|---|---|---|
| Topic | `String`、`WString`、`Float32`、`UInt16`、`Twist`、`Pose`、`Image`、`Imu` など（`.msg` から生成）。2 KB を超えるメッセージは分割して送る | [messages](docs/messages.md) |
| QoS | Topic の reliability、durability（`transient_local`）、depth | [qos](docs/qos.md) |
| Service / Action | どちらも Server と Client | [service](docs/service.md)、[action](docs/action.md) |
| Parameter | `declare_parameter` などの API と、`ros2 param` からの操作 | [parameter](docs/parameter.md) |
| 実行 | Timer、`spin`、`SingleThreadedExecutor`、`MultiThreadedExecutor`（`CallbackGroup`） | [executor](docs/executor.md) |
| 公式サンプル | ROS 2 公式の talker、listener、Action Server 2 種を、無修正でビルド | [rclcpp-compat](docs/rclcpp-compat.md) |
| 接続 | 下の「つなぎ方」 | [connection](docs/connection.md) |
| 軽量化 | 使う機能を `CONFIG_MROS_Z_*` で選ぶ。下の「サイズ」 | [footprint](docs/footprint.md) |
| CI | ホストテストと、サンプルのビルド（`pub_image` を除く） | [CI](#ci8) |

### つなぎ方

| 形 | 設定 | 実機での確認 |
|---|---|---|
| ルータ（`rmw_zenohd`）経由 | 既定（client）。`CONFIG_MROS_Z_LOCATOR` にルータを書く | H743、ESP32-S3 |
| ボード同士（ルータなし） | 待ち受ける側に `CONFIG_MROS_Z_MODE_PEER=y` | H743 と ESP32-S3。30 分で欠落 0（String、1 秒に 1 通） |
| ROS 2 のノードと直接（ノードが待ち受ける） | client のまま、`CONFIG_MROS_Z_LOCATOR` をノードに向ける | H743 と orin。5 分で欠落 0 |
| scouting で相手を探す（IP を書かない） | `CONFIG_MROS_Z_LOCATOR=""` | H743、ESP32-S3 |
| scouting に返事をして、見つけてもらう | `CONFIG_MROS_Z_MODE_PEER=y` と `CONFIG_MROS_Z_SCOUTING_ANSWER=y` | H743。ESP32-S3 と orin のノードから見つかる。orin の talker から 30 分、1,799 通すべて受信 |

相手側（ROS 2 のノードなど）に要る設定と、確認の条件は [docs/connection.md](docs/connection.md) にある。

### サイズ

使う機能だけをリンクし、IPv6 と DNS のリゾルバを外して減らした（#67）。

| ボード | FLASH | RAM |
|---|---|---|
| NUCLEO-H743ZI2（26 サンプル） | 49〜60 KB 減（19〜27%） | 約 14 KB 減 |
| ESP32-S3（8 サンプル、Wi-Fi のドライバを含む） | 約 68 KB 減 | 約 14 KB 減 |

例: H743 の `pub_string` の FLASH は、224,508 → 165,844 バイト。サンプルごとの値は [docs/footprint.md](docs/footprint.md)。

### サンプル（`workspace/`、28 本）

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
| `mturtle_teleop_joy` | - | 作業中（`feature/mturtle-teleop-joy`。main には未収録）。[TODO.md](TODO.md) を参照 |
| `pub_camera_image` | - | 未対応 |

mros-z だけのもの:

| 区分 | サンプル |
|---|---|
| Topic | `pub_string`、`sub_string`、`pub_imu`、`sub_imu`、`echoreply_wstring`、`qos` |
| Service / Action | `service_add_two_ints`、`client_add_two_ints`、`action_fibonacci`、`action_client_fibonacci` |
| Parameter / 実行 | `parameter_cpp`、`executor`、`multi_threaded_executor` |
| 公式サンプルの無修正ビルド | `ros2_talker`、`ros2_listener`、`ros2_action_server`、`ros2_action_server_not_composable` |
| ESP32-S3 | `esp32s3_wifi_sample`（Wi-Fi の設定は、ほかのサンプルにも重ねて使う。[docs/esp32s3.md](docs/esp32s3.md)） |
| その他 | `cpp_check`（C++ のビルドの確認だけ） |

ESP32-S3 では、`mturtle_teleop_joy`（作りかけ）を除くすべてのサンプルが、それぞれ一度は通った（一覧は [docs/esp32s3.md](docs/esp32s3.md)）。このうち `action_client_fibonacci` と `qos` は、最初は失敗し、やり直して通った（#67）。mros2-esp32 だけにある `m5stack_sample`（M5Stack 向け）は未対応。

### 既知の問題

| 問題 | 状態 |
|---|---|
| 送信が続くと、TCP の送信が途中で切れ、以後の送信がすべて失敗し続ける（`zenoh err -100`）。ESP32-S3（Wi-Fi）の起動直後にまれに、H743 では約 4 KB の publish で起きた | mROS Z の側で直した（下の「ビルド手順」）。ESP32-S3 の `action_client_fibonacci` は 30 回中 30 回成功（修正前は 28 回中 3 回失敗）。原因は [docs/esp32s3.md](docs/esp32s3.md) |
| ESP32-S3（Wi-Fi）が 30 秒切れると、つなぎ直したあとに送受信が止まることがある | mROS Z の側で直した（下の「ビルド手順」）。復帰には、切れてから最大で約 60 秒かかる。[docs/esp32s3.md](docs/esp32s3.md) |
| Parameter の `set` で、まれに `abort()` する（[#26](https://github.com/yamati-kz/mrosz-test/issues/26)） | zenoh-pico 1.10.2 に移行してからは、`set` 160 回で再現していない。原因は未特定 |
| NUCLEO-H743ZI2 の時計が約 1% 速い（[#20](https://github.com/yamati-kz/mrosz-test/issues/20)） | 水晶（LSE）で 10 秒ごとに測って、タイマの周期を補正するようにした（500 ms 周期が 2.013 Hz → 2.000 Hz）。原因は ST-LINK が出す 8 MHz のずれで、CPU の周波数は約 0.7% 速いまま。[docs/clock.md](docs/clock.md) |
| peer のボードで、切れた相手の情報が残る（[#64](https://github.com/yamati-kz/mrosz-test/issues/64)） | mROS Z の側で直した（下の「ビルド手順」） |

ほかの課題（未確認の項目、未対応の機能）は [TODO.md](TODO.md) にある。

### これまでの流れ

| 時期（2026 年） | 主な内容 |
|---|---|
| 12/1〜12/5 | 雛形を作り、H743 と ROS 2 の間で String の送受信を確認 |
| 12/7〜12/8 | CI、`.msg` からの生成、Service、Action、`SingleThreadedExecutor`、公式 Action Server の無修正ビルド |
| 12/9〜12/14 | mros2 系に合わせたディレクトリ構成（`platform/`、`workspace/`）、`mturtle_teleop`、大きなメッセージの分割送信 |
| 12/15 | 接続切れと再接続のくり返しを修正（lease、#42）。zenoh-pico を fork の 1.8.0 から本家の 1.10.2 へ移行（#46） |
| 12/16 | Parameter、QoS、`MultiThreadedExecutor`、`wstring` |
| 12/17〜12/19 | ESP32-S3 + Wi-Fi、ルータなしの接続（peer）、scouting で相手を探す（#12） |
| 12/19〜12/21 | FLASH と RAM の削減（#65、#67）、scouting に返事をする（#66）、zenoh-pico への修正（#68、#69） |

## ディレクトリ構成（mros2-mbed / mros2-esp32 に準拠）

```
mros-z/
├── CMakeLists.txt       # Zephyr モジュールのビルド定義
├── Kconfig              # CONFIG_MROS_Z, CONFIG_MROS_Z_LOCATOR など
├── Kconfig.defaults     # サンプルが使う、全ボード共通の既定値（CONFIG_MROS_Z_APP）
├── boards/              # ボードごとの設定の差分（メーカ別。docs/boards.md）
├── west.yml             # Zephyr と zenoh-pico を外から参照（含めない）
├── zephyr/              # Zephyr モジュールとしての定義（module.yml）
├── platform/            # 環境に依存する処理（ネットワーク接続。wifi/ は Wi-Fi への接続、stm32/ はタイマの補正）
├── include/             # 公開ヘッダ（mros_z の C API、rclcpp 互換、メッセージ型）
├── src/                 # mros-z 本体（機能ごとにファイルを分け、使う分だけリンクする。docs/footprint.md）
├── msgs/ srvs/ actions/ # ヘッダの生成元（tools/mros_z_gen.py）
├── tests/               # PC 上のテストと、C API のビルド確認
├── tools/               # 実機テスト（hw_test.sh、hw_sweep.sh）、ヘッダの生成（mros_z_gen.py）
├── docs/                # 機能ごとの詳細ドキュメントと実機確認の結果
├── TODO.md              # 残っている課題の一覧
└── workspace/           # サンプル（C++。mros2 系と同じ名前の置き場）
```

## ビルド手順

前提: Zephyr SDK 1.0.1（Arm 用ツールチェイン）、west、Python venv は導入済みとする。ここでは NUCLEO-H743ZI2 の手順を書く。ESP32-S3 は [docs/esp32s3.md](docs/esp32s3.md) を参照。

`west` を使う前に、新しい端末を開くたびに venv を有効にする（venv を `~/zephyrproject/.venv` に作った場合。場所が違うときは読み替える）。

```bash
source ~/zephyrproject/.venv/bin/activate
```

```bash
# 1. ワークスペースを作る（Zephyr と zenoh-pico が一緒に取得される）
mkdir ~/mros-z_ws && cd ~/mros-z_ws
west init -m https://github.com/yamati-kz/mrosz-test --mr main .   # 本家 mROS-base/mros-z に取り込まれたら、その URL に置き換える
west update
west zephyr-export
pip install -r zephyr/scripts/requirements.txt

# 2. ビルド（ルータの locator は環境に合わせて指定する）
west build -b nucleo_h743zi mros-z/workspace/pub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"

# 3. 書き込み
west flash -r openocd
```

コンソールは ST-LINK の仮想 COM ポート（115200 8N1）。

```bash
picocom -q -b 115200 /dev/ttyACM0   # 終了は Ctrl+A のあと Ctrl+X
```

zenoh-pico は、本家の 1.10.2 を変更せずに使う。1.10.2 の次の問題は、[src/mros_z_zenoh_hooks.c](src/mros_z_zenoh_hooks.c) で避けている（リンカの `--wrap` で、zenoh-pico の一部の関数の呼び出しを mROS Z の関数へ回す）。zenoh-pico の内部の関数を使うので、1.10.2 以外の版ではビルドが止まる。本家の状況と PR 案は [patches/zenoh-pico-1.10.2/](patches/zenoh-pico-1.10.2/README.md) にある。

- peer モードで、切れた相手の liveliness token と宣言の記録が残る（起動し直した ROS 2 ノードがつながらなくなる、相手がつなぎ直すたびにヒープが減る）
- TCP の送信が途中までしか受け付けられなかったとき、残りが捨てられる（接続が切れ、以後の送信がすべて失敗する）
- つなぎ直しをルータに断られても、つながったと扱われる
- ルータが接続を閉じたことに client が気付かず、通信が数十秒止まる
- 受信したメッセージが上限（`CONFIG_ZENOH_PICO_FRAG_MAX_SIZE`、既定 4096 バイト）を超えて捨てられても、何も表示されない（mROS Z がエラーを表示する。マルチキャストの受信は対象外）

2026-12-24 までに `west patch apply` を実行したワークスペースでは、zenoh-pico に修正が残っている。次のコマンドで本家のままに戻す（zenoh-pico の手元の変更は消える）。

```bash
git -C modules/lib/zenoh-pico checkout -- .
```

### ボードごとの設定

サンプルの `prj.conf` には使う機能だけを書き、`CONFIG_MROS_Z_APP=y` で、ネットワークやヒープなどの既定値を入れる。共通の値は `Kconfig.defaults`、ボードごとの差分は `boards/<メーカ>/Kconfig` にあり、`-b` で選んだボードに合わせて自動で決まる。ボードの追加のしかたは [docs/boards.md](docs/boards.md)。

### 使う機能を選ぶ

アプリの `prj.conf` で、使わない機能を n にすると小さくなる（既定はどれも y）。例は publish だけのアプリ（`pub_string` と同じ）。

```
CONFIG_MROS_Z_PUBLISHER=y
CONFIG_MROS_Z_SUBSCRIPTION=n
CONFIG_MROS_Z_SERVICE=n
CONFIG_MROS_Z_CLIENT=n
```

無効にした機能を rclcpp 互換の API で使うと、必要な設定を書いたコンパイルエラーになる。サンプルは DNS のリゾルバを使わないので、locator は IP アドレスで書く。詳細は [docs/footprint.md](docs/footprint.md)。

## CI（#8）

GitHub Actions（`.github/workflows/ci.yml`）で、push（`main`）と Pull Request ごとにビルドチェックを行う。実機は使わない。

| ジョブ | 内容 |
|---|---|
| `host-test` | `tests/host/run.sh`（CDR・rclcpp 互換 API のホストテストと、生成ヘッダが最新かの確認） |
| `zephyr-build` | `workspace/` のサンプル 26 本（`pub_image` を除く）と、C API の確認（`tests/zephyr/c_api`）を `nucleo_h743zi` 向けに、代表のサンプルを ESP32-S3（Wi-Fi の blob なし、コンパイルの確認だけ）、NXP FRDM-MCXN947、Renesas EK-RA8M1 向けにビルド（Zephyr 4.4.0 / SDK 1.0.1）。peer、scouting の設定でのビルドも 3 通り確認する。`ros2_` で始まる 4 本は ROS 2 公式サンプル（`ros2/examples` の `jazzy`）を取得して参照する |

- サンプルを `workspace/` に足したら、`ci.yml` の `matrix.sample` にも追加する
- 手元で同じ確認をするには、`tests/host/run.sh` と、上の「ビルド手順」の `west build` を実行する

## 動作確認の構成

```
[Nucleo-H743ZI2] --TCP--> [zenoh ルータ rmw_zenohd(ホスト)] <--> [ROS 2 Jazzy (rmw_zenoh_cpp)]
```

確認した環境:

| 項目 | 内容 |
|---|---|
| ボード | ST NUCLEO-H743ZI2（`nucleo_h743zi`、Ethernet）、ESP32-S3-DevKitC-1（`esp32s3_devkitc/esp32s3/procpu`、Wi-Fi） |
| Zephyr / SDK | 4.4.0 / 1.0.1 |
| ビルド用 PC | Ubuntu 24.04 LTS（x86） |
| ROS 2 側（orin） | Jetson Orin Nano（arm64）、Ubuntu 24.04 LTS、ROS 2 Jazzy |
| ネットワーク | NEC Aterm WR8700N。ボードの IP は、ルータの DHCP の固定割り当て（[docs/network.md](docs/network.md) の方法 2） |

Zenoh 関連のバージョン:

| 側 | 項目 | バージョン |
|---|---|---|
| マイコン | zenoh-pico | 1.10.2（本家 eclipse-zenoh/zenoh-pico、コミット `6a881c2`）。変更せずに使う。2026-12-15 までは fork（takasehideki/zenoh-pico の `1.8.0_patch`、`1193d97`）の 1.8.0 |
| ROS 2（orin） | zenoh-c | 1.10.1 |
| ROS 2（orin） | `ros-jazzy-rmw-zenoh-cpp`（ルータ `rmw_zenohd` を含む） | `0.2.13-1noble.20261105.104459` |
| ROS 2（orin） | `ros-jazzy-zenoh-cpp-vendor` | `0.2.13-1noble.20261104.160025` |

ROS 2 側は `apt list --installed 2>/dev/null | grep -i zenoh` で確認する。
zenoh-c の版は、次で確認する。

```bash
grep -rn 'define ZENOH_C' /opt/ros/jazzy/opt/zenoh_cpp_vendor/include
```

本家（`mROS-base/mros-z`）には、まだ `west.yml` がない。取り込まれるまでは、このリポジトリの URL を使う。

### 書き込み

STM32CubeProgrammer がない環境では、OpenOCD を指定する。

```bash
west flash -r openocd
```

### ルータ（ROS 2 側）

```bash
source /opt/ros/jazzy/setup.bash
ros2 run rmw_zenoh_cpp rmw_zenohd
```

`Address already in use` の場合は、`sudo ss -ltnp | grep 7447` で起動済みか確認する。
この PC（接続先）の IP アドレスはファームに埋め込むので、固定しておく（Wi-Fi ルータの DHCP の固定割り当てなど）。ボード自身のアドレスは、ふつうは DHCP のままでよい。固定するときは、ルータ側で割り当てるか、`CONFIG_MROS_Z_IPV4_ADDR` で指定する。使い分けは [docs/network.md](docs/network.md) を参照。

### publish（H743ZI2 → ROS 2）

```bash
west build -b nucleo_h743zi mros-z/workspace/pub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 daemon stop
ros2 topic echo /chatter std_msgs/msg/String
```

### subscribe（ROS 2 → H743ZI2）

```bash
west build -b nucleo_h743zi mros-z/workspace/sub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 topic pub /chatter std_msgs/msg/String "{data: 'hello from orin'}"
```

コンソールに `[INFO] [mros_z_node]: I heard: 'hello from orin'` が表示される。

## トラブル対処

| 症状 | 対処 |
|---|---|
| `Command 'west' not found` | Zephyr の venv を有効にする（`source ~/zephyrproject/.venv/bin/activate`） |
| `STM32_Programmer_CLI not found` | `west flash -r openocd` |
| openocd で `read_memory ... failed` | 表示されても `wrote ... bytes` と起動ログが出れば書き込めている |
| `net_dhcpv4_start` の incompatible pointer type | `net_if.h` を `dhcpv4.h` より先に include する（修正済み） |
| `ros2 topic echo` の Ctrl+C で `rcl_shutdown already called` | 終了時のメッセージで、受信には影響なし |
| 20〜30 秒ごとに再接続する（zenoh-pico のログに `Closing session because it has expired after 10000ms`） | ボードの lease がルータの keepalive の間隔より短い。`CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）を確認する（[docs/connection.md](docs/connection.md)） |
| 書き込みの直後、Client の最初の呼び出し（`send_goal` など）だけ返事がない（`no response to send_goal`） | 書き込み（リセット）の前のファームが、同じ名前の Server だった。ルータは、古いボードのセッションと Server を、lease 切れ（60〜120 秒）か TCP の切断に気づくまで残すので、新しいボードが古い Server を見つけて呼んでしまう。2 回目以降は通る。直前のファームと名前が重なる試験では、間を空けるか、最初の失敗を許す（1.8.0 と 1.10.2 のどちらでも、実機で 3 回中 3 回起きた） |
| 書き込み・リセットの直後に送った `ros2 param set` に返事がなく、終わらない | 新しいボードの Server がルータに登録される前に送ったため、ルータに残っている書き込み前の古い Server に送られた（#49、実機で確認）。登録は、起動から 1〜2 秒後が多いが、IP アドレスの取得が遅いと 6 秒後のこともあった。秒数で待つより、ボードのログに `service: ...` か、サンプルの周期的な表示が出てから送る。`ros2 service list` には古い Server も出るので、判断に使えない。`ros2 param set` は返事を待つ時間の上限が長い（rmw_zenoh の既定で 600 秒）ので、止まったら Ctrl-C で終わらせて送り直す。スクリプトでは `timeout -s INT -k 2 8 ros2 param set ...` のようにする（SIGTERM では終わらなかった） |


## 詳細ドキュメント（docs/）

機能ごとの使い方と、実機確認の結果は `docs/` にまとめた。

| ファイル | 内容 |
|---|---|
| [docs/connection.md](docs/connection.md) | ルータとの接続の維持（lease、#42）、ルータなしでボード同士をつなぐ（peer、#12）、scouting で相手を探す、scouting に返事をする（#63）、zenoh-pico に当てている修正 |
| [docs/rclcpp-compat.md](docs/rclcpp-compat.md) | rclcpp 互換 API の方針と構造（#13）、公式 talker / listener の無修正ビルド |
| [docs/messages.md](docs/messages.md) | String 以外のメッセージ型、`.msg` からの生成（#10）、wstring、動作確認の結果 |
| [docs/service.md](docs/service.md) | Service Server（#11）と Service Client |
| [docs/action.md](docs/action.md) | Action Server（#17）、Action Client（#29）、公式 Action Server の無修正ビルド（#30） |
| [docs/executor.md](docs/executor.md) | `SingleThreadedExecutor`（#16）、`MultiThreadedExecutor` と `CallbackGroup` |
| [docs/qos.md](docs/qos.md) | QoS の指定（reliability、durability、depth） |
| [docs/parameter.md](docs/parameter.md) | Parameter（#18）、既知の問題（#26）、デバッガでの調べ方 |
| [docs/samples.md](docs/samples.md) | `echoback_string`、`echoreply_string`、`mturtle_teleop` の確認手順 |
| [docs/footprint.md](docs/footprint.md) | 使う機能だけをリンクする設定（`CONFIG_MROS_Z_PUBLISHER` など）、ソースの分け方、サンプルごとのサイズ |
| [docs/network.md](docs/network.md) | IP アドレスの決め方（DHCP、ルータ側で固定、ボード側で固定） |
| [docs/boards.md](docs/boards.md) | ボードごとの設定の分け方、対応するボード、ボードの追加のしかた |
| [docs/clock.md](docs/clock.md) | NUCLEO-H743ZI2 のタイマの補正（#20） |
| [docs/esp32s3.md](docs/esp32s3.md) | ESP32-S3 + Wi-Fi のサンプル（`esp32s3_wifi_sample`） |
| [docs/initial-checks.md](docs/initial-checks.md) | 初期（2026-12 初旬）の確認結果と、当時の残作業 |

## 関連ファイル

- [TODO.md](TODO.md): 残っている課題の一覧（優先度つき）
- [patches/zenoh-pico-1.10.2/](patches/zenoh-pico-1.10.2/README.md): zenoh-pico 1.10.2 の問題と、本家への PR 案
- [NOTES.md](NOTES.md): lease、zenoh-pico 1.10.2 への移行などの調査ログ
- [CLAUDE.md](CLAUDE.md): ビルド用 PC での実機テスト手順（`tools/hw_test.sh`）
