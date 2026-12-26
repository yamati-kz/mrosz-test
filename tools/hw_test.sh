#!/usr/bin/env bash
# 実機テストの自動化（Lenovo などのビルド用 PC で実行する）
#   ビルド -> 書き込み (west flash) -> シリアルのログを採取 -> 期待する文字列の有無で合否を判定
#
# 使い方:
#   tools/hw_test.sh <sample> [-e REGEX] [-t SEC] [-l LOCATOR] [-p PORT] [-b BOARD] [-s KEYS [-w REGEX]] [-n]
#     <sample>  workspace/ 以下のサンプル名（例: pub_string）
#     -e REGEX  合格とみなすログの正規表現（既定はサンプルごとの表。無ければ "Publishing|publishing|I heard|subscribed")
#     -t SEC    ログを待つ秒数（既定 30）
#     -l LOC    ルータの locator（既定 tcp/192.168.0.11:7447）
#     -p PORT   シリアルポート（115200 8N1）。既定は、下の表のとおりボードで決まる
#     -b BOARD  Zephyr のボード名（既定 nucleo_h743zi）。書き込み方法とポートの既定値も、これで決まる
#                 nucleo_*           west flash -r openocd、/dev/ttyACM0
#                 esp32s3_devkitc/*  west flash --esp-device PORT、/dev/serial/by-id の CP2102N。ビルドに WIFI_CONF を足す
#                 その他             west の既定の runner、-p の指定が必須（NXP、Renesas など。実機では未確認）
#     -s KEYS   シリアルにキー入力を送る（1 文字ずつ 0.3 秒間隔。例: mturtle_teleop の 'iijjk'）
#     -w REGEX  -s のキーを送る前に、ログに出るのを待つ正規表現（既定 "keymap to move around"）。出てから SEND_DELAY 秒後に送る
#     -n        ビルドと書き込みをしない（ログの採取と判定だけ）
# 環境変数:
#   PEER_CMD  マイコンの相手役（orin 側）を起動するコマンド。例:
#             PEER_CMD='ssh orin ". /opt/ros/jazzy/setup.bash; export RMW_IMPLEMENTATION=rmw_zenoh_cpp; ros2 topic pub -r 1 /to_stm std_msgs/msg/String \"{data: hi}\""'
#             指定すると、書き込み後にバックグラウンドで起動し、終了時に止める。
#   SEND_DELAY   -w の一致から、キーを送るまでの秒数（既定 3。相手役の購読が立ち上がるのを待つ）
#   PEER_EXPECT  相手役の出力（/tmp/hw_test_peer.log）にも、この正規表現の一致を合格の条件として求める
#   PEER_KILL    終了時に、相手役の残りを止めるコマンド（例: PEER_KILL='ssh orin pkill -f sub_long_string_pub_crc'）
#   EXTRA_CMAKE  west build の -- 以降に足す引数（例: EXTRA_CMAKE='-DEXTRA_CXXFLAGS=-DLONG_TEXT_SIZE=1500'）
#                （ESP32-S3 で -DEXTRA_CONF_FILE を足すと、WIFI_CONF の指定が消える。wifi.conf も ; 区切りで並べる）
#   WIFI_CONF    ESP32-S3 の SSID とパスワードのファイル（既定 ~/.config/mros-z/wifi.conf）
#   WS        west のワークスペース（既定 ~/mros-z_ws）  VENV  venv の activate（既定 ~/zephyrproject/.venv/bin/activate）
# 終了コード: 0=合格、1=不合格（ログに期待する文字列が無い）、2=ビルド・書き込み・準備の失敗
set -u

SAMPLE="" EXPECT="" TIMEOUT=30 LOCATOR="tcp/192.168.0.11:7447" PORT="" BOARD=nucleo_h743zi SKIP=0
KEYS="" WAIT_RE="keymap to move around"
WS="${WS:-$HOME/mros-z_ws}"
VENV="${VENV:-$HOME/zephyrproject/.venv/bin/activate}"
WIFI_CONF="${WIFI_CONF:-$HOME/.config/mros-z/wifi.conf}"

