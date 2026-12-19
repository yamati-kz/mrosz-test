# Executor

[← README に戻る](../README.md)

## Executor（#16）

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
- 未対応: `spin_all`（`spin_until_future_complete` は [service.md](service.md) の「Service Client」を参照）。ノード名は `CONFIG_MROS_Z_NODE_NAME` で 1 つに固定のため、複数ノードを使っても、ROS 2 のグラフには 1 つのノードとして見える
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

## MultiThreadedExecutor と CallbackGroup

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

