# メッセージ型の追加と動作確認

[← README に戻る](../README.md)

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

型を足すには、`interfaces/msgs/<パッケージ>/msg/<型名>.msg` を置いて、ヘッダを生成する。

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
- 生成した `include/<パッケージ>/msg/*.hpp` は、リポジトリに入れて使う（`tools/mros_z_gen.py --check` の対象は、`interfaces/msgs/` の型だけ）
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