while [ $# -gt 0 ]; do
	case "$1" in
	-e) EXPECT="$2"; shift 2 ;;
	-t) TIMEOUT="$2"; shift 2 ;;
	-l) LOCATOR="$2"; shift 2 ;;
	-p) PORT="$2"; shift 2 ;;
	-b) BOARD="$2"; shift 2 ;;
	-n) SKIP=1; shift ;;
	-s) KEYS="$2"; shift 2 ;;
	-w) WAIT_RE="$2"; shift 2 ;;
	-h | --help) sed -n '2,/^set -u/{/^#/p}' "$0"; exit 0 ;;
	-*) echo "不明なオプション: $1" >&2; exit 2 ;;
	*) SAMPLE="$1"; shift ;;
	esac
done
[ -n "$SAMPLE" ] || { echo "サンプル名を指定してください（-h で使い方）" >&2; exit 2; }

# ボードごとの、書き込みの引数、シリアルポートの既定値、ビルドの追加引数
FLASH_ARGS=() BOARD_CMAKE=() PORT_SHARED=0
case "$BOARD" in
nucleo_*)
	PORT="${PORT:-/dev/ttyACM0}"
	FLASH_ARGS=(-r openocd)
	;;
esp32s3_devkitc | esp32s3_devkitc/*)
	if [ -z "$PORT" ]; then
		shopt -s nullglob
		FOUND=(/dev/serial/by-id/*CP2102N*)
		shopt -u nullglob
		[ ${#FOUND[@]} -eq 1 ] ||
			{ echo "CP2102N のシリアルポートが ${#FOUND[@]} 個あります。-p で指定してください（ls /dev/serial/by-id）" >&2; exit 2; }
		PORT="${FOUND[0]}"
	fi
	FLASH_ARGS=(--esp-device "$PORT")
	BOARD_CMAKE=(-DEXTRA_CONF_FILE="$WIFI_CONF")
	PORT_SHARED=1 # 書き込みにも同じシリアルを使う
	[ "$SKIP" -eq 1 ] || [ -r "$WIFI_CONF" ] ||
		{ echo "Wi-Fi の設定がありません: $WIFI_CONF（docs/esp32s3.md）" >&2; exit 2; }
	;;
*)
	# 別のボードのログで判定しないよう、ポートは推測しない
	[ -n "$PORT" ] || { echo "$BOARD のシリアルポートを -p で指定してください（ls /dev/serial/by-id）" >&2; exit 2; }
	;;
esac

# サンプルごとの既定の期待値（単体で動くもの）。相手役が要るサンプルは PEER_CMD と -e を指定する
if [ -z "$EXPECT" ]; then
	case "$SAMPLE" in
	pub_string | ros2_talker) EXPECT="[Pp]ublishing" ;;
	pub_long_string_sub_crc) EXPECT="CRC is OK" ;;
	echoback_string) EXPECT="subscribed msg" ;;
	pub_*) EXPECT="[Pp]ublishing" ;;
	*) EXPECT="[Pp]ublishing|I heard|subscribed" ;;
	esac
fi

LOG="$(mktemp /tmp/hw_test_${SAMPLE}_XXXX.log)"
CAT_PID="" PEER_PID=""
cleanup() {
	[ -n "$CAT_PID" ] && kill "$CAT_PID" 2>/dev/null
	# bash -c の子（ssh など）も止める
	[ -n "$PEER_PID" ] && { pkill -P "$PEER_PID" 2>/dev/null; kill "$PEER_PID" 2>/dev/null; }
	# ssh を止めても、orin 側のプロセスは残ることがある。PEER_KILL があれば実行する
	[ -n "${PEER_KILL:-}" ] && bash -c "$PEER_KILL" >/dev/null 2>&1
}
trap cleanup EXIT

if [ "$SKIP" -eq 0 ]; then
	# shellcheck disable=SC1090
	. "$VENV" || { echo "venv を有効にできません: $VENV" >&2; exit 2; }
	cd "$WS" || { echo "ワークスペースがありません: $WS" >&2; exit 2; }
fi

[ -e "$PORT" ] || { echo "シリアルポートがありません: $PORT（ボードの USB を確認）" >&2; exit 2; }

open_serial() {
	stty -F "$PORT" 115200 cs8 -cstopb -parenb raw -echo || exit 2
	cat "$PORT" >"$LOG" &
	CAT_PID=$!
}
# 書き込み後のリセットで出る最初のログを逃さないよう、先にシリアルを開く。
# 書き込みにも同じポートを使うボードでは、応答を横取りしないよう、書き込みの後に開く
[ "$PORT_SHARED" -eq 1 ] && [ "$SKIP" -eq 0 ] || open_serial

if [ "$SKIP" -eq 0 ]; then
	# Kconfig の警告には設定値が出ることがある。Wi-Fi のパスワードを表示しないよう、エラーの行だけにする
	build_errors() {
		if [ ${#BOARD_CMAKE[@]} -gt 0 ]; then
			grep -aiE 'error|overflow' /tmp/hw_test_build.log | grep -av WIFI_CREDENTIALS | tail -20
		else
			tail -20 /tmp/hw_test_build.log
		fi
	}
	echo "== build: $SAMPLE ($BOARD, $LOCATOR)"
	west build -p always -b "$BOARD" "mros-z/workspace/$SAMPLE" -- \
		-DCONFIG_MROS_Z_LOCATOR="\"$LOCATOR\"" "${BOARD_CMAKE[@]}" ${EXTRA_CMAKE:-} >/tmp/hw_test_build.log 2>&1 ||
		{ echo "ビルド失敗（/tmp/hw_test_build.log）"; build_errors; exit 2; }
	echo "== flash"
	west flash "${FLASH_ARGS[@]}" >/tmp/hw_test_flash.log 2>&1 ||
		{ echo "書き込み失敗（/tmp/hw_test_flash.log）"; tail -20 /tmp/hw_test_flash.log; exit 2; }
fi

# 書き込み後のログだけで判定する（ビルド中は、前のファームが動いているため）
if [ -z "$CAT_PID" ]; then
	START=0
	open_serial
else
	START=$(stat -c %s "$LOG")
fi
sleep 1
AFTER="$LOG.after"
# 書き込み後のログを取り出す。Wi-Fi のボードは起動時に SSID を出すので、伏せる
take_after() {
	tail -c +$((START + 1)) "$LOG" | LC_ALL=C sed "s/connecting to Wi-Fi '.*'/connecting to Wi-Fi '***'/" >"$AFTER"
}

if [ -n "${PEER_CMD:-}" ]; then
	echo "== peer: $PEER_CMD"
	bash -c "$PEER_CMD" >/tmp/hw_test_peer.log 2>&1 &
	PEER_PID=$!
fi

PEER_LOG=/tmp/hw_test_peer.log
passed() {
	grep -aEq "$EXPECT" "$AFTER" || return 1
	[ -z "${PEER_EXPECT:-}" ] || grep -aEq "$PEER_EXPECT" "$PEER_LOG" 2>/dev/null
}

echo "== wait up to ${TIMEOUT}s for /$EXPECT/${PEER_EXPECT:+ and peer /$PEER_EXPECT/}"
SENT=0
for _ in $(seq "$TIMEOUT"); do
	take_after
	if [ -n "$KEYS" ] && [ "$SENT" -eq 0 ] && grep -aEq "$WAIT_RE" "$AFTER"; then
		sleep "${SEND_DELAY:-3}"
		echo "== send keys: $KEYS"
		for i in $(seq 0 $((${#KEYS} - 1))); do
			printf '%s' "${KEYS:$i:1}" >"$PORT"
			sleep 0.3
		done
		SENT=1
		sleep 2
		continue
	fi
	{ [ -z "$KEYS" ] || [ "$SENT" -eq 1 ]; } && passed && break
	sleep 1
done
take_after

echo "== log (tail)"
tail -n 15 "$AFTER" | tr -d '\r'
if [ -n "${PEER_EXPECT:-}" ]; then
	echo "== peer log (tail)"
	tail -n 15 "$PEER_LOG" | tr -d '\r'
fi
if passed; then
	echo "RESULT: PASS ($SAMPLE) log=$LOG after=$AFTER"
	exit 0
fi
echo "RESULT: FAIL ($SAMPLE) log=$LOG after=$AFTER"
exit 1
