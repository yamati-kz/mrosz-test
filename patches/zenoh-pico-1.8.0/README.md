# zenoh-pico 1.8.0 を使う場合の修正（参考）

mROS Z は 2026-12-15 に、zenoh-pico を fork（takasehideki/zenoh-pico の `1.8.0_patch`、1193d97a）の 1.8.0 から、本家（eclipse-zenoh/zenoh-pico）の 1.10.2 に移した。1.10.2 では、ここの修正は要らない。
1.8.0（または同じ fork）を使い続けるプロジェクトのために、調査で分かったことと修正案を残す。

## 1. 再接続の途中の `abort()`（#42）

| ファイル | 内容 |
|---|---|
| `0001-fix-session-do-not-spin-in-_z_reopen-when-re-sending.patch` | 1193d97a に当てる修正（`src/net/session.c` のみ、+26 −7） |
| `proposal.md` | fork の持ち主に向けた説明（英語）。原因、変更、試験の結果、制限。**提出はしていない** |

- 症状: `Z_FEATURE_AUTO_RECONNECT` とマルチスレッドで、ルータへの再接続の途中に `_z_svec_get` の assert で `abort()` する
- 原因: `_z_reopen()` が、新しい接続が失敗した後も、宣言の再送をビジーループで続ける。その間に、`_z_reopen()` が先に起動した新しい lease タスクが、同じトランスポートを片付ける（解放済みのバッファに書く）
- 修正: 再送が失敗したら、read タスクを止めてトランスポートを片付け、1 秒待って接続からやり直す。新しい lease タスクは、再送が終わってから起動する
- 実機の結果（NUCLEO-H743ZI2、rmw_zenohd、lease 2000 で再接続を繰り返す条件）: 修正なしは数分で `abort()`。修正ありは 34 分 × 2 回で `abort()` 0 回、再送の失敗 20 回はすべて復帰
- 当て方: `git -C modules/lib/zenoh-pico am <このディレクトリ>/0001-*.patch`
- 本家では 1.9.0 で再接続が作り直され、この問題は起きない

## 2. lease を Kconfig で設定する（#43）

1.8.0 の Zephyr 用ビルドでは、lease（`Z_TRANSPORT_LEASE`、既定 10000 ms）が生成済みの `include/zenoh-pico/config.h` に直接書かれている。rmw_zenohd は 30 秒ごとにしか keepalive を送らないので、既定のままでは 20〜30 秒ごとに切れて再接続する。
mROS Z の #43〜#45 の版（コミット 3f081af）の `CMakeLists.txt` は、`config.h` の `Z_TRANSPORT_LEASE` の行だけを `CONFIG_MROS_Z_ZENOH_LEASE_MS` に置き換えたヘッダを作り、`ZENOH_GENERIC` で読ませていた。1.8.0 に戻す場合は、その部分を戻す（`git show 3f081af:CMakeLists.txt`）。

## 3. 受信のタイムアウト（`CONFIG_NET_CONTEXT_RCVTIMEO`）

1.8.0 でも、zenoh-pico の `setsockopt(SO_RCVTIMEO)` は、Zephyr の `CONFIG_NET_CONTEXT_RCVTIMEO` が無いと失敗する（zenoh-pico は失敗を無視する）。1.8.0 は lease が別のスレッドなので、無くても lease は効く。有効にしても、23 サンプルと lease の検知（ルータを 130 秒止める試験 × 5）は変わらなかった（2026-12-15、実機）。今の mROS Z の Kconfig は、これを `select` している。

## 1.8.0 に戻す手順（概要）

1. `west.yml` の zenoh-pico を、remote `takasehideki`（`https://github.com/takasehideki`）、revision `1193d97a4d2e08e18df609e3f0bdcc4ab36f47e0` に戻して `west update`
2. `Kconfig` の `select ZENOH_PICO_...` の 12 行と、末尾の `config ZENOH_PICO_TRANSPORT_LEASE` を外す（1.8.0 の Kconfig に無い項目もある）
3. `CMakeLists.txt` の lease の部分を、3f081af の形に戻す（上の 2）
4. 必要なら、上の 1 の修正を当てる

詳しい調査の記録は、リポジトリの `NOTES.md` と [#42](https://github.com/yamati-kz/mrosz-test/issues/42) にある。
