#!/bin/sh
# PC 上のテスト（Zephyr は不要）。g++ と python3 が必要。
set -e
cd "$(dirname "$0")/../.."
FLAGS="-std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -DCONFIG_MROS_Z_MAX_PENDING_REQUESTS=4 -DCONFIG_MROS_Z_PUBLISHER=1 -DCONFIG_MROS_Z_SUBSCRIPTION=1 -DCONFIG_MROS_Z_SERVICE=1 -DCONFIG_MROS_Z_CLIENT=1"

# 1. rclcpp 互換 API と、同梱のメッセージ型
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_msgs.cpp -o /tmp/test_msgs
/tmp/test_msgs
python3 tools/mros_z_gen.py --check && echo "GEN_UP_TO_DATE"

# 1b. Service Server（#11）: 型ハッシュ、CDR、受信 -> spin -> 返信
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_service.cpp -o /tmp/test_service

# 1c. Executor（#16）: SingleThreadedExecutor の spin / spin_some / spin_once / cancel
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_executor.cpp -o /tmp/test_executor

# 1c'. MultiThreadedExecutor と CallbackGroup: 本物のスレッドで、同時に動く数とタイミングを確かめる
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' -DCONFIG_MROS_Z_THREADS=1 -DCONFIG_MROS_Z_MAX_THREADS=2 \
    -pthread -Itests/host/stub_mt -Itests/host/stub -Iinclude \
    tests/host/test_multi_threaded_executor.cpp -o /tmp/test_multi_threaded_executor
/tmp/test_multi_threaded_executor

# 1c''. QoS: 設定が C の API まで届くこと、受信キューの深さ
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_qos.cpp -o /tmp/test_qos
/tmp/test_qos

# 1d. パラメータ（#18）: API と、Parameter Services（ros2 param の相手）
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_parameters.cpp -o /tmp/test_parameters
/tmp/test_parameters
/tmp/test_executor
/tmp/test_service

# 1d. Action Server（#17）: send_goal / get_result の保留 / feedback / status
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_action.cpp -o /tmp/test_action
/tmp/test_action

# 1e. Service Client: wait_for_service / 送信 / future / コールバック
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_client.cpp -o /tmp/test_client
/tmp/test_client

# 1f. Action Client（#29）: send_goal / feedback / get_result / cancel_goal
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_action_client.cpp -o /tmp/test_action_client
/tmp/test_action_client

# 1g. 切断の試験の道具（tools/link_cut_test.py）の判定
python3 -B tests/host/test_link_cut.py

# 2. 任意の .msg からの生成（#10）: テスト用の .msg（tests/host/msgs/）を別の場所へ生成して試す
GEN=/tmp/mros_z_gen_test
rm -rf "$GEN"
python3 tools/mros_z_gen.py --msgs-dir tests/host/msgs \
    --only mrosz_test_msgs/msg/Primitives mrosz_test_msgs/msg/Arrays \
    mrosz_test_msgs/msg/Wide example_interfaces/msg/WString --out "$GEN" > /dev/null
g++ $FLAGS -I"$GEN" -Iinclude tests/host/test_any_msgs.cpp -o /tmp/test_any_msgs
/tmp/test_any_msgs

# 2b. 任意の .srv からの生成（#11）: 入れ子の型を持つ Service
python3 tools/mros_z_gen.py --msgs-dir tests/host/msgs \
    --only mrosz_test_msgs/srv/Echo --out "$GEN" > /dev/null
g++ $FLAGS -I"$GEN" -Iinclude tests/host/test_any_srv.cpp -o /tmp/test_any_srv
/tmp/test_any_srv

# 3. 対応していない記法は、黙って通さず、エラーで止める
BAD=$(mktemp -d)
mkdir -p "$BAD/bad/msg"
echo "wchar w" > "$BAD/bad/msg/W.msg"
if python3 tools/mros_z_gen.py --msgs-dir "$BAD" --only bad/msg/W --out "$BAD/out" > /dev/null 2>&1; then
    echo "wchar がエラーになりませんでした"
    rm -rf "$BAD"
    exit 1
fi
rm -rf "$BAD"
echo "UNSUPPORTED_REJECTED"

# 4. '---' のない .srv は、エラーで止める（#11）
BAD=$(mktemp -d)
mkdir -p "$BAD/bad/srv"
echo "int32 a" > "$BAD/bad/srv/NoSep.srv"
if python3 tools/mros_z_gen.py --msgs-dir "$BAD" --only bad/srv/NoSep --out "$BAD/out" > /dev/null 2>&1; then
    echo "'---' のない .srv がエラーになりませんでした"
    rm -rf "$BAD"
    exit 1
fi
rm -rf "$BAD"
echo "BAD_SRV_REJECTED"
