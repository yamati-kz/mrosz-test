# Service（Server / Client）

[← README に戻る](../README.md)

## Service Server（#11）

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
- `.srv` からの生成: `interfaces/srvs/<パッケージ>/srv/<型名>.srv` を置いて `python3 tools/mros_z_gen.py` を実行すると、`include/<パッケージ>/srv/<snake_case>.hpp` ができる。`--only example_interfaces/srv/AddTwoInts --msgs-dir <DIR>` のように、`.msg` と同じ使い方で、任意の場所の `.srv` も生成できる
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

