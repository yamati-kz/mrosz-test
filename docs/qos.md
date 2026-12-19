# QoS の指定

[← README に戻る](../README.md)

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

