#!/bin/bash
# affected.sh : main との差分から、ビルドが必要なボードを表示する
# リポジトリの一番上で実行する。使い方: tools/affected.sh [比較先（既定 main）]
BASE=${1:-main}
P=platform/boards
all() { cat $P/*/targets; }
git rev-parse -q --verify "$BASE" >/dev/null || { echo "比較先がありません: $BASE" >&2; exit 2; }
{ git diff --name-only "$BASE"; git ls-files --others --exclude-standard; } |
while read -r f; do
  case $f in
    *.md|docs/*|LICENSE) ;;
    $P/*/*)              v=${f#$P/}; cat "$P/${v%%/*}/targets" 2>/dev/null || all ;;
    platform/wifi/*)     cat $P/espressif/targets ;;
    platform/ethernet/*) cat $P/st/targets $P/nxp/targets $P/renesas/targets ;;
    *)                   all ;;
  esac
done | sort -u
