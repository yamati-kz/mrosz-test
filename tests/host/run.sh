#!/bin/sh
# PC 上のテスト（Zephyr は不要）。g++ と python3 が必要。
set -e
cd "$(dirname "$0")/../.."
FLAGS="-std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra"

# 1. rclcpp 互換 API と、同梱のメッセージ型
g++ $FLAGS -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_msgs.cpp -o /tmp/test_msgs
/tmp/test_msgs
python3 tools/mros_z_gen.py --check && echo "GEN_UP_TO_DATE"

# 2. 任意の .msg からの生成（#10）: テスト用の .msg（tests/host/msgs/）を別の場所へ生成して試す
GEN=/tmp/mros_z_gen_test
rm -rf "$GEN"
python3 tools/mros_z_gen.py --msgs-dir tests/host/msgs \
    --only mrosz_test_msgs/msg/Primitives mrosz_test_msgs/msg/Arrays --out "$GEN" > /dev/null
g++ $FLAGS -I"$GEN" -Iinclude tests/host/test_any_msgs.cpp -o /tmp/test_any_msgs
/tmp/test_any_msgs

# 3. 対応していない記法は、黙って通さず、エラーで止める
BAD=$(mktemp -d)
mkdir -p "$BAD/bad/msg"
echo "wstring w" > "$BAD/bad/msg/W.msg"
if python3 tools/mros_z_gen.py --msgs-dir "$BAD" --only bad/msg/W --out "$BAD/out" > /dev/null 2>&1; then
    echo "wstring がエラーになりませんでした"
    rm -rf "$BAD"
    exit 1
fi
rm -rf "$BAD"
echo "UNSUPPORTED_REJECTED"
