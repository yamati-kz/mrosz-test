# Action（Server / Client、公式サンプルの無修正ビルド）

[← README に戻る](../README.md)

## Action Server（#17）

**状態: Goal → Feedback → Result と Cancel を、Nucleo-H743ZI2 の実機で確認済み（2026-12-08）。**

`example_interfaces/action/Fibonacci` の Action Server に対応する（Goal → Feedback → Result、Cancel）。使い方は `include/rclcpp_action/rclcpp_action.hpp` と `workspace/action_fibonacci` を参照。

制限:

- Cancel の時刻指定は、マイコンの起動からの経過時間と比べるため、ROS 2 側の時刻を指定すると実行中の Goal すべてが対象になる
- Action Client は、下の「Action Client（#29）」の節を参照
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
