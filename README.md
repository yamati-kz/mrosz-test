# mros-z

Zephyr RTOS と Zenoh（zenoh-pico）向けの軽量ランタイム。ROS 2（rmw_zenoh）のノードと、Zenoh を介して通信する。

> 状態: **Nucleo-H743ZI2 で `std_msgs/msg/String` の publish / subscribe を実機確認済み**（2026-12-05 時点）。

## 当面の対象（#5）

- Topic は `std_msgs/msg/String` のみ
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
├── include/mros_z/      # 公開ヘッダ
├── src/                 # mros-z 本体
└── workspace/           # サンプル（mros2 系と同じ名前の置き場）
    ├── common/          #   サンプル共通（DHCP 待ちなど）
    ├── pub_string/      #   /chatter に String を publish
    └── sub_string/      #   /chatter の String を受信
```

## ビルド手順

前提: Zephyr SDK（Arm 用ツールチェイン）、west、Python venv は導入済みとする。

```bash
# 1. ワークスペースを作る（Zephyr と zenoh-pico が一緒に取得される）
mkdir ~/mros-z_ws && cd ~/mros-z_ws
west init -m https://github.com/mROS-base/mros-z --mr main .
west update
west zephyr-export
pip install -r zephyr/scripts/requirements.txt

# 2. ビルド（ルータの locator は環境に合わせて指定する）
west build -b nucleo_h743zi mros-z/workspace/pub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"

# 3. 書き込み
west flash
```

コンソールは ST-LINK の仮想 COM ポート（115200 8N1）。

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

このリポジトリ（テスト用）から取得する場合は、`west init` の URL を次に置き換える。

```bash
west init -m https://github.com/yamati-kz/mrosz-test --mr main .
```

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

コンソールに `sub_string: received: hello from orin` が表示される。

## 確認結果

- `pub_string`: `ros2 topic echo /chatter` で受信できた
- `sub_string`: `ros2 topic pub` の String を受信できた
- `ros2 topic info -v /chatter` で、`mros_z_node` が Publisher / Subscription として表示された
- `ros2 node list` に `/mros_z_node` が表示された

## トラブル対処

| 症状 | 対処 |
|---|---|
| `Command 'west' not found` | Zephyr の venv を有効にする |
| `STM32_Programmer_CLI not found` | `west flash -r openocd` |
| openocd で `read_memory ... failed` | 表示されても `wrote ... bytes` と起動ログが出れば書き込めている |
| `net_dhcpv4_start` の incompatible pointer type | `net_if.h` を `dhcpv4.h` より先に include する（修正済み） |
| `ros2 topic echo` の Ctrl+C で `rcl_shutdown already called` | 終了時のメッセージで、受信には影響なし |

## 残作業

- [x] Nucleo-H743ZI2 でビルドを通す
- [x] `pub_string` → ROS 2（rmw_zenoh_cpp）の `ros2 topic echo /chatter` で受信
- [x] ROS 2 の `ros2 topic pub /chatter ...` → `sub_string` で受信
- [x] Nucleo-H743ZI2 固有の差異の確認（今回の範囲では、追加の overlay なしで動作）
- [ ] `sub_string` の受信間隔が約 1.010 秒（送信は 1 Hz 指定）。送信周期の実測とマイコンのクロック設定を確認する

## C++ の確認（#13 Issue A）

```bash
west build -b nucleo_h743zi mros-z/workspace/cpp_check -p
west flash -r openocd
```

`cpp_check: OK, count=3` が出れば、`std::string`、`std::shared_ptr`、`std::function`、`std::chrono` が使える。
ビルド後の `west build -t rom_report` と `ram_report` の値を Issue に記録する。

## rclcpp 互換 API（#13 Issue B）

`include/rclcpp/` と `include/std_msgs/msg/string.hpp` に、rclcpp 互換のヘッダを置く（今は Node と Publisher のみ）。
サンプルは `workspace/pub_string_cpp`。

```bash
west build -b nucleo_h743zi mros-z/workspace/pub_string_cpp -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

確認は、`pub_string` と同じ。orin 側で `ros2 topic echo /chatter std_msgs/msg/String` を実行し、`ros2 node list` に `/mros_z_node` が出ること。

制限（以降の Issue で対応）:

- ノード名は `CONFIG_MROS_Z_NODE_NAME` で固定（`Node("xxx")` の名前は無視して警告）
- QoS は無視（深さの指定は受け取るだけ）
- メッセージ型は `std_msgs::msg::String` のみ
- `rclcpp::init` の前に、IPv4 アドレスの取得を済ませておく（サンプルは `net_helper_wait_ipv4`）
