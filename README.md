# mROS Z

[![CI](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml/badge.svg)](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml)

Zephyr RTOS と Zenoh（zenoh-pico）向けの軽量ランタイム。rclcpp 互換の API でマイコンのアプリを書き、ROS 2（rmw_zenoh）のノードと Zenoh で通信する。

> 状態（2026-12-31 時点）
> - **NUCLEO-H743ZI2**、**ESP32-S3-DevKitC-1（Wi-Fi）**: 主な機能を実機で確認した（[実装と確認の状況](docs/status.md)。既知の問題もここに書く）
> - **ESP32-P4（ESP32-P4-Function-EV-Board、M5Stack Unit PoE-P4）**、**M5Stack Basic と LAN Module 13.2**: 上の 2 台と合わせた 5 台で、Zephyr 4.5.1 の全サンプルと、約 2 時間の連続動作を実機で確認した（[まとめ](docs/status.md#zephyr-451-での-5-台の確認2026-12-2930)、[詳細](docs/boards.md#全サンプルの確認2026-12-30zephyr-451)）
> - **NXP FRDM-MCXN947**、**Renesas EK-RA8M1**: ビルドだけ確認
> - 2026-12-26 の構成変更（時計の補正の削除、ディレクトリの移動）の後は、H743 の 27 サンプルと ESP32-S3 の 28 サンプルが、実機でそれぞれ一度は通った（[結果](docs/status.md)）

## できること

- Topic、QoS、Service、Action（Server と Client）、Parameter、Executor
- ROS 2 公式の talker、listener、Action Server を無修正でビルド
- ルータ経由の接続、ルータなしのボード同士の接続、scouting

## 目次

- [ディレクトリ構成](#ディレクトリ構成)
- [ビルド手順](#ビルド手順)
- [CI](#ci8)
- [動作確認の構成](#動作確認の構成)
- [詳細ドキュメント（docs/）](#詳細ドキュメントdocs)

## ディレクトリ構成

mros2-mbed / mros2-esp32 に合わせ、`platform/` と `workspace/` を置く。考え方は [docs/architecture.md](docs/architecture.md)。

```
mros-z/
├── CMakeLists.txt       # Zephyr モジュールのビルド定義
├── Kconfig              # CONFIG_MROS_Z, CONFIG_MROS_Z_LOCATOR など
├── Kconfig.defaults     # サンプルが使う、全ボード共通の既定値（CONFIG_MROS_Z_APP）
├── west.yml             # Zephyr と zenoh-pico を外から参照（含めない）
├── zephyr/              # Zephyr モジュールとしての定義（module.yml）
├── platform/            # 環境に依存する処理（ネットワーク接続。boards/ はメーカ別の設定、wifi/ と ethernet/。docs/architecture.md）
├── include/             # 公開ヘッダ（mros_z の C API、rclcpp 互換、メッセージ型）
├── src/                 # mros-z 本体（機能ごとにファイルを分け、使う分だけリンクする。docs/footprint.md）
├── interfaces/          # ヘッダの生成元（msgs/ srvs/ actions/。tools/mros_z_gen.py）
├── tests/               # PC 上のテスト、C API のビルド確認、通信の切断の試験用アプリ
├── tools/               # 実機テスト（hw_test.sh、hw_sweep.sh、link_cut_test.py）、ヘッダの生成（mros_z_gen.py）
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

zenoh-pico は、本家の 1.10.2 を変更せずに使う。1.10.2 の次の問題は、[src/mros_z_zenoh_hooks.c](src/mros_z_zenoh_hooks.c) で避けている（リンカの `--wrap` で、zenoh-pico の一部の関数の呼び出しを mROS Z の関数へ回す）。zenoh-pico の内部の関数を使うので、1.10.2 以外の版ではビルドが止まる。本家の状況と PR 案は [#83](https://github.com/yamati-kz/mrosz-test/issues/83) にある。

- peer モードで、切れた相手の liveliness token と宣言の記録が残る（起動し直した ROS 2 ノードがつながらなくなる、相手がつなぎ直すたびにヒープが減る）
- TCP の送信が途中までしか受け付けられなかったとき、残りが捨てられる（接続が切れ、以後の送信がすべて失敗する）
- つなぎ直しをルータに断られても、つながったと扱われる
- ルータが接続を閉じたことに client が気付かず、通信が数十秒止まる
- ネットワークが切れると、client が受信のエラーを休まずにくり返して CPU を使い続け、優先度の低いスレッド（ESP32 の Wi-Fi ドライバ、ログ）が動けなくなる（[詳細](docs/boards.md#通信が切れたときの復帰の修正2026-12-30zephyr-451)）
- 受信したメッセージが上限（`CONFIG_ZENOH_PICO_FRAG_MAX_SIZE`、既定 4096 バイト）を超えて捨てられても、何も表示されない（mROS Z がエラーを表示する。マルチキャストの受信は対象外）

2026-12-24 までに `west patch apply` を実行したワークスペースでは、zenoh-pico に修正が残っている。次のコマンドで本家のままに戻す（zenoh-pico の手元の変更は消える）。

```bash
git -C modules/lib/zenoh-pico checkout -- .
```

### ボードごとの設定

サンプルの `prj.conf` には使う機能だけを書き、`CONFIG_MROS_Z_APP=y` で、ネットワークやヒープなどの既定値を入れる。共通の値は `Kconfig.defaults`、ボードごとの差分は `platform/boards/<メーカ>/Kconfig` にあり、`-b` で選んだボードに合わせて自動で決まる。ボードの追加のしかたは [docs/boards.md](docs/boards.md)。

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
| `zephyr-build` | `workspace/` のサンプル 26 本（`pub_image` を除く）と、C API の確認（`tests/zephyr/c_api`）、通信の切断の試験用アプリ（`tests/zephyr/link_cut`。W5500 の状態を出す設定は初代 ESP32 向け）を `nucleo_h743zi` 向けに、代表のサンプルを ESP32-S3（Wi-Fi の blob なし、コンパイルの確認だけ）、初代 ESP32（M5Stack Basic と LAN Module 13.2）、ESP32-P4、NXP FRDM-MCXN947、Renesas EK-RA8M1 向けにビルド（Zephyr 4.5.1 / SDK 1.0.1）。peer、scouting の設定でのビルドも 3 通り確認する。`ros2_` で始まる 4 本は ROS 2 公式サンプル（`ros2/examples` の `jazzy`）を取得して参照する |

- サンプルを `workspace/` に足したら、`ci.yml` の `matrix.sample` にも追加する
- 手元で同じ確認をするには、`tests/host/run.sh` と、上の「ビルド手順」の `west build` を実行する

## 動作確認の構成

```
[Nucleo-H743ZI2] --TCP--> [zenoh ルータ rmw_zenohd(ホスト)] <--> [ROS 2 Jazzy (rmw_zenoh_cpp)]
```

確認した環境:

| 項目 | 内容 |
|---|---|
| ボード | ST NUCLEO-H743ZI2（`nucleo_h743zi`、Ethernet）、ESP32-S3-DevKitC-1（`esp32s3_devkitc/esp32s3/procpu`、Wi-Fi）、M5Stack Basic と LAN Module 13.2（`esp32_devkitc/esp32/procpu`、Ethernet）、ESP32-P4-Function-EV-Board v1.5.2 と M5Stack Unit PoE-P4（`esp32p4_function_ev_board/esp32p4/hpcore`、Ethernet） |
| Zephyr / SDK | 4.5.1 / 1.0.1（4.5.1 では、5 台で全サンプルを確認した。日付が 2026-12-28 以前の結果は 4.4.0 のもの。[docs/boards.md](docs/boards.md)） |
| ビルド用 PC | Ubuntu 24.04.5 LTS（x86）、Python 3.12.3、west 1.5.0、CMake 3.28.3、esptool 5.7.0 |
| ROS 2 側（orin） | Jetson Orin Nano（arm64、L4T R39.2.2）、Ubuntu 24.04.5 LTS、ROS 2 Jazzy |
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

## 詳細ドキュメント（docs/）

機能ごとの使い方と、実機確認の結果は `docs/` にまとめた。

| ファイル | 内容 |
|---|---|
| [docs/status.md](docs/status.md) | 実装と確認の状況（サンプル一覧、接続の形、サイズ、既知の問題、経緯） |
| [docs/troubleshooting.md](docs/troubleshooting.md) | トラブル対処 |
| [docs/architecture.md](docs/architecture.md) | システム全体の考え方 |
| [docs/connection.md](docs/connection.md) | ルータとの接続の維持（lease、#42）、ルータなしでボード同士をつなぐ（peer、#12）、scouting で相手を探す、scouting に返事をする（#63）、zenoh-pico の問題の回避 |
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
| [docs/clock.md](docs/clock.md) | NUCLEO-H743ZI2 の時計のずれと対処（#20） |
| [docs/esp32s3.md](docs/esp32s3.md) | ESP32-S3 + Wi-Fi のサンプル（`esp32s3_wifi_sample`） |
| [docs/initial-checks.md](docs/initial-checks.md) | 初期（2026-12 初旬）の確認結果と、当時の残作業 |

## 関連ファイル

- [TODO.md](TODO.md): 残っている課題の一覧（優先度つき）
- [#83](https://github.com/yamati-kz/mrosz-test/issues/83): zenoh-pico 1.10.2 の問題と、本家への PR 案
- [NOTES.md](NOTES.md): lease、zenoh-pico 1.10.2 への移行などの調査ログ
- [CLAUDE.md](CLAUDE.md): ビルド用 PC での実機テスト手順（`tools/hw_test.sh`）
