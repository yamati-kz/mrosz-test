# zenoh-pico 1.10.2 の問題と、本家への PR 案

mROS Z は、zenoh-pico の本家（eclipse-zenoh/zenoh-pico）の 1.10.2 を**変更せずに**使う。1.10.2 で見つかった問題は、[`src/mros_z_zenoh_hooks.c`](../../src/mros_z_zenoh_hooks.c) で避けている（リンカの `--wrap` で、zenoh-pico の一部の関数の呼び出しを mROS Z の関数へ回す）。
ここには、本家を直すための PR 案と、以前当てていた修正の記録を置く。**本家には、まだ何も投稿していない。**

## 本家の状況（2026-12-24、main は `9a47465`）

| 問題 | 本家の状況 | こちらですること |
|---|---|---|
| peer モードで、切れた相手の liveliness token が残る | main にも残っている。同じ修正の PR は見つからない | **PR 案 1**（[proposal.md](proposal.md)、`for-main/0001`） |
| peer モードで、切れた相手の宣言の記録が残る | main では直っている（[#1393](https://github.com/eclipse-zenoh/zenoh-pico/pull/1393)、マージ済み） | なし。次の版を待つ |
| Zephyr の TCP の送信が途中で切れる | 同じ修正の PR がある（[#1351](https://github.com/eclipse-zenoh/zenoh-pico/pull/1351)、[#1371](https://github.com/eclipse-zenoh/zenoh-pico/pull/1371)、どちらも未マージ） | 新しい PR は出さない |
| つなぎ直しを断られても、つながったと扱う | 同じ問題を直す PR がある（[#1347](https://github.com/eclipse-zenoh/zenoh-pico/pull/1347)、未マージ） | 新しい PR は出さない |
| 相手が接続を閉じたことに気付かない | 報告（[#1373](https://github.com/eclipse-zenoh/zenoh-pico/issues/1373)）と、直す PR（[#1374](https://github.com/eclipse-zenoh/zenoh-pico/pull/1374)、未マージ）がある | 新しい PR は出さない |
| 上限を超えた受信が、情報レベルのログだけで捨てられる | main も同じ。同じ修正の PR は見つからない | **PR 案 2**（[proposal.md](proposal.md)、`for-main/0002`） |

## ファイル

| 場所 | 内容 |
|---|---|
| `proposal.md` | PR 案 2 つの本文（英語） |
| `for-main/` | PR 案の差分。本家の main（`9a47465`）に `git apply` で当てる |
| `for-1.10.2/` | 2026-12-24 まで `west patch apply` で 1.10.2 に当てていた 6 つの修正と、その一覧（`patches.yml`）。記録として残す。**今は当てない** |

## PR 案の確認（2026-12-24、PC の Linux）

- PR 案 1: 追加した試験 `z_test_peer_tokens` は、main では失敗し、修正すると通る（AddressSanitizer でも通る）。本家の `ctest` は 42 件すべて成功、`z_test_peer_unicast` も成功
- PR 案 2: 上限（4096 バイト）を超えるメッセージを送って、エラーが表示され、その後の受信も続くことを確かめた。マルチキャストの側は、ビルドだけ
- 実機では、main に当てた版は試していない。実機で確かめたのは、1.10.2 に当てた版（`for-1.10.2/`）と、`src/mros_z_zenoh_hooks.c`
- 出すには、Eclipse の ECA への署名と、コミットの `Signed-off-by` が要る。整形（clang-format）は、手元に道具がなく未確認

## zenoh-pico の版を上げるとき

`src/mros_z_zenoh_hooks.c` は、zenoh-pico の内部の関数と構造体を使う。版が 1.10.2 でなければ、ビルドが `#error` で止まる。上の表の修正が新しい版に入ったかを見て、要らなくなった関数を外し、残りは呼び出し方が変わっていないかを確かめてから、`#error` の版を直す。
