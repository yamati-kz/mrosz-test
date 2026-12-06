#!/bin/sh
# PC 上のテスト（Zephyr は不要）。g++ が必要。
set -e
cd "$(dirname "$0")/../.."
g++ -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -DCONFIG_MROS_Z_NODE_NAME='"mros_z_node"' \
    -Itests/host/stub -Iinclude tests/host/test_msgs.cpp -o /tmp/test_msgs
/tmp/test_msgs
python3 tools/mros_z_gen.py --check && echo "GEN_UP_TO_DATE"
