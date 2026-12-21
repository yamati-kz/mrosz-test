#!/bin/sh
# PC 上（x86-64、g++ -Os）で、rclcpp 互換のヘッダを使うテストのコードのサイズを測る。
# 実機（Cortex-M）の値ではない。ヘッダの変更による増減の目安にする。
#
#   tools/host_size.sh [リポジトリの場所]      # 省略時はこのリポジトリ
#
# 例: 変更前と比べる（git worktree で main を別の場所に出しておく）
#   git worktree add /tmp/mros_z_main main
#   tools/host_size.sh /tmp/mros_z_main; tools/host_size.sh
set -e
ROOT=$(cd "${1:-$(dirname "$0")/..}" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
FLAGS="-std=c++17 -Os -fno-exceptions -fno-rtti -DCONFIG_MROS_Z_MAX_PENDING_REQUESTS=4 -DCONFIG_MROS_Z_PUBLISHER=1 -DCONFIG_MROS_Z_SUBSCRIPTION=1 -DCONFIG_MROS_Z_SERVICE=1 -DCONFIG_MROS_Z_CLIENT=1 -DCONFIG_MROS_Z_NODE_NAME=\"mros_z_node\""
TOTAL=0
printf '%-36s %10s\n' "file" "text"
for t in test_msgs test_service test_executor test_qos test_parameters test_action test_client test_action_client; do
	g++ $FLAGS -I"$ROOT/tests/host/stub" -I"$ROOT/include" -c "$ROOT/tests/host/$t.cpp" -o "$OUT/$t.o"
	TEXT=$(size "$OUT/$t.o" | awk 'NR==2 {print $1}')
	TOTAL=$((TOTAL + TEXT))
	printf '%-36s %10d\n' "$t.cpp" "$TEXT"
done
printf '%-36s %10d\n' "total" "$TOTAL"
