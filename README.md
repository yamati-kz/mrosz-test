# mros-z

[![CI](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml/badge.svg)](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml)

Zephyr RTOS と Zenoh（zenoh-pico）向けの軽量ランタイム。ROS 2（rmw_zenoh）のノードと、Zenoh を介して通信する。

> 状態: **Nucleo-H743ZI2 で、Topic（String ほか）、Service、Action、Executor を実機確認済み**（2026-12-09 時点）。ROS 2 公式サンプルの一部は、無修正でビルドできる。

## まとめ（2026-12-09 時点）

### 方針（2つの条件）

1. 本家 [mROS-base/mros-z](https://github.com/mROS-base/mros-z) の README に沿う（Zephyr と zenoh-pico による、rmw_zenoh 経由の ROS 2 相互接続。rclcpp 互換の API）
2. [mros2-mbed](https://github.com/mROS-base/mros2-mbed) / [mros2-esp32](https://github.com/mROS-base/mros2-esp32) と同等のディレクトリ構造にする（`platform/`、`workspace/`、`LICENSE` など）

### できていること

| 区分 | 内容 |
|---|---|
| 構造 | `platform/`（ネットワーク接続）、`workspace/`（サンプル 28 本）、`LICENSE`（Apache-2.0）を、mros2 系に合わせて整備 |
| Topic | `String`、`Float32`、`UInt16`、`Twist`、`Pose`、`Image`、`Imu` など（`.msg` から生成） |
| QoS | Topic の reliability、durability（`transient_local`）、depth |
| Service / Action | Service（Server / Client）、Action（Server / Client）。公式サンプルを無修正でビルド（`ros2_talker`、`ros2_listener`、`ros2_action_server` ほか） |
| Parameter | `declare_parameter` などの API と、`ros2 param` からの操作（既知の問題は [#26](https://github.com/yamati-kz/mrosz-test/issues/26)） |
| 実行 | Timer、`SingleThreadedExecutor`、`MultiThreadedExecutor`（`CallbackGroup`）、`spin` |
| CI | ホストテストと、全サンプルの `nucleo_h743zi` 向けビルド（`esp32s3_wifi_sample` だけは ESP32-S3 向け） |

### mros2-mbed のサンプルとの対応

| mros2-mbed | mros-z | 状態 |
|---|---|---|
| `echoback_string` | `workspace/echoback_string` | 実機確認済み |
| `echoreply_string` | `workspace/echoreply_string` | 実機確認済み |
| `pub_float32` | `workspace/pub_float32` | 実機確認済み |
| `sub_uint16` | `workspace/sub_uint16` | 実機確認済み |
| `pub_twist` | `workspace/pub_twist` | 実機確認済み |
| `sub_pose` | `workspace/sub_pose` | 実機確認済み |
| `pub_image` | `workspace/pub_image` | 実機確認済み（mono8、32x24） |
| `pub_long_string_sub_crc` | `workspace/pub_long_string_sub_crc` | 実機確認済み（4343 バイトの String を分割して publish、orin の `host/sub_long_string_pub_crc.py` が返す CRC32 と一致。`CONFIG_NET_BUF_TX_COUNT=160` が必要） |
| `mturtle_teleop` | `workspace/mturtle_teleop` | 実機確認済み（シリアルのキー入力で `/turtle1/cmd_vel` に Twist を publish。orin の標準の `turtlesim` で亀が動くことを確認） |
| `mturtle_teleop_joy` | - | 作業中（`feature/mturtle-teleop-joy`。main には未収録）。[TODO.md](TODO.md) を参照 |
| `pub_camera_image` | - | 未対応。今後実機確認を行う |

mros2-esp32 だけにあるサンプルは `m5stack_sample`（M5Stack 向け）で、ESP32 対応のときに扱う。mros-z だけのサンプルは、`pub_string` / `sub_string`、`pub_imu` / `sub_imu`、`service_add_two_ints`、`client_add_two_ints`、`action_fibonacci`、`action_client_fibonacci`、`executor`、`multi_threaded_executor`、`qos`、`echoreply_wstring`、`esp32s3_wifi_sample`（ESP32-S3 用、実機確認済み）、`cpp_check`、`ros2_*`。

### 確認した環境

- ボード: ST NUCLEO-H743ZI2（Zephyr v4.4.0）、ネットワークは NEC Aterm WR8700N でルータ側の固定 IP
- ROS 2 側: Jetson Orin Nano（ROS 2 Jazzy、`rmw_zenoh_cpp` 0.2.13）
- Zenoh: マイコン側 zenoh-pico 1.10.2、ROS 2 側 zenoh-c 1.10.1（詳細は「動作確認の構成」）
- ビルド用 PC と ROS 2 用 PC は、Ubuntu 24.04 LTS

### 今後の課題

残っている課題は [TODO.md](TODO.md) にまとめた。優先して進めるものは次の 3 つ。

- `mturtle_teleop_joy` の追加
- マイコンの時計が約 1% 速い件（[#20](https://github.com/yamati-kz/mrosz-test/issues/20)）
- Parameter の `set` で、まれに `abort()` する件（[#26](https://github.com/yamati-kz/mrosz-test/issues/26)。zenoh-pico 1.10.2 では再現していないが、原因は未特定）

## 当面の対象（#5）

- Topic、Service、Action（Server / Client）、Executor、Parameter（#18）に対応
- Zenoh は client モード
- 評価ボード: ST Nucleo-H743ZI2（Zephyr のボード名 `nucleo_h743zi`）
- Zephyr 本体と zenoh-pico は、このリポジトリに含めず、`west.yml` で外から取得する

## ディレクトリ構成（mros2-mbed / mros2-esp32 に準拠）

```
mros-z/
├── CMakeLists.txt       # Zephyr モジュールのビルド定義
├── Kconfig              # CONFIG_MROS_Z, CONFIG_MROS_Z_LOCATOR など
├── west.yml             # Zephyr と zenoh-pico を外から参照（含めない）
├── zephyr/module.yml    # Zephyr モジュールとして登録するための定義
├── platform/            # 環境に依存する処理（ネットワーク接続。wifi/ は Wi-Fi への接続）
├── include/             # 公開ヘッダ（mros_z の C API、rclcpp 互換、メッセージ型）
├── src/                 # mros-z 本体
├── msgs/ srvs/ actions/ # ヘッダの生成元（tools/mros_z_gen.py）
├── tests/               # PC 上のテストと、C API のビルド確認
└── workspace/           # サンプル（C++。mros2 系と同じ名前の置き場）
```

## ビルド手順

前提: Zephyr SDK（Arm 用ツールチェイン）、west、Python venv は導入済みとする。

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

## CI（#8）

GitHub Actions（`.github/workflows/ci.yml`）で、push（`main`）と Pull Request ごとにビルドチェックを行う。実機は使わない。

| ジョブ | 内容 |
|---|---|
| `host-test` | `tests/host/run.sh`（CDR・rclcpp 互換 API のホストテストと、生成ヘッダが最新かの確認） |
| `zephyr-build` | `workspace/` のサンプル 27 本と、C API の確認（`tests/zephyr/c_api`）を `nucleo_h743zi` 向けに、`esp32s3_wifi_sample` を ESP32-S3 向け（Wi-Fi の blob なし、コンパイルの確認だけ）にビルド（Zephyr 4.4.0 / SDK 1.0.1）。`ros2_talker` / `ros2_listener` は ROS 2 公式サンプル（`ros2/examples` の `jazzy`）を取得して参照する |

- サンプルを `workspace/` に足したら、`ci.yml` の `matrix.sample` にも追加する
- 手元で同じ確認をするには、`tests/host/run.sh` と、上の「ビルド手順」の `west build` を実行する

## 動作確認の構成

```
[Nucleo-H743ZI2] --TCP--> [zenoh ルータ rmw_zenohd(ホスト)] <--> [ROS 2 Jazzy (rmw_zenoh_cpp)]
```

確認した環境:

| 項目 | 内容 |
|---|---|
| ボード | ST Nucleo-H743ZI2（`nucleo_h743zi`） |
| Zephyr / SDK | 4.4.0 / 1.0.1 |
| ビルド用 PC | Ubuntu（x86） |
| ROS 2 側 | Jetson Orin（ARM）、ROS 2 Jazzy |

Zenoh 関連のバージョン（2026-12-15 時点）:

| 側 | Zenoh の実装 | バージョン |
|---|---|---|
| NUCLEO-H743ZI2 | zenoh-pico | 1.10.2 |
| Jetson Orin Nano | zenoh-c（`rmw_zenoh_cpp` 0.2.13 経由） | 1.10.1 |

詳細（コミットとパッケージの版）:

| 側 | 項目 | バージョン |
|---|---|---|
| マイコン | zenoh-pico | 1.10.2（本家 eclipse-zenoh/zenoh-pico、コミット `6a881c2`）。2026-12-15 までは fork（takasehideki/zenoh-pico の `1.8.0_patch`、`1193d97`）の 1.8.0 |
| ROS 2（orin、arm64） | `ros-jazzy-rmw-zenoh-cpp`（ルータ `rmw_zenohd` を含む） | `0.2.13-1noble.20261105.104459` |
| ROS 2（orin、arm64） | `ros-jazzy-zenoh-cpp-vendor` | `0.2.13-1noble.20261104.160025` |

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
ホストの IP アドレスはビルド時に埋め込むため、ルータの DHCP 固定割り当てを推奨。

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

## ルータとの接続の維持（lease、#42）

ボードの zenoh-pico は、ルータから lease の間に何も受信しないと、接続が切れたと判断して閉じ、再接続する。

| 側 | lease | keepalive |
|---|---|---|
| rmw_zenohd（rmw_zenoh_cpp 0.2.13 の既定） | 60000 ms | `keep_alive: 2` → 30 秒ごと |
| zenoh-pico の既定（1.10.2 は `CONFIG_ZENOH_PICO_TRANSPORT_LEASE`、1.8.0 は `Z_TRANSPORT_LEASE`） | 10000 ms | 約 3.3 秒ごと |

zenoh-pico は、接続のときに自分とルータの lease の小さいほうを使う。既定のままだと、ルータが 30 秒ごとにしか送らないのに 10 秒で判断するため、セッションが 20〜30 秒ごとに切れて再接続していた（[#42](https://github.com/yamati-kz/mrosz-test/issues/42)。再接続の途中で `abort()` することもあった）。

そこで、mros-z の Kconfig `CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）で、ボードの lease を設定できるようにした。

- しくみ: mros-z の Kconfig が、zenoh-pico の `CONFIG_ZENOH_PICO_TRANSPORT_LEASE` の既定を `CONFIG_MROS_Z_ZENOH_LEASE_MS` の値にする。設定するのは `CONFIG_MROS_Z_ZENOH_LEASE_MS` だけにする（2 つの値が違うと、ビルドを止める）
  - zenoh-pico 1.8.0 のときは、lease が生成済みのヘッダ `include/zenoh-pico/config.h` に直接書かれていたため、mros-z の CMake が `Z_TRANSPORT_LEASE` の行だけを置き換えたヘッダを作っていた（#43）。1.10.2 では不要になった
- 受信のタイムアウト（`CONFIG_NET_CONTEXT_RCVTIMEO`）: mros-z の Kconfig が有効にする。zenoh-pico は TCP の受信に 100 ms のタイムアウト（`SO_RCVTIMEO`）を設定するが、Zephyr ではこのオプションが無いと設定が失敗し、zenoh-pico はそれを無視する。zenoh-pico 1.10.2 では受信・keepalive・lease の判定が 1 つのスレッドで順に動くので、受信がブロックしたままになると、ルータが応答しなくなっても lease で検知できなかった（実機で確認。1.8.0 は lease が別のスレッドだったので影響がなかった）
- 副作用: ルータが応答しなくなってから切断を検知するまで、lease の 1〜2 倍（60〜120 秒）かかる。zenoh-pico（`src/transport/unicast/lease.c`）は、lease の周期ごとに「前の判定から何か受信したか」を見るだけなので、直前の判定の後に受信があると、次の判定まで切れない。TCP が切れた場合（ルータの再起動など）は、keepalive の送信の失敗か次の判定で、数秒〜十数秒で検知する（実機では、ルータの強制終了の 7〜8 秒後に検知した）
- ルータの keepalive を短くする場合（ルータの設定を変える場合）は、`-DCONFIG_MROS_Z_ZENOH_LEASE_MS=10000` などで戻せる

zenoh-pico のログ（lease 切れは `Closing session because it has expired after ...ms`）は、次のビルドオプションで出る（出力先を `printk` にしないと出ない）。

```bash
west build ... -- -DEXTRA_CFLAGS="-DZENOH_DEBUG=2 -DZENOH_LOG_PRINT=printk"
```

### 実機での確認（zenoh-pico 1.10.2、2026-12-15、NUCLEO-H743ZI2 と orin、lease 60000）

| 試験 | 結果 |
|---|---|
| rmw_zenohd を 130 秒止めて（SIGSTOP）から終わらせる（5 回、mturtle_teleop_joy。うち 3 回はこのブランチの設定のまま） | 止めてから 83〜109 秒後に lease 切れを検知し、ルータを終わらせて（SIGKILL）から 6〜11 秒で再接続（systemd がルータを起動し直す時間を含む）。その後の購読者が 10 Hz で抜けなく受信。`abort()` 0 回。`CONFIG_NET_CONTEXT_RCVTIMEO` が無いと、130 秒の間 lease で検知できなかった |
| lease 2000 で、orin の購読者の出し入れを 40 回繰り返す（mturtle_teleop_joy、#42 の再現の条件、このブランチの設定のまま） | `abort()` 0 回、40 回とも 20 秒で 99〜101 通を受信（1.8.0 では、再接続の途中の `assert` で止まることがあった。1.10.2 は再接続の作りが新しい） |
| 23 サンプル（`tools/hw_test.sh`、相手役は orin、このブランチの設定のまま） | 22 本が合格。action_client_fibonacci は、直前に同じ名前の Action Server のファームを動かしていたため、最初の goal だけ失敗した（下の「トラブル対処」。1.8.0 でも同じ。単独で試すと 12 回とも合格） |

### 実機での確認（zenoh-pico 1.8.0 のとき、2026-12-15、NUCLEO-H743ZI2 と orin、lease 60000）

| 試験 | 結果 |
|---|---|
| mturtle_teleop_joy（`feature/mturtle-teleop-joy` のサンプル）を約 12 分。orin の購読者を 20 秒起動・5 秒停止を 28 回 | lease 切れ 0 回、`abort()` 0 回。受信は毎回 10 秒あたり 100〜101 通。lease 10000 では、同じ試験で 75 秒〜6 分半で `abort()` していた |
| rmw_zenohd を 40 秒止めて（SIGSTOP）から終わらせ、systemd に起動し直させる（5 回） | 5 回とも、数秒で切断を検知して再接続し、その後の購読者が 20 秒で 201 通を受信。`abort()` 0 回 |
| pub_string、mturtle_teleop を各 2 分（lease 60000 と 10000 で比較） | 受信数は同じ（pub_string 121 通、mturtle_teleop は cmd_vel 33 通と `TURTLE MOVED`）。ルータから見たボードの接続は、60000 では 2 分間 1 本のまま、10000 では約 30 秒ごとに張り直し |
| client_add_two_ints を 2 分（同上） | どちらも 122 回成功、失敗 0 回（応答を毎秒受け取るので、10000 でも切れなかった） |

1.8.0 のときは、再接続の途中の `abort()`（zenoh-pico の assert）そのものは直していなかった（原因は #42 に記録、1.8.0 向けの修正案は `patches/zenoh-pico-1.8.0/`）。1.10.2 では再接続の作りが変わり、上の表のとおり起きていない。

## 確認結果

- `pub_string`: `ros2 topic echo /chatter` で受信できた
- `sub_string`: `ros2 topic pub` の String を受信できた
- `ros2 topic info -v /chatter` で、`mros_z_node` が Publisher / Subscription として表示された
- `ros2 node list` に `/mros_z_node` が表示された

## トラブル対処

| 症状 | 対処 |
|---|---|
| `Command 'west' not found` | Zephyr の venv を有効にする（`source ~/zephyrproject/.venv/bin/activate`） |
| `STM32_Programmer_CLI not found` | `west flash -r openocd` |
| openocd で `read_memory ... failed` | 表示されても `wrote ... bytes` と起動ログが出れば書き込めている |
| `net_dhcpv4_start` の incompatible pointer type | `net_if.h` を `dhcpv4.h` より先に include する（修正済み） |
| `ros2 topic echo` の Ctrl+C で `rcl_shutdown already called` | 終了時のメッセージで、受信には影響なし |
| 20〜30 秒ごとに再接続する（zenoh-pico のログに `Closing session because it has expired after 10000ms`） | ボードの lease がルータの keepalive の間隔より短い。`CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）を確認する（「ルータとの接続の維持」） |
| 書き込みの直後、Client の最初の呼び出し（`send_goal` など）だけ返事がない（`no response to send_goal`） | 書き込み（リセット）の前のファームが、同じ名前の Server だった。ルータは、古いボードのセッションと Server を、lease 切れ（60〜120 秒）か TCP の切断に気づくまで残すので、新しいボードが古い Server を見つけて呼んでしまう。2 回目以降は通る。直前のファームと名前が重なる試験では、間を空けるか、最初の失敗を許す（1.8.0 と 1.10.2 のどちらでも、実機で 3 回中 3 回起きた） |
| 書き込み・リセットの直後に送った `ros2 param set` に返事がなく、終わらない | 新しいボードの Server がルータに登録される前に送ったため、ルータに残っている書き込み前の古い Server に送られた（#49、実機で確認）。登録は、起動から 1〜2 秒後が多いが、IP アドレスの取得が遅いと 6 秒後のこともあった。秒数で待つより、ボードのログに `service: ...` か、サンプルの周期的な表示が出てから送る。`ros2 service list` には古い Server も出るので、判断に使えない。`ros2 param set` は返事を待つ時間の上限が長い（rmw_zenoh の既定で 600 秒）ので、止まったら Ctrl-C で終わらせて送り直す。スクリプトでは `timeout -s INT -k 2 8 ros2 param set ...` のようにする（SIGTERM では終わらなかった） |

## 残作業（初期の確認項目）

- [x] Nucleo-H743ZI2 でビルドを通す
- [x] `pub_string` → ROS 2（rmw_zenoh_cpp）の `ros2 topic echo /chatter` で受信
- [x] ROS 2 の `ros2 topic pub /chatter ...` → `sub_string` で受信
- [x] Nucleo-H743ZI2 固有の差異の確認（今回の範囲では、追加の overlay なしで動作）
- [ ] `sub_string` の受信間隔が約 1.010 秒（送信は 1 Hz 指定）。マイコンの時計が約 1% 速いことが原因とみられる（[#20](https://github.com/yamati-kz/mrosz-test/issues/20) で調査）

## rclcpp 互換 API（#13）

方針: rcl は採用せず、rclcpp 互換の独自 API を実装する（micro-ROS は目標にしない）。
最初の合格ラインは、ROS 2 の talker/listener が無修正で H743 上で動くこと。

| Issue | 内容 | 状態 | サンプル |
|---|---|---|---|
| A | C++17 の土台 | 完了（2026-12-06） | `workspace/cpp_check` |
| B | Node と Publisher | 完了（2026-12-06） | `workspace/pub_string` |
| C | Subscription と spin | 完了（2026-12-06） | `workspace/sub_string` |
| D | Timer と talker/listener の検証 | 完了（2026-12-06） | `workspace/ros2_talker`、`workspace/ros2_listener` |

### 層の構造と、C / C++ の使い分け

プロジェクトは分けず、1 つのリポジトリで層を分ける。

```
rclcpp 互換（C++）   include/rclcpp/    C++ で組む人、ROS 2 のコードをそのまま動かしたい人
        ↓
mros_z の C API      mros_z.h           C で組む人
        ↓
zenoh-pico
```

- C で組む場合は、`mros_z.h`（`mros_z_create_publisher` など）を直接使う
- C++ の層は、ヘッダだけで、C API を呼ぶ。使わなければ ROM に入らない
- ROS 2 との互換の処理（QoS、型ハッシュ、liveliness）は、C 層の 1 か所にある
- 将来、C で「rcl に近い書き方」（rclc のような `init → node → publisher → executor`）の要望が出たら、別プロジェクトにせず、C API の上に薄い層（`mros_z_rclc.h` など）を足す
- 現状の C API は、rclcpp 互換の層の下請けとして作った。C 単独で使うには、タイマーと spin が足りない
- C++ の層は、Kconfig で切り替えられるようにする案がある（未実装）

### Issue A: C++17 の土台

```bash
west build -b nucleo_h743zi mros-z/workspace/cpp_check -p
west flash -r openocd
```

- 確認: `std::string`、`std::shared_ptr`、`std::function`、`std::chrono`、`std::vector` が動作し、コンソールに `cpp_check: OK, count=3, period=1000 ms` が1秒ごとに出る
- サイズ: FLASH 24,544 B（1.17%）、RAM 89,676 B（17.10%）
- 例外と RTTI は無効のままで動作。libc のヒープは 64 KB（今後の調整対象）

### Issue B: Node と Publisher

`include/rclcpp/` と `include/std_msgs/msg/string.hpp` に、rclcpp 互換のヘッダを置く。

```bash
west build -b nucleo_h743zi mros-z/workspace/pub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

- 確認: orin（rmw_zenoh_cpp）の `ros2 topic echo /chatter std_msgs/msg/String` で `Hello mros-z (C++): N` を受信
- グラフ: `ros2 node list` に `/mros_z_node`、`ros2 topic info -v /chatter` に Publisher `mros_z_node`（型ハッシュ一致）が表示された
- サイズ: FLASH 219,644 B（10.47%）、RAM 324,476 B（61.89%）
- 確認時の構成: ルータと ROS 2 は orin、ビルドと書き込みは別の Ubuntu PC、Zephyr 4.4.0 / SDK 1.0.1

制限（以降の Issue で対応）:

- ノード名は `CONFIG_MROS_Z_NODE_NAME` で固定（`Node("xxx")` の名前は無視して警告）
- QoS は「QoS の指定」の節を参照
- メッセージ型は `std_msgs::msg::String` のみ
- `rclcpp::init` の前に、IPv4 アドレスの取得を済ませておく（サンプルは `mros_z_platform_network_connect`）

### Issue C: Subscription と spin

```bash
west build -b nucleo_h743zi mros-z/workspace/sub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

orin から publish して確認する。

```bash
ros2 topic pub /chatter std_msgs/msg/String "{data: 'hello from orin'}"
```

コンソールに `[INFO] [mros_z_node]: I heard: 'hello from orin'` が出る。

- 確認: orin の `ros2 topic pub /chatter ...`（1 Hz）を、`spin` 内のコールバックで受信できた
- サイズ: FLASH 217,340 B（10.36%）、RAM 324,476 B（61.89%）

- `create_subscription<MessageT>(topic, qos, callback)`: callback は `void(const MessageT &)`、`void(std::shared_ptr<const MessageT>)`、`std::bind`、ラムダのどれでもよい
- 受信は zenoh のスレッドでキューに積み、コールバックは `rclcpp::spin(node)` / `rclcpp::spin_some(node)` を呼んだスレッドで実行する
- キューの深さは QoS の depth（例: `10`）。超えたら古いものから捨てる
- サンプルは ROS 2 の minimal_subscriber と同じ形（`rclcpp::Node` を継承し、メンバ関数を `std::bind`）

### Issue D: Timer と、公式 talker/listener の無修正ビルド

- `create_wall_timer(period, callback)`: `500ms` や `1s` などの `std::chrono` を受け付ける。呼ばれるのは `spin` / `spin_some` の中
- 周期は期限の積み上げで管理する（コールバックの実行時間では周期がずれない）。1 周期以上遅れたときは、まとめて呼ばず、今から数え直す
- `mros_z_init`（`rclcpp::init` から呼ばれる）が、IPv4 アドレス（DHCPv4）が付くまで待つ（`CONFIG_MROS_Z_WAIT_NETWORK`、既定で有効）。公式サンプルは `main()` でネットワークを待たないため
- `workspace/ros2_talker` と `workspace/ros2_listener` は、ROS 2 公式の minimal_publisher / minimal_subscriber（メンバ関数版）のソースを、**コピーせず、修正せずに**、CMake から直接参照してビルドする

```bash
# 1. 公式サンプルを取得する（1 回だけ）
git clone -b jazzy https://github.com/ros2/examples ~/ros2_examples

# 2. talker（orin で `ros2 topic echo /topic std_msgs/msg/String`）
west build -b nucleo_h743zi mros-z/workspace/ros2_talker -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd

# 3. listener（orin で `ros2 topic pub /topic std_msgs/msg/String "{data: 'hello'}"`）
west build -b nucleo_h743zi mros-z/workspace/ros2_listener -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

- 周期の確認: talker は 500 ms 周期なので、orin で `ros2 topic hz /topic` を実行し、約 2.000 Hz になること
- 公式サンプルのノード名（`minimal_publisher` など）は、`CONFIG_MROS_Z_NODE_NAME`（既定 `mros_z_node`）に置き換わり、起動時に警告が出る。公式の名前にしたい場合は `-DCONFIG_MROS_Z_NODE_NAME=\"minimal_publisher\"` を付ける
- 公式の `main(int argc, char * argv[])` は、Zephyr の `main(void)` 呼び出しで argc/argv が不定になるが、`rclcpp::init` は引数を使わないので影響しない

確認結果（Nucleo-H743ZI2、orin: rmw_zenoh_cpp）:

- talker（公式 minimal_publisher、無修正）: `ros2 topic echo /topic` で `Hello, world! N` を連続して受信できた（欠落なし）。FLASH 221,584 B（10.57%）、RAM 324,476 B（61.89%）
- listener（公式 minimal_subscriber、無修正）: `ros2 topic pub /topic ...` の String を、すべて受信できた（8 回送信、8 回受信）
- 周期: `ros2 topic hz /topic` は 2.020 Hz（0.5 s 指定、間隔 0.494〜0.496 s、標準偏差 0.6 ms）。ばらつきは小さく、ずれの積み上がりはない
- `rclcpp::init` の中で DHCPv4 を待つので、公式の `main()` のままで動く

未解決（[#20](https://github.com/yamati-kz/mrosz-test/issues/20)）: 周期が約 1% 速い（マイコンの 500 ms が、実時間で約 495 ms）。以前の C 版サンプルの受信間隔（約 1.010 秒）と同じ向き・同じ大きさで、タイマの実装ではなく、マイコンの時計設定（Zephyr が想定する CPU 周波数と実際の周波数のずれ）が原因とみられる。別 Issue で調べる。

## echoback_string（mros2-mbed / mros2-esp32 と同じサンプル）

マイコンが `/to_linux` へ String を 1 秒周期で publish し、ROS 2 側が折り返した `/to_stm` を subscribe して表示する。

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/echoback_string -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
picocom -q -b 115200 /dev/ttyACM0
```

ROS 2 側（`rmw_zenohd` を起動した状態で）、`/to_linux` を `/to_stm` へ折り返す。

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 run topic_tools relay /to_linux /to_stm
```

コンソールに `publishing msg: 'Hello from mros-z onto STM32: N'` と `subscribed msg: 'Hello from mros-z onto STM32: N'` が、同じ番号で出れば合格。

## echoreply_string（mros2-mbed / mros2-esp32 と同じサンプル）

マイコンが `/to_stm` の String を subscribe し、受信した内容をそのまま `/to_linux` へ publish して返す。`echoback_string` と対になる。

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/echoreply_string -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
picocom -q -b 115200 /dev/ttyACM0
```

ROS 2 側（`rmw_zenohd` を起動した状態で、端末ごとに `source` と `export` が必要）。

```bash
# 端末 1: 返ってきた内容を表示する
ros2 topic echo /to_linux std_msgs/msg/String

# 端末 2: マイコンへ送る
ros2 topic pub -r 1 /to_stm std_msgs/msg/String "{data: 'hello'}"
```

マイコンに `subscribed msg: 'hello'` と `publishing msg: 'hello'` が出て、端末 1 に `data: hello` が届けば合格。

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
- ほかのサンプルは、ESP32-S3 では確認していない

**うまくいかないとき**

- `Wi-Fi connection failed or lost` をくり返す: SSID の間違いか、5 GHz 側の SSID を書いていることが多い。`CONFIG_WIFI_LOG_LEVEL_DBG=y` を足すと理由が出る（201 は AP が見つからない）。このログはドライバのもので、パスワードは出ない。`CONFIG_NET_L2_WIFI_MGMT_LOG_LEVEL_DBG` は**パスワードがログに出る**ので使わない
- 起動時の `<err> os: tid ... is in use!`: 動作に影響はない。Wi-Fi ドライバが動的スレッドの機能を有効にするため、zenoh-pico がスレッドを作るときに毎回 1 行出る（使用中のスタックは解放しない、という表示）

### 設定

- `CONFIG_MROS_Z_WIFI=y` にすると、`mros_z_platform_network_connect()` が先に AP へ接続する。切れたときは、ドライバが自動でつなぎ直す設定にした（受信中に切れた場合の復帰は未確認）
- メモリは、内蔵 RAM だけで動くよう H743 のサンプルより減らした。静的な使用量は 335,416 バイト（DRAM 399,108 バイトの 84%、ヒープ 120,000 バイトを含む）
- フラッシュは 8 MB、PSRAM は使わない設定で、16 MB のボードでもそのまま動いた。容量を合わせるときは、`west build` に `-S espressif-flash-16M` などを付ける（未確認）

## ルータなしでボード同士をつなぐ（peer、#12）

片方のボードが TCP で待ち受け（listen）、もう片方が直接つなぐ。Zenoh ルータもマルチキャストも使わない。

```
[ESP32-S3 pub_string（client）] --Wi-Fi の AP / Ethernet--> [NUCLEO-H743ZI2 sub_string（peer、listen）]
```

```bash
W=$PWD/mros-z/workspace
# 待ち受ける側（H743）。tcp/0.0.0.0:7447 で listen する
west build -p -d build_listen -b nucleo_h743zi $W/sub_string -- -DCONFIG_MROS_Z_MODE_PEER=y
# つなぐ側（ESP32-S3）。locator は、ルータではなく相手のボード
west build -p -d build_connect -b esp32s3_devkitc/esp32s3/procpu $W/pub_string -- \
  "-DEXTRA_CONF_FILE=$W/esp32s3_wifi_sample/prj.conf;$W/esp32s3_wifi_sample/boards/esp32s3_devkitc_esp32s3_procpu.conf;$HOME/.config/mros-z/wifi.conf" \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<待ち受ける側の IP>:7447\" \
  -DCONFIG_MROS_Z_CONNECT_TIMEOUT_MS=-1 -DCONFIG_MROS_Z_RANDOM_ENTITY_ID=y
```

| 設定 | 使う側 | 意味 |
|---|---|---|
| `CONFIG_MROS_Z_MODE_PEER` | 待ち受ける側 | peer にして listen する（既定は client） |
| `CONFIG_MROS_Z_LISTEN_LOCATOR` | 待ち受ける側 | 待ち受ける locator（既定 `tcp/0.0.0.0:7447`） |
| `CONFIG_MROS_Z_CONNECT_TIMEOUT_MS` | つなぐ側 | 相手がまだ起動していないときに待つ時間。`0` は 1 回で失敗（client の既定）、`-1` はつながるまで待つ |
| `CONFIG_MROS_Z_RANDOM_ENTITY_ID` | つなぐ側 | 再起動のあとに、待ち受ける側から切断されるのを防ぐ（下の「制限」） |

- つなぐ側は client のままにする。zenoh-pico 1.10.2 の peer は、切れた相手につなぎ直さない（PC で確認）
- 待ち受ける側の `CONFIG_MROS_Z_ZENOH_LEASE_MS` は、既定が 10000 になる。接続のときに小さいほうへ揃うので、つなぐ側は変えなくてよい
- 既定（client）のままなら、動作は変わらない（`pub_string`、`sub_string`、`service_add_two_ints`、`qos` の H743 のファームが、変更前と同一）

### 実機での確認（2026-12-18、NUCLEO-H743ZI2 と ESP32-S3-DevKitC-1、String を 1 秒に 1 通）

どちらのファームにも、ルータの IP は含まれない。ルータ自体は、同じネットワークで動いたまま。H743 のログは即時出力（`CONFIG_LOG_MODE_IMMEDIATE=y`）にして数えた。

| 確認したこと | ESP32-S3 → H743 | H743 → ESP32-S3 |
|---|---|---|
| 5 分間の番号の連続 | 309 通、欠落 0 | 312 通、欠落 0 |
| 30 分の連続運転 | 1826 通、欠落 0、切断と再接続 0 回 | 1833 通、欠落 0、切断と再接続 0 回 |
| H743 をリセット | 3/3 復帰（8〜10 秒） | 3/3 復帰（8〜10 秒） |
| ESP32-S3 をリセット | 62/62 復帰（5〜15 秒） | 12/12 復帰（6〜14 秒） |
| H743 を 30 秒遅れて起動 | つながった（2/2） | つながった（2/2） |

リセットから復帰までに送られた分は届かない。復帰後の番号に欠落はない。

### 制限（zenoh-pico 1.10.2）

- 待ち受ける側は、相手の liveliness トークンを、全接続で共通の番号の表に入れ、切断しても消さない（`src/session/liveliness.c`）。番号は起動のたびに 1 から始まるので、`CONFIG_MROS_Z_RANDOM_ENTITY_ID` が無いと、再起動した相手を `Duplicate token id` として毎回切断する
- 消えないトークンのため、**つなぐ側が再起動するたびに、待ち受ける側のヒープが 728 バイトずつ減る**（publisher 1 つの ESP32-S3 を 50 回リセットして、12,800 → 49,200 バイト）。待ち受ける側（H743、`CONFIG_HEAP_MEM_POOL_SIZE=150000`）で使える総量は、実機で読むと 149,572 バイトだった。計算上は (149,572 − 12,800 − 一時的な増加 約 2,000) ÷ 728 で、約 185 回で使い切る（使い切るまでの試験はしていない）。待ち受ける側を再起動すると戻る。リセットが無ければ、30 分間増えなかった
- つなぐ側が再起動すると、待ち受ける側は、古い接続が lease で片付くまで（10 秒前後）CPU を使い続け、優先度の低いスレッド（ログの出力など）が動かない。`CONFIG_ZENOH_PICO_RUNTIME_IDLE_READ_TASK_SLEEP` では直らなかった
- 確認していないこと: ルータを止めた状態、3 台以上の接続、Service / Action / Parameter、分割が要る大きなメッセージ、30 分を超える連続運転、`ros2` コマンドや ROS 2 のノードとの直接の接続、Wi-Fi の AP の切断、マルチキャストとスカウティング

## mturtle_teleop（mros2-mbed と同じサンプル）

マイコンのシリアルコンソールから 1 文字ずつ読み、`/turtle1/cmd_vel` へ `geometry_msgs/msg/Twist` を publish する。キー配置は `teleop_twist_keyboard` と同じ（初期値は speed 0.5、turn 1.0）。

| キー | 動作 |
|---|---|
| `u` `i` `o` / `j` `k` `l` / `m` `,` `.` | 進む向き（`i` 前進、`,` 後退、`j` / `l` 左右に回転、`k` 停止、`u` `o` `m` `.` は前進・後退しながら回転） |
| `q` / `z` | 並進と回転の速さを 10% 上げる / 下げる |
| `w` / `x` | 並進の速さだけを 10% 上げる / 下げる |
| `e` / `c` | 回転の速さだけを 10% 上げる / 下げる |

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/mturtle_teleop -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
picocom -q -b 115200 /dev/ttyACM0   # ここでキーを押す
```

ROS 2 側（`rmw_zenohd` を起動した状態で）、turtlesim を起動する。

```bash
ros2 run turtlesim turtlesim_node
```

- キー入力は Zephyr の `console_getchar()`（`CONFIG_CONSOLE_SUBSYS`、`CONFIG_CONSOLE_GETCHAR`）で読む。publish は入力を待つ `main()` のループから行い、`spin` は使わない
- mros2-mbed では QoS の都合で mROS 用の `mturtlesim` が必要だったが、rmw_zenoh では標準の `turtlesim` で動いた
- mros2-mbed との差分: CR / LF は無視する（端末の Enter で `ERROR: wrong command` が出ないように）。ノード名は他のサンプルと同じ `mros_z_node`

### 実機での確認（2026-12-14、NUCLEO-H743ZI2 と orin）

`tools/hw_test.sh` の `-s`（シリアルへのキー送信）と `PEER_EXPECT`（相手役の出力の判定）で、自動で確認した。orin 側は、画面なしで `turtlesim_node` を起動し、`workspace/mturtle_teleop/host/watch_turtle.py` で `/turtle1/cmd_vel` と `/turtle1/pose` を見る。

```bash
export PEER_CMD="ssh orin '. ~/ros2env.sh; (QT_QPA_PLATFORM=offscreen ros2 run turtlesim turtlesim_node >/dev/null 2>&1 &); sleep 3; python3 -u - --mturtle-watch' < workspace/mturtle_teleop/host/watch_turtle.py"
export PEER_KILL="ssh orin \"pkill -f -- 'mturtle-watch|turtlesim_node'\""
export PEER_EXPECT="TURTLE MOVED" SEND_DELAY=10
tools/hw_test.sh mturtle_teleop -s 'iiiijjq,kxuoml.ec' -e "currently: speed 0.4950 / turn 1.0890" -t 90
```

| 項目 | 結果 |
|---|---|
| publish と受信 | マイコンの publish 13 回を、orin で 13 回とも受信。値も一致（例: `q` の後の `,` は `linear.x=-0.5500`、`x` の後の `u` は `linear.x=0.4950 angular.z=1.1000`） |
| turtlesim | `/turtle1/pose` が初期位置（x=5.544）から動いた（`TURTLE MOVED x=5.648`） |
| 速さの変更 | `q` `x` `e` `c` の後の表示が `speed 0.4950 / turn 1.0890` で、計算どおり |

注: orin 側の購読が立ち上がる前にキーを送ると、最初の数回の cmd_vel が届かなかった（購読が始まった後は取りこぼしなし。18 回中 18 回）。そのため `SEND_DELAY=10` で、キーを送る前に待つ。

## メッセージ型の追加（String 以外）

mros2-mbed / mros2-esp32 のサンプルが使う型に対応した。`.msg` から、構造体、CDR の変換、型名、型ハッシュを持つヘッダを生成する。

| パッケージ | 型 | サンプル |
|---|---|---|
| `std_msgs` | `String`、`Bool`、`Int32`、`Float32`、`Float64`、`UInt16`、`UInt32`、`Header` | `pub_float32`、`sub_uint16`（`pub_string` など） |
| `geometry_msgs` | `Vector3`、`Point`、`Quaternion`、`Pose`、`Twist` | `pub_twist`（`/cmd_vel`）、`sub_pose`（`/pose`） |
| `sensor_msgs` | `Image`、`Imu` | `pub_image`（`/image`、mono8 の 32x24）、`pub_imu` / `sub_imu`（`/imu`） |
| `builtin_interfaces` | `Time` | （`Header` と `Image` が使う） |

使い方は、これまでの API と同じ。

```cpp
#include "geometry_msgs/msg/twist.hpp"
auto pub = node->create_publisher<geometry_msgs::msg::Twist>("cmd_vel", 10);
```

型を足すには、`msgs/<パッケージ>/msg/<型名>.msg` を置いて、ヘッダを生成する。

```bash
python3 tools/mros_z_gen.py                                  # include/ にヘッダを生成する
python3 tools/mros_z_gen.py --verify-ros /opt/ros/jazzy/share   # ROS 2 の PC で、型ハッシュを ROS 2 の値と照合する
tests/host/run.sh                                            # PC 上のテスト（Zephyr は不要）
```

- 型ハッシュ（`RIHS01_...`）は、ROS 2 の型記述（REP-2011）から計算する。`--verify-ros` で、全 16 型（`Imu` を含む）が ROS 2 Jazzy の値と一致することを確認済み
- ヘッダの名前は rosidl と同じ変換（`UInt16` → `u_int16.hpp`）
- 同じ仕組みで、`String` も CDR の汎用の経路を通る（C 層の `mros_z_*_raw` API）
- 制限: `Image` は、大きい画像だと zenoh-pico のバッチサイズと RAM の調整が必要。そのほかの `.msg` の対応範囲は、次の「あらゆる型への対応（#10）」を参照

### あらゆる型への対応（#10）

方針: **CDR は自作（`include/mros_z/cdr.hpp`）を続け、`.msg` からの生成ツールを広げる**。micro-CDR（eProsima）には切り替えない。

自作を続ける理由:

- micro-CDR は、C のライブラリで、呼び出し側が用意したバッファに書き込む API（`ucdrBuffer`）を持つ。メッセージ型ごとの変換コードは、利用者が書く形になる。このリポジトリは、`.msg` から変換コード（`Codec<T>`）まで生成するので、型の入れ子や配列を扱う部分は、どちらの CDR でも自前で生成する必要がある
- 自作の CDR は、約 200 行。ROS 2 側との一致（型ハッシュ 15 型、`Twist` / `Pose` / `Image` の CDR のバイト列）は、すでに確認している。置き換えると、実機の確認をやり直すことになる
- rmw_zenoh が使う形式（PLAIN_CDR のリトルエンディアン、先頭 4 バイトのヘッダ）だけを扱えばよく、ビッグエンディアンなどは不要
- 依存が増えない（`west.yml` に追加するモジュールがない）

自作の弱み（今は許容している）:

- 書き込みに `std::vector` を使うので、送信のたびにヒープを使う。ヒープを使わない書き込み（固定バッファ）が必要になったら、`Writer` だけを差し替える。生成された `Codec<T>` は `Writer` / `Reader` のメソッドだけを呼ぶので、`.msg` から生成した部分は変わらない。そのときに micro-CDR を `Writer` / `Reader` の中身にする、という選び方もできる
- 保守は自分たちで行う。CDR の仕様の差（XCDR2 など）が必要になったら、再検討する

対応した `.msg` の記法:

| 記法 | 扱い |
|---|---|
| `int8`〜`uint64`、`float32`、`float64`、`bool`、`byte`、`char`、`string` | 対応（`char` は `uint8_t`、rosidl と同じ） |
| `string<=N` | 対応。型ハッシュには上限を含める。受信時に長さは検査しない |
| `T[N]`（固定長）、`T[<=N]`（上限つき）、`T[]`（可変長） | 対応。`T` は、プリミティブでも入れ子の型でもよい。`bool[]` も対応 |
| 入れ子の型（`pkg/Name`、同じパッケージの `Name`、`Header`） | 対応 |
| 定数（`uint8 FOO=1`、`string BAR="x"`） | `static constexpr` のメンバとして生成する。型ハッシュには含めない（ROS 2 と同じ） |
| プリミティブの既定値（`float64 x 1.5`） | 対応。`string` と配列の既定値は無視する |
| `wstring`、`wstring<=N` | 対応。C++ の型は、ROS 2 と同じ `std::u16string`（UTF-16）。既定値は無視する |
| `wchar` | **未対応**。生成時にエラーで止まる（黙って通さない） |

`/opt/ros/jazzy/share` などの ROS 2 の `.msg`、または自作の `.msg` から、使う型だけを生成できる。

```bash
# ROS 2 の型を、参照先も含めて include/ へ生成する
python3 tools/mros_z_gen.py --msgs-dir /opt/ros/jazzy/share --only sensor_msgs/msg/Imu

# 自作の .msg（<DIR>/<パッケージ>/msg/<型名>.msg）を、別の場所へ生成する
python3 tools/mros_z_gen.py --msgs-dir my_msgs --only my_pkg/msg/Foo --out build/gen

# 生成した型の型ハッシュを、ROS 2 の値と照合する（ROS 2 の PC で）
python3 tools/mros_z_gen.py --msgs-dir /opt/ros/jazzy/share --only sensor_msgs/msg/Imu \
  --verify-ros /opt/ros/jazzy/share
```

- `--msgs-dir` は何度でも指定でき、先に書いたものが優先される。`--msgs-dir` を使うときは、`--only` で型を指定する（ROS 2 全体を生成しないため）
- 生成した `include/<パッケージ>/msg/*.hpp` は、リポジトリに入れて使う（`tools/mros_z_gen.py --check` の対象は、`msgs/` の型だけ）
- PC 上のテスト（`tests/host/run.sh`）に、全プリミティブ型、配列、定数、入れ子の配列、切れたデータの拒否を追加した。テスト用の `.msg` は `tests/host/msgs/`

実機・ROS 2 での確認（2026-12-07、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）:

固定長配列 `float64[9]` を 3 つ持つ `sensor_msgs/Imu` で確認した（サンプル: `pub_imu`、`sub_imu`）。

| 項目 | 結果 |
|---|---|
| 型ハッシュ（`--verify-ros`） | `sensor_msgs/msg/Imu` が ROS 2 Jazzy の値（`RIHS01_7d9a00ff...`）と一致。`ros2 topic info -v /imu` の表示も同じ |
| 送信（`pub_imu`） | 動作。orin の `ros2 topic echo /imu sensor_msgs/msg/Imu` で、3 つの配列 27 要素（0.0〜0.8、1.0〜1.8、2.0〜2.8）が添字の順に届いた。`frame_id`、`linear_acceleration.z` も一致 |
| 受信（`sub_imu`） | 動作。orin の `ros2 topic pub -r 1 /imu ...` を、マイコンが 49 回送信に対して 49 回、すべて同じ値で受信した |

- `0.30000000000000004` などの表示は、サンプルが `0.1 * i` を倍精度で計算した結果で、誤差ではない
- 起動済みのルータがあると、`rmw_zenohd` の再起動は `Address already in use` になる（動作には影響しない）

未確認:

- `string<=N`、`T[<=N]`（上限つき配列）を含む型の**型ハッシュ**。これらを使う ROS 2 の型で、`--verify-ros` を実行して確認する。PC 上のテストでは、CDR のバイト列は手計算の期待値と一致している

### wstring

```cpp
example_interfaces::msg::WString msg;
msg.data = u"こんにちは";      // std::u16string
publisher->publish(msg);
```

- rmw_zenoh は、UTF-16 の 1 単位を 4 バイトで送る。英数字は `string` の約 4 倍の大きさになり、日本語でも `string`（UTF-8、かなと漢字はおもに 1 文字 3 バイト）より大きい。特に理由がなければ `string` を使う
- サンプル: `workspace/echoreply_wstring`（`/to_stm` を受信して、末尾に文字を足して `/to_linux` に返す）。orin 側の確認は `host/check_wstring.py`（ボードが起動してから始める）

実機での確認（2026-12-17、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）: 空文字、`a`、`hello`、`こんにちは`、漢字と英字の混在、絵文字（サロゲートペア）、200 文字の 7 種類を往復させて、3 周とも全部一致。`example_interfaces/msg/WString` の型ハッシュも、ROS 2 の値と一致（`--verify-ros`）。

### 動作確認の結果（Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）

| 項目 | 結果 |
|---|---|
| 型ハッシュ 15 型（`--verify-ros`） | 一致 |
| PC 上のホストテスト（CDR のバイト列、境界、不正な入力） | 合格 |
| `String`（`ros2_talker`、既存サンプルの回帰） | 動作、orin で受信 |
| `Twist` 送信（`pub_twist`） | 動作、orin の `ros2 topic echo /cmd_vel geometry_msgs/msg/Twist` で、マイコンのログと同じ値を受信 |
| `Pose` 受信（`sub_pose`） | 動作、orin の `ros2 topic pub /pose` の値（position 1,2,3、orientation 0,0,0,1）を、マイコンが同じ値で受信 |
| `UInt16` 受信（`sub_uint16`） | 動作、orin の `ros2 topic pub /uint16` の 1234 と 65535 を、マイコンが同じ値で受信（符号なしの 2 バイトを確認） |
| `Float32` 送信（`pub_float32`） | 動作、orin の `ros2 topic echo /float32` で、0.0 から 0.5 ずつ増える値を受信 |
| `Image` 送信（`pub_image`） | 動作、orin の `ros2 topic echo /image --no-arr` で、24x32、mono8、step 32、data 768 バイト、`header.stamp` が 1 秒ずつ増えるのを受信 |

- `Twist` で、`double` の 8 バイト境界と、入れ子の構造体（`linear` / `angular`）の CDR 変換が、ROS 2 側と合うことを確認した
- `Pose` で、入れ子の構造体の受信（CDR の読み取り）も、ROS 2 側の送信と合うことを確認した
- `Image` で、入れ子の `Header`、文字列、可変長配列（`uint8[]`）の変換も、ROS 2 側と合うことを確認した。768 バイトでは、zenoh-pico のバッファ調整は不要だった。大きい画像は未確認
- orin の表示 `0.30000000000000004` は、サンプルが `0.1 * 3` を倍精度で計算した結果で、誤差ではない
- ビルド時に、ルータの locator を指定する（既定値は `192.168.11.2`）。書き込みは、openocd を指定する

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/sub_pose -- -DCONFIG_MROS_Z_LOCATOR=\"tcp/192.168.0.11:7447\"
west flash --runner openocd
```

- 確認の手順（orin 側）

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 topic echo /cmd_vel geometry_msgs/msg/Twist                  # pub_twist
ros2 topic pub -r 1 /pose geometry_msgs/msg/Pose "{position: {x: 1.0, y: 2.0, z: 3.0}, orientation: {x: 0.0, y: 0.0, z: 0.0, w: 1.0}}"   # sub_pose
ros2 topic pub -r 1 /uint16 std_msgs/msg/UInt16 "{data: 1234}"    # sub_uint16
ros2 topic echo /float32 std_msgs/msg/Float32                     # pub_float32
ros2 topic echo /image sensor_msgs/msg/Image --no-arr             # pub_image
```

### Service Server（#11）

Service **Server** に対応した（Client は「Service Client」の節を参照）。ROS 2 の Service は、zenoh の queryable として提供する（rmw_zenoh 互換）。
`ros2 service call` などの ROS 2 側の Client から、マイコンの Service を呼べる。

```cpp
#include "example_interfaces/srv/add_two_ints.hpp"

void add(const std::shared_ptr<example_interfaces::srv::AddTwoInts::Request> request,
         std::shared_ptr<example_interfaces::srv::AddTwoInts::Response> response)
{
	response->sum = request->a + request->b;
}

auto node = rclcpp::Node::make_shared("mros_z_node");
auto service = node->create_service<example_interfaces::srv::AddTwoInts>("add_two_ints", &add);
rclcpp::spin(node);
```

- C API: `mros_z_create_service_raw`、`mros_z_service_respond_raw`、`mros_z_request_release`（`mros_z.h`）
- コールバックは、Topic の Subscription と同じく、`spin` / `spin_some` を呼んだスレッドで実行する。コールバックが戻ると、`response` が返信される
- 受信した Request は、返信するまで保持する。個数の上限は `CONFIG_MROS_Z_MAX_PENDING_REQUESTS`（既定 4）。超えたときは、古いものから返信せずに捨てる（クライアントはタイムアウトする）。Service の個数の上限は `CONFIG_MROS_Z_MAX_SERVICES`（既定 4）
- `.srv` からの生成: `srvs/<パッケージ>/srv/<型名>.srv` を置いて `python3 tools/mros_z_gen.py` を実行すると、`include/<パッケージ>/srv/<snake_case>.hpp` ができる。`--only example_interfaces/srv/AddTwoInts --msgs-dir <DIR>` のように、`.msg` と同じ使い方で、任意の場所の `.srv` も生成できる
- Service の型ハッシュは、Request / Response と、rosidl が足す Event の型記述から計算する。`example_interfaces/srv/AddTwoInts` は、rmw_zenoh のドキュメントにある値（`RIHS01_e118de6b...`）と一致する。ROS 2 が入った PC では、`--verify-ros /opt/ros/jazzy/share` で照合できる
- 制限: Service の QoS は固定（reliable、volatile、depth 10）、`rmw_request_id_t` 付きのコールバックには未対応、Client（`create_client`）は「Service Client」の節を参照

```bash
west build -b nucleo_h743zi mros-z/workspace/service_add_two_ints -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 service call /add_two_ints example_interfaces/srv/AddTwoInts "{a: 2, b: 3}"   # sum=5
```

実機での確認（2026-12-07、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）:

| 項目 | 結果 |
|---|---|
| 起動 | `service: 0/add_two_ints/example_interfaces::srv::dds_::AddTwoInts_/RIHS01_e118de6b...` が出て、`Ready to add two ints.` を表示 |
| グラフ | orin の `ros2 service list -t` に `/add_two_ints [example_interfaces/srv/AddTwoInts]`、`ros2 node info /mros_z_node` の Service Servers に `/add_two_ints` が表示された |
| 呼び出し | `ros2 service call /add_two_ints example_interfaces/srv/AddTwoInts "{a: 2, b: 3}"` で `sum=5` を受信 |
| 連続呼び出し | 同じ呼び出しを 10 回続けて、10 回とも `sum=5`（保持スロットが解放され続けることを確認） |
| 負数と大きい値 | `{a: -7, b: 1000000000000}` で `sum=999999999993` を受信（マイコンも同じ値を返信） |

### Executor（#16）

`SingleThreadedExecutor` 相当の API に対応した。ROS 2 の書き方と同じ。

```cpp
rclcpp::executors::SingleThreadedExecutor executor;
executor.add_node(node);
executor.spin();
```

| API | 動作 |
|---|---|
| `add_node(node)` / `remove_node(node)` | ノードを登録する、外す（同じノードを 2 回登録しても 1 回だけ）。複数のノードを登録できる |
| `spin()` | `rclcpp::shutdown()` か `cancel()` までの間、Subscription、Service、タイマのコールバックを実行し続ける |
| `spin_some()` | 溜まっているコールバックを実行して、待たずに戻る |
| `spin_once(timeout)` | 受信かタイマの期限を、最長 `timeout` だけ待って、実行して戻る。省略（負）なら、仕事が来るまで待つ。`0` なら待たずに 1 回実行する |
| `cancel()` | `spin` / `spin_once` を止める。コールバックの中や、別のスレッドから呼べる |

- コールバックはすべて、`spin` を呼んだ 1 つのスレッドで、順に実行する。コールバックの中で時間のかかる処理をすると、ほかのコールバックが待たされる
- 従来の `rclcpp::spin(node)` / `rclcpp::spin_some(node)` は、そのまま使える（`spin(node)` は、`SingleThreadedExecutor` と同じ動作）
- 複数のスレッドで動かす方法は、次の「MultiThreadedExecutor と CallbackGroup」を参照
- 未対応: `spin_all`（`spin_until_future_complete` は「Service Client」の節を参照）。ノード名は `CONFIG_MROS_Z_NODE_NAME` で 1 つに固定のため、複数ノードを使っても、ROS 2 のグラフには 1 つのノードとして見える
- サンプル: `workspace/executor`（タイマで `/chatter` に publish し、`/reply` を受信する）

```bash
west build -b nucleo_h743zi mros-z/workspace/executor -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

```bash
ros2 topic echo /chatter std_msgs/msg/String                        # 1 秒ごとに Hello from executor: N
ros2 topic pub /reply std_msgs/msg/String "{data: hello}"           # コンソールに I heard: 'hello'
```

実機での確認（2026-12-07、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）:

| 項目 | 結果 |
|---|---|
| タイマ + publish | orin の `ros2 topic echo /chatter` で、`Hello from executor: 0` から 15 以降まで、欠落なく順に受信 |
| Subscription | orin の `ros2 topic pub -r 1 /reply ...` を、マイコンが `I heard: 'hello'` として受信 |
| 同時動作 | タイマの `Publishing: ...` と `I heard: ...` が、1 つの `spin` の中で交互に実行された |

### MultiThreadedExecutor と CallbackGroup

待ち時間のあるコールバックの間も、ほかのコールバックを動かせる。書き方は ROS 2 と同じ。

```cpp
auto group = node->create_callback_group(rclcpp::CallbackGroupType::MutuallyExclusive);
auto timer = node->create_wall_timer(2s, slow_callback, group);

rclcpp::SubscriptionOptions options;
options.callback_group = node->create_callback_group(rclcpp::CallbackGroupType::Reentrant);
auto sub = node->create_subscription<std_msgs::msg::String>("work", 10, on_work, options);

rclcpp::executors::MultiThreadedExecutor executor;   // 2 番目の引数でスレッドの数を指定できる
executor.add_node(node);
executor.spin();
```

| 項目 | 内容 |
|---|---|
| 設定 | `prj.conf` に `CONFIG_MROS_Z_THREADS=y`。なければコンパイルエラーになる |
| スレッドの数 | `spin` を呼んだスレッド + 最大 `CONFIG_MROS_Z_MAX_THREADS` 本（1〜7）。省略（0）なら、その最大の数 |
| `MutuallyExclusive` | 同じグループのコールバックは、同時に 1 つだけ実行する。グループを指定しないものは、ノードの既定のグループ（これ）に入る |
| `Reentrant` | 同じグループの中でも、同時に実行する |
| グループを指定できるもの | `create_subscription`（`SubscriptionOptions`）、`create_wall_timer`、`create_service`、`create_client` |

- **スレッドは時分割しない。** 切り替わるのは、コールバックが `sleep_for`、`future` の待ち、センサの応答待ちなどで待つときだけ。待たずに計算し続けるコールバックの間は、ほかのコールバックは進まない（ツールチェーンの libstdc++ がスレッドに対応しておらず、`shared_ptr` の参照カウントを守れないため、`CONFIG_TIMESLICING=n` で同じ優先度にしている）
- 違うグループのコールバックが同じ変数を使うときに、途中で待つ処理をはさむなら、`k_mutex` などで守る
- `publish` は、複数のスレッドから呼べる。`create_*` は、`spin` を始める前に、1 つのスレッドから呼ぶ
- サンプル: `workspace/multi_threaded_executor`（`-DSINGLE_THREADED=ON` で、同じ処理を `SingleThreadedExecutor` で動かして比べられる）。orin 側の確認は `host/check_executor.py`

実機での確認（2026-12-16、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）。100 ms ごとに `/chatter` へ publish しながら、1 秒待つコールバック（2 秒ごとのタイマと、`/work` の受信）を動かした:

| Executor | `/chatter` の受信（10 秒あたり） | 受信間隔の最大 | 同時に動いた `/work` の処理 | `/work` から `/done` まで | 欠落 |
|---|---|---|---|---|---|
| Multi（4 スレッド、約 110 秒） | 100〜101 | 100 ms | 2 | 最大 1.00 秒 | 0 |
| Single | 15 | 3,063 ms | 1 | 最大 2.73 秒 | 0 |

この変更のあと、既存のサンプル 23 本（`tools/hw_test.sh`、相手役は orin）と `parameter_cpp`（`ros2 param` の list / get / set / dump / describe）も、実機で合格した。

## QoS の指定

Topic の QoS を、ROS 2 と同じ書き方で指定できる。

```cpp
node->create_publisher<std_msgs::msg::String>("chatter", 10);                              // reliable、volatile、keep last 10
node->create_publisher<std_msgs::msg::String>("sensor", rclcpp::SensorDataQoS());          // best_effort、keep last 5
node->create_publisher<std_msgs::msg::String>("map", rclcpp::QoS(1).transient_local());    // 後から参加した相手にも、最後の 1 つを渡す
node->create_subscription<std_msgs::msg::String>("config", rclcpp::QoS(1).transient_local(), callback);
```

| 設定 | 動作 |
|---|---|
| `reliable()`（既定） | 送信が混んでいるときは、`publish` が待つ |
| `best_effort()` | 送信が混んでいるときは、待たずに捨てる |
| `durability_volatile()`（既定） | 参加したあとのメッセージだけが届く |
| `transient_local()` | Publisher は最後の depth 個を残し、後から参加した購読者に渡す。Subscription は、先に publish されていたものも受け取る |
| `KeepLast(n)` / 数だけの指定 | 受信キューの深さ（超えたら古いものから捨てる）と、`transient_local` で残す数 |
| `KeepAll()` | `CONFIG_MROS_Z_KEEP_ALL_DEPTH`（既定 64）までの `KeepLast` と同じ動作。上限は、ヒープを守るため |

- `transient_local` を使うときは、`prj.conf` に `CONFIG_MROS_Z_TRANSIENT_LOCAL=y` を書く。なければ `create_publisher` / `create_subscription` がログを出して `nullptr` を返す
- `deadline`、`lifespan`、`liveliness` の指定は用意していない（使うとコンパイルエラー）
- 設定は ROS 2 のグラフに出る（`ros2 topic info -v`）。rmw_zenoh は、QoS の組み合わせが違っても接続を止めない
- C の API では、`mros_z_create_publisher_qos` / `mros_z_create_subscription_qos` に `mros_z_qos_t` を渡す
- Service と Action の QoS は固定のまま
- サンプル: `workspace/qos`。orin 側の確認は `host/check_qos.py`（ボードに書き込む前に始める）

実機での確認（2026-12-16、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）。`check_qos.py` を 3 周行い、3 周とも全部合格:

| 項目 | 結果 |
|---|---|
| グラフ | `/latched`（reliable、transient_local、3）、`/sensor`（best_effort、volatile、5）、`/config`（reliable、transient_local、1）が、設定どおりに見えた |
| 後から参加した購読者（ボードが 5 つ publish したあと） | `transient_local` の depth 3 で最後の 3 つ、depth 1 で最後の 1 つ。`volatile` では 0 |
| ボードが後から参加 | 先に 2 つ publish された `/config` の、最後の 1 つだけを受信。あとから現れた Publisher のものも受信 |
| `best_effort` の 100 ms 周期 | 10 秒で 101 通、欠落 0 |

> **zenoh-pico 1.10.2 のデッドロックの回避:** `transient_local` の Subscription を作るときに、ボードが止まることがあった。`ze_declare_advanced_subscriber` の `subscriber_detection` と、受信スレッドの問い合わせの終了処理が、2 つの mutex を逆の順に取るため（バックトレースで確認）。mros-z では `subscriber_detection` を使わないことで避けている。相手のいない状態でのリセットのくり返しで、避ける前は 4 回の試験とも 2 回以内に止まり、避けたあとは 40 回とも止まらなかった。

## Parameter（#18）

> **注意（#26）:** パラメータの `set` のあとに、まれにボードが `abort()` で落ちることがあった（zenoh-pico 1.8.0 のとき）。1.10.2 では再現しなくなったが、原因は未特定。`ros2 param set` を使う用途では、この点に注意すること。詳細は下の「既知の問題（#26）」を参照。

`rclcpp::Node` のパラメータ API と、`ros2 param` から操作できる Parameter Services を実装した。
最初にパラメータ API を使った時点で、`<node>/get_parameters` など 6 つの Service と `/parameter_events` の Publisher を作る（使わなければ、何も作らない）。

```cpp
node->declare_parameter<std::string>("my_parameter", "world");
auto handle = node->add_on_set_parameters_callback(
    [](const std::vector<rclcpp::Parameter> &params) {
        rcl_interfaces::msg::SetParametersResult r;
        r.successful = true;   // false を返すと、変更を拒否できる
        return r;
    });
std::string v = node->get_parameter("my_parameter").as_string();
```

- 型: bool / int / double / string と、それぞれの配列、byte 配列
- 範囲（integer_range / floating_point_range）と read_only の検査、`set_parameters_atomically`
- `rcl_interfaces` の msg / srv は `msgs/`、`srvs/` に同梱し、`tools/mros_z_gen.py` で生成
- Kconfig の既定値を、`MROS_Z_MAX_SERVICES` 10、`MROS_Z_MAX_PUBLISHERS` 6 に引き上げた（Parameter が Service 6 つと Publisher 1 つを使う）
- 未対応: 動的型付け（`allow_undeclared_parameters`）、`use_sim_time` などの予約パラメータ、`/parameter_events` の購読

サンプル `workspace/parameter_cpp` の確認（orin 側）:

```sh
ros2 param list /mros_z_node
ros2 param get /mros_z_node my_parameter
ros2 param set /mros_z_node my_parameter ROS
ros2 param describe /mros_z_node count
ros2 topic echo /parameter_events
```

#### 動作確認の結果（Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）

| 確認 | 結果 |
|---|---|
| `ros2 param list /mros_z_node` | `count`、`enabled`、`gain`、`my_parameter` が出る |
| `ros2 param get /mros_z_node my_parameter` | `String value is: world` |
| `ros2 param set /mros_z_node my_parameter ROS` | `Set parameter successful`。ボードの表示が `Hello ROS!` に変わる |
| `ros2 param set /mros_z_node count 50` | 成功。表示が `count=50` に変わる |
| `ros2 param set /mros_z_node count 200`（範囲 0〜100） | 失敗: `Parameter count doesn't comply with integer range.` |
| `ros2 param set /mros_z_node count hello`（型違い） | 失敗: `Wrong parameter type, parameter {count} is of type {integer}, setting it to type {string} is not allowed.` |
| `ros2 param describe /mros_z_node count` | 型、説明（`0 to 100`）、範囲（最小 0、最大 100、ステップ 1）が出る |
| `set` を繰り返す（30 回、300 回） | 成功する `set` は、すべて反映された（ハンドラ入りのビルド） |
| `ros2 param dump /mros_z_node` | 4 つのパラメータの値が出る。`set` したあとは、変更後の値が出る（2026-12-16） |
| `ros2 param set /mros_z_node enabled false` / `true`（bool） | 成功。`get` に反映される（2026-12-16） |
| `ros2 param set /mros_z_node gain 1.25`、`gain -- -0.1`（double） | 成功。`get` に反映される（2026-12-16） |
| 範囲外の `set` を 22 回連続 | すべて拒否された。ボードは動き続けた |

`/parameter_events` に `/mros_z_node` からの通知が出ることは、2026-12-16 に確認した（`ros2 topic echo` で、`set` 50 回分の通知を受信）。

#### 既知の問題（#26）

zenoh-pico 1.8.0 を使っていたとき、パラメータの `set` のあとに、**まれにボードが `abort()` で落ちる**ことがあった。1.10.2 に移行してからの試験では**再現しなくなったが、原因は未特定**。直ったとは確認できていない。

1.8.0 のとき（2026-12-07、12-08）に分かったこと:

- `set` のコールバック（`[INFO] [rclcpp]: set ...`）の直後に `abort()` が出る。落ちるのは main スレッド。
- 実機で約 6 回確認した。いずれも、致命的エラーのハンドラ（`k_sys_fatal_error_handler`）を入れていないビルドで、起動後の最初の数回の `set` で落ちた。
- ハンドラ入りのビルドでは、成功する `set` を約 400 回繰り返しても落ちなかった。ただし、ハンドラが落ちる原因を防ぐ理由は分かっていない（タイミング依存の可能性もある）。
- 別の回に、`abort()` なしで出力が止まった。`picocom` を開くとボードがリセットされるので、再起動しただけの可能性もある。
- スタック不足ではない（main スレッドで約 12.8 KB / 16 KB が余っている）。ホストテストの AddressSanitizer / UBSan / valgrind でも問題は出ない。

- 12-08 に、過去に落ちたコミット（a8fae19、ハンドラなし、1.8.0）で `set` を約 100 回試したときは、落ちなかった。1.8.0 でも、いつも再現するわけではない。

1.10.2 での再現試験（2026-12-16、Nucleo-H743ZI2 と orin、ハンドラなしのビルド）: **16 周、成功した `set` 160 回で、`abort()` も出力の停止も 0 回**。1 周は「書き込み → 起動 → `ros2 param set /mros_z_node my_parameter ROS` が 10 回成功するまで繰り返す」。

| 最初の `set` を送り始める時点 | `/parameter_events` の受信 | 周 | 成功した `set` | `abort()` |
|---|---|---|---|---|
| 書き込みの直後 | なし | 6 | 60 | 0 |
| 書き込みの直後 | あり（`ros2 topic echo`） | 5 | 50 | 0 |
| 起動から 25 秒後 | なし | 3 | 30 | 0 |
| 起動から 60 秒後 | なし | 2 | 20 | 0 |

このほか、ハンドラ入りのビルドで、1 回の起動の中で `ros2 param dump`（過去に出力が止まった回の操作）を 2 回、`enabled` と `gain` の成功する `set` を合わせて 5 回試した（2026-12-16）。`abort()` も出力の停止もなかった。

まだ試していない条件（1.10.2）:

- `set` を長時間くり返す連続運転（1 回の起動で送った `set` は 10 回まで）
- 起動から数回 `set` を通し、時間をおいてからの `set`（過去に 1 回、`set` を 6 回通したあと、63 秒の時点で落ちた）
- `my_parameter` 以外の `set` と、`ros2 param dump` のくり返し
- 範囲外の `set`

調べるための道具として、`workspace/parameter_cpp` に次を入れてある。

- 致命的エラー時に、スタック上のコードのアドレスを表示する（`arm-zephyr-eabi-addr2line -e build/zephyr/zephyr.elf -f -C <アドレス>` で関数名になる）。
- 10 秒ごとに、全スレッドのスタックの余りを `[stack] ...` として表示する（`CONFIG_THREAD_STACK_INFO`、`CONFIG_INIT_STACKS`）。
- `-DABORT_TRACE=ON` でビルドすると、同様のハンドラを別ファイル（`src/abort_trace.c`）から入れる。

##### 落ちた状態を、リセットせずにデバッガから読む

`west debug` と `west attach` は、ボードをリセットするなどして、落ちた状態を失う。落ちたら、`picocom` を開き直したり書き込んだりせずに、次を実行する。`ELF` は、**書き込んだものと同じ ELF** にする。

```bash
ELF=$HOME/mros-z_ws/build/zephyr/zephyr.elf
SDK=$HOME/zephyr-sdk-1.0.1
OCD=$SDK/hosttools/sysroots/x86_64-pokysdk-linux/usr
$SDK/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gdb $ELF -batch \
  -ex "target extended-remote | $OCD/bin/openocd -s $OCD/share/openocd/scripts -f board/st_nucleo_h743zi.cfg -c 'reset_config none' -c 'gdb_port pipe; log_output /tmp/ocd.log'" \
  -ex "monitor halt" -ex "info registers" \
  -ex "p _kernel.cpus[0].current == &z_main_thread" \
  -ex "x/120xw \$psp" \
  -ex "x/120xw z_main_thread.callee_saved.psp" \
  -ex "monitor resume" -ex "detach"
```

- `p` の結果が 1 なら、main スレッドが動いていたので、`$psp` の方を読む。0 なら、`z_main_thread.callee_saved.psp` の方を読む。
- 出力のうち `0x080.....` の値がコードのアドレスの候補。`$SDK/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-addr2line -e $ELF -f -C -p <アドレス...>` で関数名にする。
- 2026-12-16 に、**動いているボード**で確認した。リセットせずに main のスタックを読めて、再開後もボードは動き続けた。`abort()` で落ちた状態のボードでは、まだ試していない。

## Service Client

**状態: Nucleo-H743ZI2 の実機で確認済み（2026-12-08）。**

ROS 2 の Service を、マイコンから呼び出す。ROS 2 チュートリアルの `add_two_ints_client` と同じ書き方。Action Client（#29）の土台でもある。

```cpp
auto client = node->create_client<example_interfaces::srv::AddTwoInts>("add_two_ints");
while (!client->wait_for_service(1s)) { /* 待つ */ }
auto result = client->async_send_request(request);
if (rclcpp::spin_until_future_complete(node, result, 5s) == rclcpp::FutureReturnCode::SUCCESS) {
    // result.get()->sum
}
```

- C API: `mros_z_create_client_raw`、`mros_z_client_call_raw`、`mros_z_client_server_is_ready`（`mros_z.h`）
- `async_send_request(request, callback)` の形も使える。コールバックは `spin` の中で呼ぶ
- Client の個数の上限は `CONFIG_MROS_Z_MAX_CLIENTS`（既定 4）、結果待ちの呼び出しの上限は `CONFIG_MROS_Z_MAX_PENDING_CALLS`（既定 4）

制限:

- 戻り値の future は `std::future` ではない。`get()` は待たないので、`spin_until_future_complete` の後か、コールバックの中で使う
- Response がないまま終わった呼び出し（Server がいない、10 秒の時間切れ）は、`failed()` が true になり、`spin_until_future_complete` は `TIMEOUT` を返す。コールバックは呼ばない
- `spin_until_future_complete` は、コールバックの中から呼ばない
- Client と future は、spin のスレッドから使う
- 公式の `examples_rclcpp_minimal_client` の無修正ビルドは未対応

確認の手順（`workspace/client_add_two_ints` は、1 秒ごとに呼び出して、結果を表示する）:

```bash
# ビルドと書き込み
west build -p always -b nucleo_h743zi mros-z/workspace/client_add_two_ints -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd

# ROS 2 側（rmw_zenohd を起動した状態で）
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 run demo_nodes_cpp add_two_ints_server
```

| 試験 | 合格の目安 |
|---|---|
| Server を起動する前 | マイコンに `service not available, waiting again...` が出続ける |
| 正常系 | orin に `Incoming request`、マイコンに `2 + 3 = 5` が出る |
| 繰り返し（100 回以上） | `call failed` が出ず、停止しない |
| Server を止めて、また起動する | 待ちに戻り、起動すると呼び出しが再開する |

実機での確認結果（2026-12-08、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp、`demo_nodes_cpp add_two_ints_server`）:

| 項目 | 結果 |
|---|---|
| Server を起動する前 | `service not available, waiting again...`（4 分以上続けても停止しない） |
| 繰り返し | 573 回の呼び出しがすべて成功（失敗 0 回、診断版で測定） |
| Server の停止と再起動（7 回以上） | 停止を検出し、起動すると呼び出しが再開 |
| zenoh 用ヒープの使用量（診断版で測定） | 呼び出し中は一定。再起動をはさんで約 9.3〜10.1 KB の範囲で、増え続けない |

実機で見つけて直した不具合: はじめは、Server の有無を毎回 `z_liveliness_get` で問い合わせていた。Server がいるときは 1 回ごとに zenoh 用ヒープが 408 バイト増え、約 300 回の呼び出しで使い切って `abort()` した。今は、Client を作るときに `z_liveliness_declare_subscriber` を 1 回登録して、Server の出入りを通知で受け取る。**このリポジトリの zenoh-pico では、`z_liveliness_get` を繰り返し呼ばないこと。**

## Action Server（#17）

**状態: Goal → Feedback → Result と Cancel を、Nucleo-H743ZI2 の実機で確認済み（2026-12-08）。**

`example_interfaces/action/Fibonacci` の Action Server に対応する（Goal → Feedback → Result、Cancel）。使い方は `include/rclcpp_action/rclcpp_action.hpp` と `workspace/action_fibonacci` を参照。

制限:

- Cancel の時刻指定は、マイコンの起動からの経過時間と比べるため、ROS 2 側の時刻を指定すると実行中の Goal すべてが対象になる
- Action Client は「Action Client（#29）」の節を参照
- ROS 2 公式の `minimal_action_server` の無修正ビルドは「公式の Action Server を無修正でビルドする（#30）」の節を参照
- `ServerGoalHandle` は、spin のスレッドから使う
- `status` の QoS は TRANSIENT_LOCAL ではない

確認の手順:

```bash
# 型ハッシュの照合（ROS 2 の PC で。全部 OK になること）
python3 tools/mros_z_gen.py --verify-ros /opt/ros/jazzy/share

# ビルドと書き込み
west build -p always -b nucleo_h743zi mros-z/workspace/action_fibonacci -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd

# ROS 2 側
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 action list -t
ros2 action info /fibonacci
ros2 action send_goal /fibonacci example_interfaces/action/Fibonacci "{order: 5}" --feedback
```

| 試験 | 合格の目安 |
|---|---|
| 発見 | `ros2 action info /fibonacci` に Action server が 1 つ出る |
| 正常系 | Feedback が順に届き、結果が `[0, 1, 1, 2, 3, 5]`、`SUCCEEDED` |
| 長い Goal（`order: 30`） | 10 秒を超えても Result が返る |
| 実行中に 2 個目の Goal | 拒否され、1 個目は続く |
| 繰り返し（100 回以上） | `abort()` や停止がなく、Request の枠が枯れない（#26 も参照） |

実機での確認結果（2026-12-08、Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）:

| 項目 | 結果 |
|---|---|
| 型ハッシュ（`--verify-ros`、25 件） | すべて一致 |
| 発見 | `ros2 action info /fibonacci` に `/mros_z_node` が Action server として表示された |
| 正常系（`order: 5`） | Feedback 4 回、結果 `[0, 1, 1, 2, 3, 5]`、`SUCCEEDED` |
| 長い Goal（`order: 30`） | Feedback 29 回、約 30 秒後に結果（最後の値 832040）を受信、`SUCCEEDED` |
| 実行中に 2 個目の Goal | 2 個目は `Goal was rejected.`、1 個目はマイコン側で完了 |
| 繰り返し（`order: 2` を 100 回） | 100 回すべて `SUCCEEDED` |
| Cancel（`cancel_goal` のサービス呼び出し、`order: 30`） | `return_code=0`、`goals_canceling` に実行中の Goal の ID が 1 件。途中までの結果（最後の値 89）と `CANCELED` |
| Cancel の後の Goal（`order: 5`） | `SUCCEEDED` |
| Cancel（`ros2 action send_goal` の実行中に Ctrl+C、`order: 30`） | マイコン側は `cancel accepted` → `goal canceled`。orin 側のコマンドは例外で終了した（下の注） |

注: Ctrl+C の試験では、orin に `Canceling goal...` の後、zenoh の警告（`unknown Query`）と `Executor is already spinning` が出て、`Goal canceled.` は表示されなかった。`ros2action` の `send_goal.py` は、結果待ちの `spin_until_future_complete` の途中でシグナルハンドラからもう一度同じ関数を呼ぶため、これが原因と考えられる（公式の Action Server との比較はしていない）。

Cancel の確認の手順:

```bash
# 端末 1
ros2 action send_goal /fibonacci example_interfaces/action/Fibonacci "{order: 30}" --feedback
# 端末 2（端末 1 の実行中に）
ros2 service call /fibonacci/_action/cancel_goal action_msgs/srv/CancelGoal "{}"
```

合格の目安: 端末 2 は `return_code=0` と `goals_canceling` に 1 件、端末 1 は途中までの結果と `CANCELED`。

- 未解決: 書き込み後の最初の `send_goal` で、受理の応答が返らないことが 1 回あった。原因は未特定（その時のマイコンのログはない）。その後の試験では再発していない

## Action Client（#29）

ROS 2 の Action Server を、マイコンから呼び出す（send_goal、feedback、get_result、cancel_goal）。書き方は ROS 2 チュートリアルの Action Client に合わせた。使い方は `include/rclcpp_action/client.hpp` と `workspace/action_client_fibonacci` を参照。

**状態: 実機（Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）で確認済み（2026-12-08）。**

- 1 つの Action Client は、Service Client を 3 つ、Subscription を 2 つ使う（`CONFIG_MROS_Z_MAX_CLIENTS` と `CONFIG_MROS_Z_MAX_SUBSCRIPTIONS` の既定は 4 なので、2 つ以上作るときは増やす）
- 結果待ちの Goal は `CONFIG_MROS_Z_MAX_PENDING_CALLS`（既定 4）の枠を 1 つ使い続ける
- `get_result` の時間切れは約 49 日（実質、無期限）。`send_goal` と `cancel_goal` は zenoh の既定の 10 秒
- ROS 2 との違い: future は `std::future` ではない。`send_goal` と `cancel_goal` に返事がないときは `failed()` が true になり、コールバックは呼ばない

### 実機での確認手順

```bash
# ビルドと書き込み（ビルド用 PC）
west build -b nucleo_h743zi -p always mros-z/workspace/action_client_fibonacci -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/192.168.0.11:7447\"
west flash -r openocd

# ROS 2 側（rmw_zenohd を起動した状態で）
sudo apt install ros-jazzy-examples-rclcpp-minimal-action-server
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 run examples_rclcpp_minimal_action_server action_server_member_functions
```

| 確認 | 期待する結果 |
|---|---|
| 最後まで実行（約 14 秒） | `result: code 4, 16 terms` |
| 約 3 秒後に Cancel | `cancel accepted` の後に `result: code 5` |
| 繰り返し | `failed 0` のまま `passed` が増える |
| Server を止めて、起動し直す | 待ちに戻り、再開後に `passed` が増える（実行中に止めた回は `failed` になる） |

### 動作確認の結果（2026-12-08）

相手は公式の `action_server_member_functions`。

| 確認 | 結果 |
|---|---|
| 最後まで実行（`order: 15`、約 14 秒） | OK。feedback 14 回の後、`code 4`、16 項 |
| 約 3 秒後に Cancel | OK。`cancel accepted` の後、`code 5` |
| 実行中に Server を停止（2 回） | 2 回とも `no response to get_result` が出て、その回は `failed`。Server の待ちに戻った |
| Server の再起動 | OK。次の Goal から再開した |
| 長時間の繰り返し | OK。334 回連続で `failed 0`、再起動なし |

注: Server を Ctrl+C で止めると、orin 側に `std::runtime_error` が出た。公式サンプルが実行用のスレッドを残したまま終了するためと考えられる。

未確認（#29 のコメントを参照）: 時間切れを既定の 10 秒のままにした場合の失敗、何分もかかる Goal。

## 公式の Action Server を無修正でビルドする（#30）

ROS 2 公式の `minimal_action_server`（ros2/examples の jazzy）を、ソースを変えずにビルドする。

| サンプル | 公式のソース |
|---|---|
| `workspace/ros2_action_server` | `member_functions.cpp` |
| `workspace/ros2_action_server_not_composable` | `not_composable.cpp` |

**状態: 2つのサンプルとも、実機（NUCLEO-H743ZI2）で確認済み。**

- Zephyr SDK のツールチェーンには `std::thread` がないので、固定のワーカースレッドで用意した（`CONFIG_MROS_Z_THREADS=y`。`CONFIG_TIMESLICING=n` が必要）
- 同時に実行できる Goal は `CONFIG_MROS_Z_MAX_THREADS`（既定 2）個まで。超えた分は受理されるが、空くまで始まらない
- このツールチェーンの `std::shared_ptr` は参照カウントがスレッド安全ではないため、スレッドは spin と同じ優先度で、時分割しない。`sleep` などで待たない処理をスレッドで行うと、spin が止まる
- ノード名は `CONFIG_MROS_Z_NODE_NAME` に置き換わる（起動時に警告が出る）

### 実機での確認手順

```bash
# 公式サンプルを取得する（取得済みなら不要。ビルド用 PC）
git clone -b jazzy https://github.com/ros2/examples ~/ros2_examples

west build -b nucleo_h743zi -p always mros-z/workspace/ros2_action_server -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd

# ROS 2 側（rmw_zenohd を起動した状態で。公式の Action Server は止めておく）
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 action send_goal /fibonacci example_interfaces/action/Fibonacci "{order: 10}" --feedback
```

| 確認 | 期待する結果 |
|---|---|
| Goal を送る | feedback が 1 秒ごとに出て、`SUCCEEDED` |
| 実行中に別の端末から `ros2 service call /fibonacci/_action/cancel_goal action_msgs/srv/CancelGoal "{}"` | `CANCELED` |
| 2 つの端末から同時に Goal を送る | 2 つとも feedback が出て、`SUCCEEDED` |
| 続けて 10 回以上送る | 毎回 `SUCCEEDED`（スレッドが使い回される） |

### 同時実行で見つかった publish の取りこぼし（#30）

- 症状: 2つの Goal を同時に実行すると、マイコンに `[WARN] [mros_z]: action publish failed: -5` が出た
- 原因: zenoh-pico の publish は、既定（`Z_CONGESTION_CONTROL_DROP`）では、別のスレッドが送信中だと待たずに捨てる
- 対応: mros-z の publisher を `Z_CONGESTION_CONTROL_BLOCK` にして、送信を待つ。Action だけでなく、全ての publisher が対象
- 注意: ネットワークが詰まると、`publish` は送信できるまで戻らない

### 実機での確認結果（2026-12-08、`ros2_action_server`）

| 確認 | 結果 |
|---|---|
| `order: 10` / `order: 20` | `SUCCEEDED` |
| 実行中の Cancel | `return_code=0`、途中までの数列を返して `CANCELED` |
| 2つの Goal の同時実行（`order: 20` と `15`）を5回 | 全て `SUCCEEDED`。Feedback は 19 件と 14 件で欠けなし（上記の修正後） |
| `order: 5` を連続50回 | 全て `SUCCEEDED`、Feedback の欠けなし |
| 既存の `action_fibonacci`（成功と Cancel） | 変わらず動作 |

- 未解決: 最初の `send_goal` が `Goal accepted` にならず止まることが1回あった（再送で成功）。#17 の確認でも1回あった。書き込み直後に送る再現確認では起きず、原因は分かっていない

### 実機での確認結果（2026-12-08、`ros2_action_server_not_composable`）

| 確認 | 結果 |
|---|---|
| `order: 5` | `SUCCEEDED`、Feedback 4 件 |
| 実行中の Cancel | `return_code=0` → `CANCELED` |
| `order: 9001`（公式サンプルは 9000 超を拒否） | `Goal was rejected.` |
| 2つの Goal の同時実行（`order: 20` と `15`） | 両方 `SUCCEEDED`。Feedback は 19 件と 14 件で欠けなし |
| `order: 5` を連続50回 | 全て `SUCCEEDED`、Feedback の欠けなし |

再テストとして、2つのサンプルの両方で、成功・Cancel・拒否・同時実行・連続50回をまとめて実行し、全て成功した（`WARN` なし。最初の `send_goal` が止まる現象も起きなかった）。
