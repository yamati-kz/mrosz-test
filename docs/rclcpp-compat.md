# rclcpp 互換 API（#13）

[← README に戻る](../README.md)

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
- QoS は [qos.md](qos.md) を参照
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

