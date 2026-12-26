#!/usr/bin/env bash
# 実機テストの条件を変えながら hw_test.sh を繰り返し、結果を表にまとめる（デバッグの自動化）
#   - 一覧（sweep）: 指定した値を順に試す
#   - 二分探索（bisect）: 成功する値 LO と失敗する値 HI の間で、境目を探す
#
# 使い方:
#   tools/hw_sweep.sh <sample> -a 'ARGS' -v "V1 V2 V3" [-t SEC] [-e REGEX] [-d DIR] [-b BOARD] [-p PORT]
#   tools/hw_sweep.sh <sample> -a 'ARGS' -B "LO HI"    [-r 刻み] [-t SEC] [-e REGEX] [-d DIR] [-b BOARD] [-p PORT]
#     -a ARGS  west build の -- 以降に渡す引数。{} が各値に置き換わる
#              例: '-DEXTRA_CXXFLAGS=-DLONG_TEXT_SIZE={}'  '-DCONFIG_NET_BUF_TX_COUNT={}'
#     -v       試す値（空白区切り）
#     -B       二分探索の範囲。LO は成功、HI は失敗のはずの値（途中で成功・失敗が1回だけ入れ替わる前提）
#     -r       二分探索を止める刻み（既定 50）
#     -d DIR   ログと summary.txt の保存先（既定 /tmp/hw_sweep_<日時>）
#     -b, -p   ボードとシリアルポート。hw_test.sh にそのまま渡す（既定も hw_test.sh と同じ）
#   PEER_CMD / PEER_KILL / WS / VENV などの環境変数は、hw_test.sh にそのまま渡す。
set -u

SAMPLE="" ARGS="" VALUES="" RANGE="" RES=50 TIMEOUT=30 EXPECT="" DIR="" PASS_ARGS=()
while [ $# -gt 0 ]; do
	case "$1" in
	-a) ARGS="$2"; shift 2 ;;
	-v) VALUES="$2"; shift 2 ;;
	-B) RANGE="$2"; shift 2 ;;
	-r) RES="$2"; shift 2 ;;
	-t) TIMEOUT="$2"; shift 2 ;;
	-e) EXPECT="$2"; shift 2 ;;
	-d) DIR="$2"; shift 2 ;;
	-b | -p) PASS_ARGS+=("$1" "$2"); shift 2 ;;
	-h | --help) sed -n '2,/^set -u/{/^#/p}' "$0"; exit 0 ;;
	-*) echo "不明なオプション: $1" >&2; exit 2 ;;
	*) SAMPLE="$1"; shift ;;
	esac
done
[ -n "$SAMPLE" ] && [ -n "$ARGS" ] && { [ -n "$VALUES" ] || [ -n "$RANGE" ]; } ||
	{ echo "サンプル名、-a、-v か -B が必要です（-h で使い方）" >&2; exit 2; }

HERE="$(cd "$(dirname "$0")" && pwd)"
DIR="${DIR:-/tmp/hw_sweep_$(date +%m%d_%H%M%S)}"
mkdir -p "$DIR"
SUMMARY="$DIR/summary.txt"
printf '%-14s %-6s %6s %10s  %s\n' VALUE RESULT OK FAIL_LINES "zenoh err codes" | tee "$SUMMARY"

# 1 つの値を試す。PASS なら 0、FAIL なら 1、準備の失敗は 2 を返す
run_one() {
	local v="$1" out rc after oks fails codes
	local extra="${ARGS//\{\}/$v}"
	local e=()
	[ -n "$EXPECT" ] && e=(-e "$EXPECT")
	out=$(EXTRA_CMAKE="$extra" "$HERE/hw_test.sh" "$SAMPLE" -t "$TIMEOUT" "${PASS_ARGS[@]}" "${e[@]}" 2>&1)
	rc=$?
	echo "$out" >"$DIR/run_$v.out"
	after=$(echo "$out" | grep -ao 'after=[^ ]*' | tail -1 | cut -d= -f2)
	if [ -n "$after" ] && [ -f "$after" ]; then
		cp "$after" "$DIR/run_$v.log"
		oks=$(grep -aEc "${EXPECT:-CRC is OK|[Pp]ublishing|I heard|subscribed}" "$after")
		fails=$(grep -aEc 'failed|abort|FATAL|ASSERT' "$after")
		codes=$(grep -ao 'zenoh err -[0-9]*' "$after" | sort | uniq -c | tr -s ' ' | tr '\n' ';')
	else
		oks="-" fails="-" codes="(ログなし: $(echo "$out" | tail -1))"
	fi
	printf '%-14s %-6s %6s %10s  %s\n' "$v" "$([ $rc -eq 0 ] && echo PASS || { [ $rc -eq 1 ] && echo FAIL || echo ERROR; })" \
		"$oks" "$fails" "$codes" | tee -a "$SUMMARY"
	return $rc
}

if [ -n "$VALUES" ]; then
	for v in $VALUES; do
		run_one "$v"
		sleep 2
	done
else
	read -r lo hi <<<"$RANGE"
	run_one "$lo"; rl=$?
	[ $rl -eq 0 ] || echo "注意: LO($lo) が成功ではありません（結果 $rl）。範囲を見直してください" | tee -a "$SUMMARY"
	run_one "$hi"; rh=$?
	[ $rh -eq 1 ] || echo "注意: HI($hi) が失敗ではありません（結果 $rh）。範囲を見直してください" | tee -a "$SUMMARY"
	while [ $((hi - lo)) -gt "$RES" ]; do
		mid=$(((lo + hi) / 2))
		run_one "$mid"; r=$?
		if [ $r -eq 0 ]; then lo=$mid; elif [ $r -eq 1 ]; then hi=$mid; else echo "中断（準備の失敗）" | tee -a "$SUMMARY"; exit 2; fi
		sleep 2
	done
	echo "== 境目: 成功する最大 ≈ $lo、失敗する最小 ≈ $hi（刻み $RES）" | tee -a "$SUMMARY"
fi
echo "== 結果: $SUMMARY"
