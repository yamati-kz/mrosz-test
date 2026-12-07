# mros-z

[![CI](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml/badge.svg)](https://github.com/yamati-kz/mrosz-test/actions/workflows/ci.yml)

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

## CI（#8）

GitHub Actions（`.github/workflows/ci.yml`）で、push（`main`）と Pull Request ごとにビルドチェックを行う。実機は使わない。

| ジョブ | 内容 |
|---|---|
| `host-test` | `tests/host/run.sh`（CDR・rclcpp 互換 API のホストテストと、生成ヘッダが最新かの確認） |
| `zephyr-build` | `workspace/` の全サンプル 16 本を `nucleo_h743zi` 向けにビルド（Zephyr 4.4.0 / SDK 1.0.1）。`ros2_talker` / `ros2_listener` は ROS 2 公式サンプル（`ros2/examples` の `jazzy`）を取得して参照する |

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
- [ ] `sub_string` の受信間隔が約 1.010 秒（送信は 1 Hz 指定）。マイコンの時計が約 1% 速いことが原因とみられる（[#20](https://github.com/yamati-kz/mrosz-test/issues/20) で調査）

## rclcpp 互換 API（#13）

方針: rcl は採用せず、rclcpp 互換の独自 API を実装する（micro-ROS は目標にしない）。
最初の合格ラインは、ROS 2 の talker/listener が無修正で H743 上で動くこと。

| Issue | 内容 | 状態 | サンプル |
|---|---|---|---|
| A | C++17 の土台 | 完了（2026-12-06） | `workspace/cpp_check` |
| B | Node と Publisher | 完了（2026-12-06） | `workspace/pub_string_cpp` |
| C | Subscription と spin | 完了（2026-12-06） | `workspace/sub_string_cpp` |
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
west build -b nucleo_h743zi mros-z/workspace/pub_string_cpp -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
```

- 確認: orin（rmw_zenoh_cpp）の `ros2 topic echo /chatter std_msgs/msg/String` で `Hello mros-z (C++): N` を受信
- グラフ: `ros2 node list` に `/mros_z_node`、`ros2 topic info -v /chatter` に Publisher `mros_z_node`（型ハッシュ一致）が表示された
- サイズ: FLASH 219,644 B（10.47%）、RAM 324,476 B（61.89%）
- 確認時の構成: ルータと ROS 2 は orin、ビルドと書き込みは別の Ubuntu PC、Zephyr 4.4.0 / SDK 1.0.1

制限（以降の Issue で対応）:

- ノード名は `CONFIG_MROS_Z_NODE_NAME` で固定（`Node("xxx")` の名前は無視して警告）
- QoS は無視（深さの指定は受け取るだけ。Publisher は RELIABLE / KEEP_LAST 7 の固定値）
- メッセージ型は `std_msgs::msg::String` のみ
- `rclcpp::init` の前に、IPv4 アドレスの取得を済ませておく（サンプルは `net_helper_wait_ipv4`）

### Issue C: Subscription と spin

```bash
west build -b nucleo_h743zi mros-z/workspace/sub_string_cpp -p -- \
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

## メッセージ型の追加（String 以外）

mros2-mbed / mros2-esp32 のサンプルが使う型に対応した。`.msg` から、構造体、CDR の変換、型名、型ハッシュを持つヘッダを生成する。

| パッケージ | 型 | サンプル |
|---|---|---|
| `std_msgs` | `String`、`Bool`、`Int32`、`Float32`、`Float64`、`UInt16`、`UInt32`、`Header` | `pub_float32_cpp`、`sub_uint16_cpp`（`pub_string_cpp` など） |
| `geometry_msgs` | `Vector3`、`Point`、`Quaternion`、`Pose`、`Twist` | `pub_twist_cpp`（`/cmd_vel`）、`sub_pose_cpp`（`/pose`） |
| `sensor_msgs` | `Image`、`Imu` | `pub_image_cpp`（`/image`、mono8 の 32x24）、`pub_imu_cpp` / `sub_imu_cpp`（`/imu`） |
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
| `wstring`、`wchar` | **未対応**。生成時にエラーで止まる（黙って通さない） |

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

固定長配列 `float64[9]` を 3 つ持つ `sensor_msgs/Imu` で確認した（サンプル: `pub_imu_cpp`、`sub_imu_cpp`）。

| 項目 | 結果 |
|---|---|
| 型ハッシュ（`--verify-ros`） | `sensor_msgs/msg/Imu` が ROS 2 Jazzy の値（`RIHS01_7d9a00ff...`）と一致。`ros2 topic info -v /imu` の表示も同じ |
| 送信（`pub_imu_cpp`） | 動作。orin の `ros2 topic echo /imu sensor_msgs/msg/Imu` で、3 つの配列 27 要素（0.0〜0.8、1.0〜1.8、2.0〜2.8）が添字の順に届いた。`frame_id`、`linear_acceleration.z` も一致 |
| 受信（`sub_imu_cpp`） | 動作。orin の `ros2 topic pub -r 1 /imu ...` を、マイコンが 49 回送信に対して 49 回、すべて同じ値で受信した |

- `0.30000000000000004` などの表示は、サンプルが `0.1 * i` を倍精度で計算した結果で、誤差ではない
- 起動済みのルータがあると、`rmw_zenohd` の再起動は `Address already in use` になる（動作には影響しない）

未確認:

- `string<=N`、`T[<=N]`（上限つき配列）を含む型の**型ハッシュ**。これらを使う ROS 2 の型で、`--verify-ros` を実行して確認する。PC 上のテストでは、CDR のバイト列は手計算の期待値と一致している

### 動作確認の結果（Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）

| 項目 | 結果 |
|---|---|
| 型ハッシュ 15 型（`--verify-ros`） | 一致 |
| PC 上のホストテスト（CDR のバイト列、境界、不正な入力） | 合格 |
| `String`（`ros2_talker`、既存サンプルの回帰） | 動作、orin で受信 |
| `Twist` 送信（`pub_twist_cpp`） | 動作、orin の `ros2 topic echo /cmd_vel geometry_msgs/msg/Twist` で、マイコンのログと同じ値を受信 |
| `Pose` 受信（`sub_pose_cpp`） | 動作、orin の `ros2 topic pub /pose` の値（position 1,2,3、orientation 0,0,0,1）を、マイコンが同じ値で受信 |
| `UInt16` 受信（`sub_uint16_cpp`） | 動作、orin の `ros2 topic pub /uint16` の 1234 と 65535 を、マイコンが同じ値で受信（符号なしの 2 バイトを確認） |
| `Float32` 送信（`pub_float32_cpp`） | 動作、orin の `ros2 topic echo /float32` で、0.0 から 0.5 ずつ増える値を受信 |
| `Image` 送信（`pub_image_cpp`） | 動作、orin の `ros2 topic echo /image --no-arr` で、24x32、mono8、step 32、data 768 バイト、`header.stamp` が 1 秒ずつ増えるのを受信 |

- `Twist` で、`double` の 8 バイト境界と、入れ子の構造体（`linear` / `angular`）の CDR 変換が、ROS 2 側と合うことを確認した
- `Pose` で、入れ子の構造体の受信（CDR の読み取り）も、ROS 2 側の送信と合うことを確認した
- `Image` で、入れ子の `Header`、文字列、可変長配列（`uint8[]`）の変換も、ROS 2 側と合うことを確認した。768 バイトでは、zenoh-pico のバッファ調整は不要だった。大きい画像は未確認
- orin の表示 `0.30000000000000004` は、サンプルが `0.1 * 3` を倍精度で計算した結果で、誤差ではない
- ビルド時に、ルータの locator を指定する（既定値は `192.168.11.2`）。書き込みは、openocd を指定する

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/sub_pose_cpp -- -DCONFIG_MROS_Z_LOCATOR=\"tcp/192.168.0.11:7447\"
west flash --runner openocd
```

- 確認の手順（orin 側）

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 topic echo /cmd_vel geometry_msgs/msg/Twist                  # pub_twist_cpp
ros2 topic pub -r 1 /pose geometry_msgs/msg/Pose "{position: {x: 1.0, y: 2.0, z: 3.0}, orientation: {x: 0.0, y: 0.0, z: 0.0, w: 1.0}}"   # sub_pose_cpp
ros2 topic pub -r 1 /uint16 std_msgs/msg/UInt16 "{data: 1234}"    # sub_uint16_cpp
ros2 topic echo /float32 std_msgs/msg/Float32                     # pub_float32_cpp
ros2 topic echo /image sensor_msgs/msg/Image --no-arr             # pub_image_cpp
```

### Service Server（#11）

Service **Server** に対応した（Client は未対応）。ROS 2 の Service は、zenoh の queryable として提供する（rmw_zenoh 互換）。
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
- 制限: QoS は rmw_zenoh の既定値で固定、`rmw_request_id_t` 付きのコールバックには未対応、Client（`create_client`）は未対応

```bash
west build -b nucleo_h743zi mros-z/workspace/service_add_two_ints_cpp -p -- \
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
- 未対応: `MultiThreadedExecutor`、`spin_all`、`spin_until_future_complete`（Client と Future がないため）、`CallbackGroup`。ノード名は `CONFIG_MROS_Z_NODE_NAME` で 1 つに固定のため、複数ノードを使っても、ROS 2 のグラフには 1 つのノードとして見える
- サンプル: `workspace/executor_cpp`（タイマで `/chatter` に publish し、`/reply` を受信する）

```bash
west build -b nucleo_h743zi mros-z/workspace/executor_cpp -p -- \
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

### Parameter（#18）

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
| 範囲外の `set` を 22 回連続 | すべて拒否された。ボードは動き続けた |

未確認: `ros2 param dump`、`ros2 param set` の `enabled`（bool）と `gain`（double）、`/parameter_events` に `/mros_z_node` からの通知が出ること（`ros2 topic echo` には、orin 側のノードの通知だけが見えた）。

#### 既知の問題（#26）

パラメータの `set` のあとに、**まれにボードが `abort()` で落ちる**ことがある。原因は調査中。

- `set` のコールバック（`[INFO] [rclcpp]: set ...`）の直後に `abort()` が出る。落ちるのは main スレッド。
- 実機で約 6 回確認した。いずれも、致命的エラーのハンドラ（`k_sys_fatal_error_handler`）を入れていないビルドで、起動後の最初の数回の `set` で落ちた。
- ハンドラ入りのビルドでは、成功する `set` を約 400 回繰り返しても落ちなかった。ただし、ハンドラが落ちる原因を防ぐ理由は分かっていない（タイミング依存の可能性もある）。
- 別の回に、`abort()` なしで出力が止まった。`picocom` を開くとボードがリセットされるので、再起動しただけの可能性もある。
- スタック不足ではない（main スレッドで約 12.8 KB / 16 KB が余っている）。ホストテストの AddressSanitizer / UBSan / valgrind でも問題は出ない。

調べるための道具として、`workspace/parameter_cpp` に次を入れてある。

- 致命的エラー時に、スタック上のコードのアドレスを表示する（`arm-zephyr-eabi-addr2line -e build/zephyr/zephyr.elf -f -C <アドレス>` で関数名になる）。
- 10 秒ごとに、全スレッドのスタックの余りを `[stack] ...` として表示する（`CONFIG_THREAD_STACK_INFO`、`CONFIG_INIT_STACKS`）。
- `-DABORT_TRACE=ON` でビルドすると、同様のハンドラを別ファイル（`src/abort_trace.c`）から入れる。

落ちた状態を、リセットせずにデバッガから読む手順は、#26 に書いてある。


### 残りの作業

- 確認後に、`feature/msg-types` を `main` に反映する
- 周期が約 1% 速い件は、#20 で扱う
