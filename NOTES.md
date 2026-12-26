# NOTES: 修正案 1 の実装と検証（zenoh-pico の lease を Kconfig で設定、Issue #42）

- 作業ブランチ: `fix/zenoh-lease`（origin/main の c602922 から。追跡先なし）
- 開始: 2026-12-15 00:06 JST（制限 3 時間 → 03:06 JST まで）
- このファイルはコミットしない。前の NOTES.md（lease の切り分け）は `~/mros-z_ws/notes_logs/zenoh_lease_20261214/NOTES.md` にある（同一であることを確認）
- ログ・スクリプトの置き場: `~/mros-z_ws/notes_logs/fix_lease_20261215/`

## 判断したこと

1. **fork（zenoh-pico）は変えない**: west.yml の zenoh-pico は remote `takasehideki`（自分たちのリポジトリではなく、push できない）。代わりに zenoh-pico の既存の仕組み `ZENOH_GENERIC` を使う
   - zenoh-pico の `include/zenoh-pico/config.h` は `#ifdef ZENOH_GENERIC #include <zenoh_generic_config.h> #else（設定）#endif`。`ZENOH_GENERIC` が他に効くのは `system/common/platform.h` のプラットフォームの選択だけで、そこは `ZENOH_ZEPHYR` が先に当たるので Zephyr のまま
   - mros-z の `CMakeLists.txt` で、config.h の設定の部分を読み取り、`#define Z_TRANSPORT_LEASE <n>` の 1 行だけを Kconfig の値に置き換えた `zenoh_generic_config.h` をビルドディレクトリ（`build/mros_z_generated/`）に作り、`ZENOH_GENERIC` を定義する。設定を手で写さないので、zenoh-pico の版が変わっても追従する。想定の形でなければビルドを止める（FATAL_ERROR）
2. **Kconfig**: `CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000、範囲 1000〜3600000）。ルータ（rmw_zenohd の既定）の lease と同じ値にした
3. mturtle_teleop_joy は main に無い（`feature/mturtle-teleop-joy` にだけある）。fix ブランチには入れず、検証のときだけ、そのブランチのサンプルを `git archive` でログのフォルダに取り出して、このブランチの mros-z でビルドする

## 経過

- 00:06 #42 とコメントを確認。ブランチ作成
- 00:09 実装（Kconfig、CMakeLists.txt）。コミット済み
  - pub_string のビルド: 警告 0。生成したヘッダは元の config.h と `Z_TRANSPORT_LEASE` の 1 行（10000 → 60000）だけが違う。ファームに即値 60000 が 7 か所。zenoh-pico のソース 119 個がこのヘッダを読む（ninja の依存で確認）
  - `-DCONFIG_MROS_Z_ZENOH_LEASE_MS=10000` を付けると、ヘッダは 10000、ファームの 60000 は 0 か所（値が反映される）
  - PC 上のテスト合格。zenoh-pico の作業ツリーは変更なし
- 00:12 手順 2 を開始（裏で実行）: mturtle_teleop_joy（`feature/mturtle-teleop-joy` の 0e6f008 から取り出し）を、このブランチの mros-z（lease 60000）+ zenoh-pico のログ付きでビルド（警告 0、ファーム: `joy_lease60_zdebug2.elf`）。前回 75 秒〜6 分半で abort を再現したのと同じ `joy_repro.sh`（orin の turtlesim + 購読者を 20 秒起動 / 5 秒停止）を 28 回（約 12 分）
- 00:13 手順 3 の方法（判断）: rmw_zenohd は systemd のシステムのサービス（`Restart=on-failure`、`RestartSec=2`）で、sudo なしでは stop / start できない。SIGTERM で止めると「正常終了」扱いで起動し直されず、元に戻せない。そこで **rmw_zenohd を SIGSTOP で 40 秒止め（ルータが応答しない）、SIGKILL で終わらせて systemd に起動し直させる**。ボードから見ると「ルータが 40 秒黙る → TCP が切れる → 数秒つながらない → 新しいルータに再接続」。各回の後に orin で購読者を新しく起動し、cmd_vel が届くか（再接続して publish が戻ったか）を確かめる（スクリプト: `router_cut.sh`）。設定・ユニットは変えない
- 00:15 手順 4 の方法（判断）: pub_string、mturtle_teleop、client_add_two_ints を、lease 60000 と 10000（修正前の動作）でそれぞれビルドし（6 つとも警告 0）、同じ時間・同じ相手で比べる（スクリプト: `regress.sh`。受信数・成功数と、ルータから見たボードの接続の本数）
- 00:23 **手順 2: 合格。** 00:11:10〜00:23:09（約 12 分）、購読者の出し入れ 28 回で、**abort 0 回、lease 切れ 0 回**、zenoh-pico のエラーのログなし。orin の受信は 28 回とも 10 秒あたり 100〜101 通（10.03〜10.05 Hz）、受信間隔の最大 101 ms。ボードの publish は 7200 回に達した（ログ: `s2_joy_churn_12min/`）。前回（lease 10 秒）は同じスクリプトで 75 秒〜6 分半で abort していた
- 00:24 手順 3 を開始（裏で実行）: `router_cut.sh 5 s3_router_cut 40`（ファームは手順 2 と同じ joy、lease 60000、ログ付き）
- 00:30 **手順 3: 合格（5 回中 5 回）。** rmw_zenohd を SIGSTOP で 40 秒止め → SIGKILL → systemd が起動し直す（NRestarts 1 → 6、各回 5〜11 秒で起動）。ボードは毎回、SIGKILL の数秒後に `Send keep alive failed.`（TCP の切断を検知）を出して新しいルータに再接続し、その 10 秒後に orin で新しく起動した購読者が 20 秒で 201 通（10.04〜10.05 Hz、受信間隔の最大 101 ms）を受け取った。**abort 0 回**、lease 切れ 0 回（40 秒の無応答では切れない）、zenoh-pico のエラー 0 行（ログ: `s3_router_cut/`）
  - 注: この再接続は、前回 abort した `_zp_unicast_failed` → `_z_reopen` と同じ経路。10 Hz の publish を続けながら 5 回通って abort しなかったが、前回の頻度（3〜15 回の再接続に 1 回）からすると、5 回では「再接続中の assert の競合が無くなった」とは言えない
  - 注: 「数十秒止める」は、sudo なしで systemd の管理のまま行うため、SIGSTOP（応答しない状態）で代えた。ルータのプロセスが無い時間は、SIGKILL から起動までの数秒だけ
  - 終わりの状態: rmw_zenohd は MainPID 42270 / 42344、NRestarts=6、active
- 00:44 **手順 4: 合格（動作は変わらない）。** 各 120 秒、同じ相手・同じキー入力で比較（ファームは zenoh-pico のログなし。ルータから見たボードの接続を orin の `ss` で 1 秒ごとに記録）

  | サンプル | lease 60000 | lease 10000（修正前の動作） |
  |---|---|---|
  | pub_string（orin: `ros2 topic echo /chatter`） | publish 125、受信 121 | publish 125、受信 121 |
  | mturtle_teleop（turtlesim + watch_turtle.py、`iiiijjq,kx` を 4 回） | Twist 32、cmd_vel 受信 33 行、`TURTLE MOVED` | 同じ |
  | client_add_two_ints（`add_two_ints_server`） | 成功 122、失敗 0 | 成功 122、失敗 0 |
  | ボードの接続の張り直し（`ss`） | どれも 2 分間 1 本のまま | pub_string・mturtle_teleop は約 30 秒ごと（4〜5 回）。client は 0 回 |

  - 受信 121 / 125 の差は、`ros2 topic echo` が起動する前の分（60000 と 10000 で同じ）
  - 60000 で「接続 2 本」と出るのは、書き込み直後に、前のファームの古い接続がルータ側に十数秒残っていたもの（その後 1 本）
  - client は、ルータから毎秒応答が来るので 10000 でも lease が切れない。#42 の「ルータから 30 秒何も来ない」条件が、publish だけのサンプルで起きることとも合う
  - ログ: `s4_<sample>_<lease>/`
- 00:44 README に「ルータとの接続の維持（lease、#42）」の節（結果の表を含む）とトラブル対処の 1 行を追加してコミット。`fix/zenoh-lease` を push、CI を実行

## 結果のまとめ

### 確認済み（実機、2026-12-15、NUCLEO-H743ZI2 + orin の rmw_zenohd）

1. **Kconfig 化**
   - `CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）で、ボードの lease を設定できる。
   - ビルドで生成されるヘッダの値と、ファームの即値で確認した。60000 と 10000 の両方を試した。
   - fork は変えていない。
2. **mturtle_teleop_joy を lease 60000 で約 12 分**
   - lease 切れ 0 回、abort 0 回。
   - 購読者の出し入れは 28 回。
3. **rmw_zenohd を 40 秒止めて再起動（5 回）**
   - 5 回とも再接続し、publish が届いた。abort 0 回。
4. **pub_string / mturtle_teleop / client_add_two_ints**
   - 受信数・成功数は、lease 60000 と 10000 で同じ。
   - 60000 では、接続の張り直しが無くなった（pub_string と mturtle_teleop。10000 では約 30 秒ごとだった）。

### 未確認

- **再接続の途中の assert（abort）**
  - 原因そのものは直していない。
  - 手順 3 の 5 回では起きなかったが、前回の頻度からすると、5 回では無くなったとは言えない。
- **ルータが応答しないままの切断の検知**
  - 最大 60 秒かかるはず。ただし計測していない。
  - 手順 3 では、SIGKILL で TCP が切れたので数秒で検知した。
- **Action Client**: 試していない。Service Client で代えた。
- **長時間の動作**: 12 分より長くは動かしていない。
- **他の構成**: ルータの設定を変えた構成、他のボードでは試していない。

## Issue #42 へのコメント案（投稿していない）

> 修正案 1（ボード側の lease を Kconfig で 60 秒に）を実装し、実機で検証しました。
>
> - ブランチ: `fix/zenoh-lease`。ドラフト PR: https://github.com/yamati-kz/mrosz-test/pull/43
> - 変更内容:
>   - `CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）を追加しました。
>   - zenoh-pico 本体（fork）は変えていません。
>   - mros-z の CMake が、zenoh-pico の `config.h` から `Z_TRANSPORT_LEASE` の 1 行だけを置き換えた `zenoh_generic_config.h` を生成し、`ZENOH_GENERIC` で読ませます。
>
> **実機での結果（2026-12-15、NUCLEO-H743ZI2 + orin）**
>
> | 試験 | lease 60000 |
> |---|---|
> | mturtle_teleop_joy を約 12 分（購読者を 20 秒起動・5 秒停止 × 28 回） | lease 切れ 0 回、abort 0 回（10000 では 75 秒〜6 分半で abort していた） |
> | rmw_zenohd を SIGSTOP で 40 秒止め → SIGKILL → systemd が起動し直す（× 5） | 5 回とも再接続し、publish が届いた。abort 0 回 |
> | pub_string / mturtle_teleop / client_add_two_ints（各 2 分、10000 と比較） | 受信数・成功数は同じ。ボードの接続の張り直しは、10000 の約 30 秒ごと（pub_string、mturtle_teleop）から 0 回になった |
>
> **未確認**
>
> - 再接続の途中の assert（abort）そのものは直していません。
>   - lease 60000 で再接続が起きにくくなりましたが、再接続を何十回も繰り返したときに起きないかは確かめていません。
>   - この Issue の「判断 2」は残ります。
> - ルータが応答しないままの切断の検知は、最大 60 秒かかるはずです。計測はしていません。
> - Action Client、12 分より長い動作、他の構成は試していません。
>
> ログ: Lenovo の `~/mros-z_ws/notes_logs/fix_lease_20261215/`

## 経過（続き）

- 01:49 CI: 全 25 ジョブ成功（https://github.com/yamati-kz/mrosz-test/actions/runs/49325664881）
- 01:50 ドラフト PR: https://github.com/yamati-kz/mrosz-test/pull/43（マージしない。#42 は閉じない）
- 終わりの状態:
  - ボード: client_add_two_ints（lease 10000）のまま。
  - rmw_zenohd: MainPID 42270、NRestarts=6、active。設定は変えていない。
  - zenoh-pico: 変更なし。
  - 作ったビルドディレクトリ: build_lease10k、build_r_*（6 つ）。
  - 終了: 01:50（3 時間の制限内、約 1 時間 45 分。CI の実行に約 1 時間かかった）

## マージと次の試験の準備（2026-12-15 01:5x）

- #43 をドラフトから ready にしてマージした（マージコミット 0d3efb0、ブランチは残す）。依頼による
- #42 は OPEN のまま（lease 切れの経路の試験がまだ）
- 次の夜の試験: `night75.sh`（rmw_zenohd を SIGSTOP で 75 秒止める × 5 回。ボードの lease 60 秒より長いので、lease 切れ → 再接続の経路を通る）
  - 2026-12-15 23:17 に Claude Code のセッション内の予約（CronCreate、1 回だけ）で実行する。セッションが閉じると予約は消える
  - 手で回すときは `~/mros-z_ws/notes_logs/fix_lease_20261215/night75.sh`（ビルド・書き込み込み、約 12 分。ログは `s5_router_cut75_<日時>/`）
- 09:14 NOTES.md の全文（先頭に注記 1 行）を #42 にコメントした: https://github.com/yamati-kz/mrosz-test/issues/42#issuecomment-7718430313（依頼による）

## SIGSTOP 75 秒の試験（2026-12-15 09:14〜09:26、依頼により予定を早めて実行）

- 23:17 の予約（CronCreate）は、二重に回らないよう取り消した
- ファーム: mturtle_teleop_joy（0e6f008 のサンプル）を、adc01b5（#43 のマージ後の main と同じ内容。`git diff adc01b5 origin/main` が空）+ zenoh-pico のログ付きでビルド。生成ヘッダは `Z_TRANSPORT_LEASE 60000`
  - 注: `night75.sh` の `lease:` の表示が空だったのは、grep がヘッダの注釈の行に先に当たったため（スクリプトの表示だけの不具合。値はヘッダで確認した）
- 方法: `router_cut.sh 5 <dir> 75`（rmw_zenohd を SIGSTOP で 75 秒 → SIGKILL → systemd が起動し直す。各回の後に orin で購読者を 20 秒）。ログ: `s5_router_cut75_20261215_0914/`

| 回 | ボードの検知（zenoh-pico のログ） | SIGSTOP からの時間 | 再接続・購読者 | abort |
|---|---|---|---|---|
| 1 | `Send keep alive failed.`（TCP の切断） | 84 秒（SIGKILL の 8 秒後） | 201 通 / 20 秒 | なし |
| 2 | `Closing session because it has expired after 60000ms` | 82 秒（SIGKILL の 7 秒後） | 201 通 | なし |
| 3 | 同上 | 82 秒（SIGKILL の 7 秒後） | 201 通 | なし |
| 4 | 同上 | 83 秒（SIGKILL の 8 秒後） | 201 通 | なし |
| 5 | 同上 | 83 秒（SIGKILL の 8 秒後） | 201 通 | なし |

- 終わりの状態: rmw_zenohd は MainPID 61044、NRestarts=11、active。zenoh-pico のエラーのログは 0 行

### 分かったこと

- **確認済み**: lease 60 秒で、lease 切れ（`expired after 60000ms`）→ `_zp_unicast_failed` → 再接続の経路を 4 回通った。4 回とも再接続し、その後の購読者が 10 Hz で受信した。abort は 0 回。TCP の切断で検知した回（1 回目）も同じ
- **確認済み（ログとソース）**: lease 切れの検知は、SIGSTOP の 75 秒の間ではなく、SIGKILL の 7〜8 秒後に起きた。zenoh-pico の lease の判定（`src/transport/unicast/lease.c` の 148〜159 行）は、**lease の周期（60 秒）ごとに「前の判定から何か受信したか」を見るだけ**。そのため、最後の受信から切れるまでの時間は 60〜120 秒になる
  - 2〜5 回目の判定の時刻はボードの時計で 00:03:43、00:05:43、00:07:43、00:09:43 で、ちょうど 60 秒の周期に乗っている。SIGSTOP は判定の約 22 秒前だった。直後の判定では、その前に受信があったので切れない。次の判定（SIGSTOP の約 82 秒後）で切れた
  - 1 回目は、判定より先に keepalive の送信（20 秒ごと）が失敗して検知した
- **README と #43 の記述の誤り**: 「ルータが応答しなくなってから最大で lease の時間（60 秒）」は誤り。**正しくは最大で lease の 2 倍（120 秒）**。README の「ルータとの接続の維持」の節の副作用の行を直す必要がある（まだ直していない）
- **未確認**: ルータが応答しないまま（TCP は切れない）lease だけで切れるところ。今回は 4 回とも、判定の時点でルータはもう SIGKILL されていた（起動し直しの途中）。SIGSTOP の間に確実に lease で切れることを見るには、SIGSTOP を 120 秒より長く（例: 130 秒）する必要がある
- **未確認**: 再接続の途中の assert（abort）。今回の 5 回と前回の 5 回の計 10 回では起きていないが、前回の頻度（3〜15 回に 1 回）からすると、まだ無くなったとは言えない

## Issue #42 へのコメント案 2（SIGSTOP 75 秒、投稿していない）

> lease 切れの経路の試験（rmw_zenohd を SIGSTOP で 75 秒止める × 5 回、ボードの lease は 60 秒）を行いました（2026-12-15、NUCLEO-H743ZI2 + orin、mturtle_teleop_joy、#43 マージ後の main と同じコード）。
>
> | 回 | ボードの検知 | SIGSTOP から | 結果 |
> |---|---|---|---|
> | 1 | `Send keep alive failed.`（TCP の切断） | 84 秒 | 再接続、購読者は 20 秒で 201 通、abort なし |
> | 2〜5 | `Closing session because it has expired after 60000ms` | 82〜83 秒 | 4 回とも同上 |
>
> - lease 切れ → `_zp_unicast_failed` → 再接続の経路を 4 回通り、すべて再接続しました。abort は 0 回です。
> - lease 切れの検知は、SIGKILL の 7〜8 秒後でした。zenoh-pico の lease の判定（`src/transport/unicast/lease.c`）は、60 秒ごとに「前の判定から受信したか」を見るだけです。そのため、ルータが黙ってから切れるまでは **60〜120 秒** かかります。
>   - README と #43 にある「最大で lease の時間（60 秒）」は誤りで、最大 120 秒です。README を直します（未対応）。
>
> **未確認**
>
> - ルータが応答しないまま（TCP は切れない）lease だけで切れるところ。今回は、判定の時点でルータがすでに SIGKILL されていました。確かめるには、SIGSTOP を 120 秒より長くする必要があります。
> - 再接続の途中の assert（abort）。今回と前回で計 10 回の再接続で起きていませんが、前回の頻度からすると、まだ無くなったとは言えません。
>
> ログ: Lenovo の `~/mros-z_ws/notes_logs/fix_lease_20261215/s5_router_cut75_20261215_0914/`
- 09:36 README と Kconfig の検知時間の誤り（60 秒 → 60〜120 秒）を直す PR #44 を作成（ブランチ fix/readme-lease-detect、マージしない）
- 09:45 依頼により #44 をマージ（マージコミット方式、ブランチは残す。CI は実行していない。README と Kconfig の help だけの変更）

## SIGSTOP 130 秒の試験（2026-12-15 09:50〜10:06、依頼による）

- スクリプト: `router_cut_long.sh 130`（`night75.sh` の止める時間を引数にしたもの。`lease:` の表示も直した）。ログ: `s6_router_cut130_20261215_0950/`
- ファーム: mturtle_teleop_joy（0e6f008 のサンプル）を 10cbe9e（#44 と同じ。コードは #43 マージ後の main と同じ）+ zenoh-pico のログ付きでビルド。`Z_TRANSPORT_LEASE 60000`

| 回 | lease 切れ（`expired after 60000ms`）までの時間（SIGSTOP から） | SIGKILL との前後 | 再接続・購読者 | abort |
|---|---|---|---|---|
| 1 | 103.4 秒 | SIGKILL の 27 秒前（ルータは止まったまま） | 201 通 / 20 秒 | なし |
| 2 | 83.6 秒 | 47 秒前 | 201 通 | なし |
| 3 | 83.5 秒 | 47 秒前 | 201 通 | なし |
| 4 | 83.5 秒 | 47 秒前 | 201 通 | なし |
| 5 | 83.6 秒 | 47 秒前 | 201 通 | なし |

- 終わりの状態: rmw_zenohd は MainPID 64657、NRestarts=16、active。zenoh-pico のエラーのログは 0 行

### 分かったこと

- **確認済み**: ルータが応答しないまま（TCP は切れていない）、**lease だけで切れることを 5 回とも確かめた**。切れるまでの時間は 83〜103 秒で、README（#44）の「60〜120 秒」の範囲に入る
- **確認済み**: 切れた後、ルータが止まっている間（27〜47 秒）も、ボードのアプリ（10 Hz の publish ループ）は止まらず動き続けた（100 回ごとのログが 10 秒間隔のまま）。ルータが起動し直すと再接続し、その後の購読者は 10 Hz で受信した。**abort は 0 回**
- 2〜5 回目が同じ 83.5 秒なのは、再接続のたびに lease の判定の周期が接続の時刻から始まり直し、試験の周期（約 171 秒）との位置関係が毎回同じになるため（推定）
- **未確認**: 再接続の途中の assert（abort）が無くなったか。lease 60 秒にしてからの再接続は、40 秒 5 回 + 75 秒 5 回 + 130 秒 5 回の計 15 回で、どれも abort していない。前回（lease 10 秒）の頻度は 3〜15 回に 1 回だったが、条件（再接続の原因と頻度）が違うので、単純には比べられない
- **未確認**: ルータが止まっている間に、ボードが再接続を試みているときの動き（zenoh-pico のログには何も出なかった）

## Issue #42 へのコメント案 3（SIGSTOP 75 秒・130 秒、投稿済み: https://github.com/yamati-kz/mrosz-test/issues/42#issuecomment-7720111550）

> lease 切れの経路の試験を行いました（2026-12-15、NUCLEO-H743ZI2 + orin、mturtle_teleop_joy。コードは #43 のマージ後の main と同じで、ボードの lease は 60 秒）。rmw_zenohd を SIGSTOP で止め、その後 SIGKILL して systemd に起動し直させる試験を、各 5 回行いました。
>
> | 止めた時間 | ボードの検知 | SIGSTOP から検知まで | 再接続 | abort |
> |---|---|---|---|---|
> | 75 秒 | 1 回目は keepalive の送信の失敗。2〜5 回目は lease 切れ（ただし、すべて SIGKILL の後） | 82〜84 秒 | 5 回とも | 0 回 |
> | 130 秒 | 5 回とも lease 切れ（`Closing session because it has expired after 60000ms`）。ルータが止まっている間に検知 | 83〜103 秒 | 5 回とも | 0 回 |
>
> - ルータが応答しないまま（TCP は切れていない）でも、lease だけで切れることを確かめました。検知までの時間は、lease の 1〜2 倍（60〜120 秒）の範囲に入りました。
>   - zenoh-pico の判定は、lease の周期ごとに「前の判定から受信したか」を見るだけです。そのため、検知は最大で lease の 2 倍かかります。README の記述は #44 で直しました。
> - 切れている間も、ボードのアプリ（10 Hz の publish）は止まりませんでした。ルータが起動し直すと再接続し、その後の購読者は 10 Hz で受信しました。
>
> **未確認**
>
> - 再接続の途中の assert（abort）そのものは直していません。lease 60 秒にしてからの再接続は計 15 回（40 秒 × 5、75 秒 × 5、130 秒 × 5）で、どれも abort していません。ただし、前回（lease 10 秒）とは再接続の原因と頻度が違うので、無くなったとは言えません。
>
> ログ: Lenovo の `~/mros-z_ws/notes_logs/fix_lease_20261215/s5_router_cut75_20261215_0914/`、`s6_router_cut130_20261215_0950/`

## 判断 2（再接続中の assert）の調査（2026-12-15 10:2x〜、依頼による）

- ブランチ: `investigate/reopen-assert`（origin/main の 70ea865 から。コードの変更なし）。調査用のサンプルとログは `~/mros-z_ws/notes_logs/reopen_assert_20261215/`（リポジトリの外）
- 前回分かっていたこと: abort の直接の呼び出し元は picolibc の `__assert_no_args`（メッセージなしの assert）。スタックを拾い読みすると、lease タスク → `_zp_unicast_failed` → `_z_reopen` と、送信 → `_z_wbuf_write` → `_z_svec_get`（`assert(i < v->_len)`）のアドレスがあった。ただし、どのスレッドのどの assert かは確定していない
- 方法（判断）:
  1. assert を特定する: `__assert_no_args` を `-Wl,--wrap` で包み、呼び出し元（LR = assert を書いた関数の中の位置）、スレッド、時刻、スタック上のコードアドレスを表示する（`src/assert_dbg.c`。サンプルのコピーにだけ追加）
     - 注: `-D__ASSERT_VERBOSE` でファイル名と行を出そうとしたが、SDK の `picolibc.h` が `#undef __ASSERT_VERBOSE` しているので効かなかった
  2. 再現を速くする: `CONFIG_MROS_Z_ZENOH_LEASE_MS=2000`（ルータは 30 秒ごとにしか送らないので、ほぼ毎回 lease 切れ → 再接続になる）。前回と同じく、orin の購読者を 20 秒起動・5 秒停止で繰り返す（最大 40 回）
- 10:40 再現試験 r1 を開始（`repro.sh 40 r1`、ファーム `assert_lease2000.elf`）
- 10:43 **r1: 再現した（7 回目の出し入れの後、起動から 2 分 57 秒）。** lease 切れは 13 回。最初の行（呼び出し元・スレッド）はログから抜けたが、スタックのアドレスを addr2line で直した結果:
  - スタックの底: `z_thread_entry` → `zephyr_thread_wrapper` → `_zp_unicast_lease_task`（lease.c:132）。**assert したのは main スレッドではなく、lease タスクのスレッド**（前回の「main の publish との競合」という推定とは違う）
  - 流れ: `_zp_unicast_lease_task` → `_zp_unicast_failed` → `_z_reopen` → 宣言の再送（session.c:287 の `_z_send_n_msg`）→ `_z_transport_tx_send_n_msg`（tx.c:301）→ `_z_transport_message_encode` → `_z_wbuf_write`（iobuf.c:303）→ `_z_svec_get`（vec.h:112 の `assert(i < v->_len)`）
  - 解釈（推定）: 再送で書き込もうとした送信バッファが空（解放済み）だった
- ソースを読んで分かったこと:
  - `_zp_unicast_failed`（lease.c:82〜128）は、`_z_transport_clear` でトランスポートを片付ける。その中で、送信用の mutex（`_mutex_tx`）を破棄し、送信バッファ（`_wbuf`）を解放する（`_z_transport_common_clear`）。これはセッションの mutex の中で行う
  - 送信側（`_z_send_n_msg` → `_z_transport_tx_send_n_msg`）は、セッションの mutex を取らず、`_mutex_tx` だけを取る。つまり、片付けと送信を排他する仕組みが無い
  - `_z_reopen`（session.c:236〜）は、`_z_open` の後に**新しい lease タスクと read タスクを起動してから**、宣言を再送する。再送が失敗すると、`continue` で同じ宣言を送り直し続ける（iter を進めない）
  - `_zp_unicast_failed` を呼ぶのは lease タスクだけ（lease.c:156 の lease 切れ、169 の keepalive の送信の失敗）
- 仮説: 古い lease タスクが `_z_reopen` の中で宣言を再送している間に、新しい lease タスクが lease 切れ（または keepalive の送信の失敗）を検知する。新しいタスクの `_zp_unicast_failed` がトランスポートを片付けると、再送中の古いスレッドは解放済みの送信バッファに書いて assert する
- 10:5x 仮説を確かめるため、zenoh-pico の作業ツリーに**一時的な printk**（`RDBG`。`_zp_unicast_failed` の各段階、lease タスクの開始、`_z_reopen` の各段階。時刻とスレッドを表示）を入れた。差分は `zenoh_pico_debug.patch`。調査が終わったら戻す。r2 を開始
- 10:45 **r2: 再現した（1 回目の出し入れ、起動から 23 秒）。** スタックは r1 と同じ（lease タスクのスレッド 0x24001ee0 が、`_z_reopen` の宣言の再送の中で assert）。ただし `failed: enter` の後の printk が出ていない。ログに `--- 2484 messages dropped ---` とあり、printk（ログの仕組みを通る）が短時間に大量に出て捨てられた。17 秒で 2484 件は、何かが高速に回り続けていたことを示す（再送の失敗の `continue` か、エラーのログの連続と推定）
- 10:46〜11:03 **r3（ログを即時出力 `CONFIG_LOG_MODE_IMMEDIATE=y` に変更、再送の失敗の表示は間引く）: 40 回の出し入れ（17 分）で再現しなかった。** printk が同期になってタイミングが変わったためと考える（いわゆるハイゼンバグ）。それでも、正常なときの流れが見えた:
  - `failed: enter` → `failed: close` に **2〜15 秒**かかる。この間は、古い read タスクの終了を待っている（`_z_task_join`）。トランスポートはまだ生きていて、main スレッドは publish を続ける
  - その後の片付け → `_z_open` → 新しい lease タスクと read タスクの起動 → 宣言の再送 → `reopen: done` は、計 10〜20 ms
  - 新しい lease タスクは、再送の途中（`reopen: tasks started` と `done` の間）に動き出す。lease 2 秒なので、その約 4 秒後に新しいタスクが lease 切れを検知する。r3 では、毎回古いスレッドの `done` が先だった
- 11:05 方法を変更（判断）: printk をやめ、**RAM 上のリングバッファ（256 件、時刻・スレッド・事象・値）に記録し、assert したときにまとめて出力する**（`log_panic()` で即時出力に切り替えてから出す）。ログは r1 と同じ遅延出力に戻した。事象: `_zp_unicast_failed` の各段階（read タスクの join の前後を追加）、lease タスクの開始、`_z_reopen` の各段階、再送の失敗（毎回、値と回数）。r4 を開始
- 11:05 **r4: 再現した（起動から 23 秒）。リングバッファの記録で、競合の形を確認した:**
  - 古い lease タスク（0x24001ee0）は `_z_reopen` の宣言の再送で `-100`（`_Z_ERR_TRANSPORT_TX_FAILED`）を受け取り、`continue` で同じ宣言を **3684 回**送り直し続けていた（同じミリ秒の中で回る、ビジーループ）
  - その間に、`_z_reopen` が起動した新しい lease タスク（0x240020a0）が lease 切れを検知した。read タスクの終了を待ち、`close` → `clear transport`（送信バッファの解放）→ 自分でも `_z_reopen` を開始した
  - 古いスレッドは、片付けられた（または作り直し中の）送信バッファに書き続け、`_z_svec_get` の assert で止まった
  - r2 の「2484 件のログが捨てられた」も、このビジーループのエラーのログ（`_Z_ERROR_LOG`）と考えられる
  - リングの先頭が上書きされていて、再送の失敗がなぜ始まったか（`-100` の原因）は見えない
- 11:1x `-100` の出所は `_z_link_send_wbuf`（link.c:215/220、ソケットの send の失敗）か tx.c:564。ソケットの send の失敗と errno、再送の失敗を、間引いて（最初の 3 回と 1000 回ごと）記録するようにして r5 を開始
- 11:06〜11:18 **r5: 再現した（28 回目の出し入れの後、起動から約 12 分）。** ソケットの errno と、ルータの記録で、再送の失敗の原因が分かった:
  - 新しい接続の `_z_open` は成功（ret 0）するが、その **8 ms 後には、ソケットの send が `errno 128`（`ENOTCONN`、接続されていない）で失敗**していた。つまり、ルータが接続の直後に TCP を閉じている
  - ルータ（orin の `journalctl -u rmw_zenohd`。読むだけ）には、ちょうどその時刻（11:18:28.857）に `ERROR ... Error syncing transport with peer 5b8fc433...: Transport with peer 5b8fc433... is closed` が出ていた。peer の ID はボードの ZID。r4 の abort（11:05:3x）の時刻にも、同じエラーが 1 件あった（この時間帯の Error syncing は、この 2 件だけ）
  - 解釈（推定）: ボードは再接続のときに**同じ ZID**（`zs->_local_zid`）を使う。ルータは、同じ ZID の古いトランスポートをまだ閉じている途中だったため、新しい接続をそれに同期できず、閉じる。ボードから見ると、接続できた直後に切られる
  - その後の流れは r4 と同じ: 古いスレッドは再送をビジーループで続ける（今回は計 61 万回）。新しい lease タスクは、keepalive の送信の失敗（`Send keep alive failed.`）で `_zp_unicast_failed` を開始してトランスポートを片付ける。古いスレッドが、解放されたバッファに書いて assert
  - ルータには別に `Interest ids cannot be re-used`（11:12:57）も出ていた。再接続で同じ interest の ID を宣言し直していることによると思われる（abort との関係は未確認）
- 11:2x 本家（eclipse-zenoh/zenoh-pico の main）の `src/net/session.c` を取得して比べた: 再接続は状態機械（future）の形に書き換えられている。宣言の再送が失敗したら、**トランスポートを片付けて「再接続中」の状態に戻る**（ビジーループしない）。ここで使っている fork（1193d97a、2026-06-22）の版とは構造が違う。本家の版でこの abort が起きないかは未確認
- 11:2x 調査用の変更を戻した（zenoh-pico の作業ツリーは変更なし）。差分は `zenoh_pico_debug.patch` に保存。ボードは r5 の abort で止まったまま

### 判断 2 の調査のまとめ

**確認済み（実機の記録とソース）**

1. abort は、zenoh-pico の自動再接続（`_z_reopen`）の中で起きる。assert するのは lease タスクのスレッドで、main スレッドの publish ではない（r1、r2、r4、r5 のスタックと記録）
   - 場所: `_z_reopen` の宣言の再送（session.c:287）→ `_z_wbuf_write` → `_z_svec_get` の `assert(i < v->_len)`
2. 流れ（r4、r5 のリングバッファの記録）:
   1. lease 切れで、lease タスク A が `_zp_unicast_failed` → `_z_reopen` を開始し、新しい接続を開く（成功）
   2. `_z_reopen` は、新しい lease タスク B と read タスクを起動してから、宣言を再送する
   3. 再送が `-100`（TX_FAILED）になる。ソケットの errno は `ENOTCONN`。`_z_reopen` は、失敗した宣言を `continue` で送り直し続ける（待ちなしのビジーループ）
   4. lease タスク B が、lease 切れか keepalive の送信の失敗を検知する。`_zp_unicast_failed` で、トランスポート（送信バッファと送信用の mutex）を片付ける
   5. 送り直しを続けている A が、片付けられたバッファに書いて assert する
3. 送信と片付けを排他する仕組みが無い。片付けは、送信用の mutex そのものを破棄する（ソース）
4. 再送の失敗のきっかけは、接続の直後にルータが TCP を閉じること。その時刻に、ルータは同じ ZID の古いトランスポートについて `Error syncing transport ... is closed` を記録していた（r4、r5 の 2 回とも）

**推定**

- ルータが新しい接続を閉じるのは、ボードが同じ ZID で再接続し、ルータ側で古いトランスポートの片付けが終わっていないため（ルータのソースは見ていない）
- publish し続けるサンプル（joy）で起きやすかったのは、publish でルータ側の処理が増え、古いトランスポートの片付けが遅れるため、かもしれない（未確認）
- lease 60 秒にしてから起きにくいのは、再接続そのものが減ったため。再接続のたびに、同じ条件（直後にルータが閉じる）がそろえば起きうる

**修正の候補（実装していない）**

1. zenoh-pico（fork）: `_z_reopen` で再送が失敗したら、同じ宣言を送り直し続けず、トランスポートを片付けて接続からやり直す（本家の main と同じ考え方）。少なくとも、ビジーループをやめる（待ちを入れる、回数を限る）
2. zenoh-pico（fork）: 新しい lease タスクの起動を、再送が終わった後にする（2 つの lease タスクが同時に `_zp_unicast_failed` と `_z_reopen` を走らせないようにする）
3. 本家の新しい版（再接続を作り直した版）への更新を検討する。fork の差分（rmw_zenoh 向けの修正）の移植が必要になるので、大きな変更
4. 本家への報告: 本家の main では構造が変わっているので、まず本家の版で再現するかを確かめてから

**未確認**

- ルータが新しい接続を閉じる理由（ルータのソースとログの詳細）
- 本家の main の版で、この abort が起きないか
- 修正の候補 1、2 で直るか
- `Interest ids cannot be re-used` との関係
- #26（Parameter の set でまれに abort する件）が同じ原因か

## Issue #42 へのコメント案 4（判断 2 の調査、投稿済み: https://github.com/yamati-kz/mrosz-test/issues/42#issuecomment-7721152016）

> 判断 2（再接続中の abort）を調査しました（2026-12-15、NUCLEO-H743ZI2 + orin、mturtle_teleop_joy、`CONFIG_MROS_Z_ZENOH_LEASE_MS=2000` で再接続を増やして再現）。調査用のビルドでは、`__assert_no_args` を `--wrap` で包んでスタックを出力し、zenoh-pico に RAM のリングバッファの記録を入れました。printk ではタイミングが変わって再現しなかったためです。
>
> **分かったこと（実機の記録とソース）**
>
> - assert するのは、main スレッドではなく **lease タスクのスレッド**です。場所は、`_z_reopen` の宣言の再送（session.c:287）→ `_z_wbuf_write` → `_z_svec_get` の `assert(i < v->_len)` です。
> - 流れ:
>   1. lease タスク A が `_z_reopen` で新しい接続を開きます（成功）。
>   2. 新しい lease タスク B と read タスクを起動してから、宣言を再送します。
>   3. 再送が `-100`（ソケットは `ENOTCONN`）で失敗します。`_z_reopen` は、同じ宣言を `continue` で待ちなしに送り直し続けます（r5 では計 61 万回）。
>   4. lease タスク B が、keepalive の送信の失敗などで `_zp_unicast_failed` を開始し、トランスポート（送信バッファと送信用の mutex）を片付けます。
>   5. 送り直しを続けている A が、片付けられたバッファに書いて assert します。
> - 再送が失敗するのは、接続の直後にルータが TCP を閉じるためです。その時刻に、rmw_zenohd は `Error syncing transport with peer <ボードの ZID>: Transport with peer ... is closed` を記録していました（2 回の abort の両方）。
> - 本家（eclipse-zenoh/zenoh-pico の main）の `_z_reopen` は状態機械に書き換えられていて、再送が失敗したらトランスポートを片付けて再接続中に戻ります（ビジーループしない）。
>
> **推定**
>
> - ボードが同じ ZID で再接続し、ルータ側で古いトランスポートの片付けが終わっていないために、新しい接続が閉じられると考えています。
>
> **修正の候補（未実装）**
>
> 1. fork の `_z_reopen` で、再送が失敗したら接続からやり直す（少なくともビジーループをやめる）。
> 2. 新しい lease タスクの起動を、再送の後にする。
> 3. 本家の新しい版への更新を検討する（fork の差分の移植が必要）。
>
> **未確認**: ルータが新しい接続を閉じる理由の詳細、本家の版での再現、修正の候補で直るか、#26 との関係。
>
> ログと調査用の差分: Lenovo の `~/mros-z_ws/notes_logs/reopen_assert_20261215/`（`zenoh_pico_debug.patch`）

## 修正の候補 1・2 を試す（2026-12-15 11:3x〜、依頼による）

- 11:3x コメント案 4 を #42 に投稿した（https://github.com/yamati-kz/mrosz-test/issues/42#issuecomment-7721152016）
- 変更は zenoh-pico（fork）の**作業ツリーだけ**（fork は他人のリポジトリで push できない。コミットもしない）。差分とログは `~/mros-z_ws/notes_logs/reopen_fix_20261215/`
- 判断: **候補 1 は単独では安全に作れない**
  - 候補 1 の「再送が失敗したら、トランスポートを片付けて接続からやり直す」には、`_z_reopen` がすでに起動した新しい lease タスク B を止める必要がある
  - B が `_zp_unicast_failed` で片付けを始めていると、二重の片付けか、待ち合いのデッドロックになる
  - 候補 2（lease タスクを再送の後に起動）があれば、再送の間は lease タスクが無い。そのため、自分の read タスクを止めて片付けるだけで済む
- そこで、次の 2 通りを試す（再現の条件は判断 2 の調査と同じ: lease 2 秒、購読者の出し入れ 40 回まで、zenoh-pico のログ付き）
  - **試験 A: 候補 2 だけ**（`fix2_only.patch`）。予想: assert は出ない。ただし、再送の失敗のビジーループからは抜けられず、止まったまま（publish が届かない）になるかもしれない
  - **試験 B: 候補 1 + 2**。予想: assert が出ず、接続からやり直して回復する
- 調査用の記録は、再送の失敗の回数を 10 万回ごとに出す `_Z_INFO`（`DIAG`）だけ（修正の一部ではない）。assert の包み（`__assert_no_args`）はサンプルに残した
- 11:4x 試験 A を開始（ファーム `fix2_only.elf`）
- 11:30〜11:47 **試験 A（候補 2 だけ）: assert は 0 回だったが、ボードが止まった。**
  - 購読者は 1〜11 回目の出し入れで毎回 100〜101 通を受信した。12〜40 回目は 0 通
  - lease 切れは 21 回。ボードのログは、起動から約 4 分 35 秒（publish 2700 回の表示）で途切れた。lease タスクのログも main スレッドの publish のログも、その後は出ていない。**ボード全体が止まっている**
  - 再送の失敗の `DIAG` は 0 回。予想した「再送のビジーループで止まる」ではない。何かが待ち合って止まった（デッドロック）可能性がある（原因は未調査）
  - ログ: `a1_fix2/`
- 11:4x 試験 B（候補 1 + 2、ファーム `fix1_fix2.elf`）を開始
- 11:47〜12:05 **試験 B（候補 1 + 2）1 回目: 合格。** 40 回の出し入れ（17 分）で、購読者は毎回 100〜101 通を受信した。assert は 0 回
  - lease 切れは 80 回。そのうち **10 回は宣言の再送が `-100` で失敗**した（`DIAG reopen: sending declarations failed (-100), reconnecting`）。修正前なら、ここでビジーループ → assert になりやすかった状況
  - その 10 回とも、トランスポートを片付けて接続からやり直し、回復した（その後の出し入れでも受信できている）。publish は 10200 回まで続いた
  - ログ: `b1_fix12/`
- 12:05 試験 B の 2 回目を開始（試験 A の停止が候補 2 によるものなら、B でも起きうるため）
- 12:05〜12:22 **試験 B の 2 回目: 合格。** 40 回の出し入れで、購読者は毎回 100〜101 通を受信。lease 切れ 80 回、再送の失敗からのやり直し 10 回、assert 0 回、止まることもなかった（ログ: `b2_fix12/`）
- 12:2x zenoh-pico の作業ツリーを元に戻した（変更なし）。差分は `fix2_only.patch`（試験 A）と `fix1_fix2.patch`（試験 B）に保存。ボードには試験 B のファーム（lease 2 秒の調査用）が入ったまま

### 候補 1・2 の試験のまとめ

| 試験 | 変更 | 出し入れ | lease 切れ | 再送の失敗 | assert | 受信 |
|---|---|---|---|---|---|---|
| 修正前（r1、r2、r4、r5） | なし | 1〜28 回で停止 | 13 回など | 調べた回はビジーループ | **4 回とも発生**（23 秒〜12 分） | abort まで |
| A | 候補 2 だけ | 40 回 | 21 回 | DIAG 0 回 | 0 回 | **12 回目から 0 通（ボード全体が停止）** |
| B 1 回目 | 候補 1 + 2 | 40 回 | 80 回 | 10 回（すべてやり直して回復） | 0 回 | 40 回とも 100〜101 通 |
| B 2 回目 | 候補 1 + 2 | 40 回 | 80 回 | 10 回（同上） | 0 回 | 40 回とも 100〜101 通 |

**確認済み（実機、lease 2 秒で再接続を増やした条件）**

- 候補 1 + 2 で、34 分（出し入れ 80 回、lease 切れ 160 回、再送の失敗 20 回）、assert も停止もなく、受信が続いた。修正前は、同じ条件で 4 回とも 23 秒〜12 分で assert した
- 再送の失敗は、修正後も起きている（34 分で 20 回）。候補 1 のやり直しで回復している

**未確認・注意**

- 試験 A（候補 2 だけ）でボード全体が止まった原因は調べていない。推定: 再送の間は lease タスクがいないので、ソケットの send がブロックすると断ち切る役がいなくなる。送信用の mutex を持ったまま止まり、main の publish も止まる。B で起きなかったのは、たまたまかもしれない（B も候補 2 を含む）
- main スレッドの publish とトランスポートの片付けの間の競合（送信と片付けを排他する仕組みが無いこと）は、どちらの候補でも直していない。今回は起きなかった
- 既定の lease 60 秒での長時間の動作、他のサンプル、ルータの停止・再起動の試験は、修正後の版ではしていない
- fork（takasehideki/zenoh-pico）は push できないので、取り込むには fork の持ち主への提案か、自分たちの fork が必要（判断が必要）

## Issue #42 へのコメント案 5（候補 1・2 の試験、投稿済み: https://github.com/yamati-kz/mrosz-test/issues/42#issuecomment-7723161016）

> 判断 2 の修正の候補を、zenoh-pico（fork）の作業ツリーで試しました（2026-12-15、NUCLEO-H743ZI2 + orin、mturtle_teleop_joy、`CONFIG_MROS_Z_ZENOH_LEASE_MS=2000` で再接続を増やした条件、購読者の出し入れ 40 回 × 17 分）。fork には push していません。
>
> - 候補 1: `_z_reopen` で宣言の再送が失敗したら、同じ宣言を送り直し続けず、トランスポートを片付けて接続からやり直す
> - 候補 2: `_z_reopen` の新しい lease タスクの起動を、再送の後にする
>
> 候補 1 は単独では安全に作れません。片付けるときに、すでに起動した lease タスクと競合するためです。そこで「候補 2 だけ」と「候補 1 + 2」を試しました。
>
> | 試験 | assert | 受信 |
> |---|---|---|
> | 修正前（4 回） | 4 回とも発生（23 秒〜12 分） | abort まで |
> | 候補 2 だけ | 0 回 | 12 回目の出し入れからボード全体が停止（原因は未調査） |
> | 候補 1 + 2（2 回、計 34 分） | 0 回 | 80 回の出し入れすべてで 10 Hz 受信。lease 切れ 160 回、再送の失敗 20 回はすべて接続からやり直して回復 |
>
> **未確認**
>
> - 候補 2 だけで止まった原因。候補 1 + 2 にも同じ危険が残っている可能性があります。
> - 送信（main の publish）と片付けの競合は、どちらの候補でも直していません。
> - 既定の lease 60 秒での長時間の動作、ほかのサンプル、ルータの停止・再起動の試験。
>
> fork の持ち主に提案するか、自分たちで fork を持つかの判断が必要です。差分: Lenovo の `~/mros-z_ws/notes_logs/reopen_fix_20261215/fix1_fix2.patch`

## fork の持ち主への提案資料（2026-12-15 12:4x、依頼による）

- 12:3x コメント案 5 を #42 に投稿した（https://github.com/yamati-kz/mrosz-test/issues/42#issuecomment-7723161016）
- fork の状況:
  - takasehideki/zenoh-pico は **Issue が無効**。mros-z が使うコミット 1193d97a は `1.8.0_patch` ブランチの先頭
  - そのため、提案は `1.8.0_patch` への PR の本文の形にした
- 分かったこと:
  - 本家の zenoh-pico は **1.9.0 で再接続を作り直していた**。`_z_client_reopen_task_fn` では、再送が失敗するとトランスポートを片付けて再接続中に戻る。ほかのタスクは、再送が成功してから再開する。つまり、候補 1 + 2 は、本家 1.9.0 の振る舞いを 1.8.0 に移したものに当たる（本家 1.8.0 は fork と同じビジーループ）
  - fork の `cqif-zephyr-1.10.1` ブランチ（2026-10-08）は、本家の作り直しを含む。lease の Kconfig（`CONFIG_ZENOH_PICO_TRANSPORT_LEASE`）もある
- 作ったもの（`~/mros-z_ws/notes_logs/reopen_fix_20261215/proposal/`）:
  - `proposal.md`: 英語。内容は、概要、環境、見つけた経緯、原因（実機の記録）、変更、試験の結果、制限、質問（1.8.0_patch に入れてもらえるか／mROS Z は cqif-zephyr-1.10.1 に移るべきか）
  - `0001-fix-session-do-not-spin-in-_z_reopen-when-re-sending.patch`: 1193d97a に当てる `git format-patch` の形。試験 B の差分から、調査用の `_Z_INFO` の 1 行を除き、コメントを整えたもの
    - ビルドが警告なしで通ることは確認した。この形での実機の試験はしていない（proposal.md にそう書いた）
  - `zenoh-pico/`: 上のコミットを作ったローカルのクローン（`--shared`）
- 提出はしていない。PR を出すには、yamati-kz で fork をさらに fork する必要がある（外部への操作なので、判断を待つ）
- 13:16 PR は出さない（依頼による）。fork の fork も作らない。提案資料はローカルに置いたまま

## 本家の新しい版（zenoh-pico 1.10.x）に移る案の調査（2026-12-15 13:xx〜、依頼による）

- ブランチ: `investigate/zenoh-pico-upgrade`（origin/main の 3f081af から）。ログは `~/mros-z_ws/notes_logs/zenoh_pico_upgrade_20261215/`
- **注意: 調査中は、zenoh-pico のモジュール（`~/mros-z_ws/modules/lib/zenoh-pico`）を本家の 1.10.2（6a881c21）に切り替えている。** 終わったら 1193d97a に戻す（`git -C ~/mros-z_ws/modules/lib/zenoh-pico checkout 1193d97a`、または `west update`）

### 版の状況

- 本家のリリース: 1.8.0（2026-03-13）、1.9.0（04-13）、1.10.0（08-14）、1.10.1（09-07）、**1.10.2（10-28、最新）**
- **ルータ側**: orin の rmw_zenoh_cpp 0.2.13 は、zenoh-c **1.10.1** を使っている（`/opt/ros/jazzy/opt` の `zenohc.pc`）。ボードを 1.10.x にすると、ルータと版がそろう
- **fork の差分**: fork の `1.8.0_patch` が本家 1.8.0 に足しているのは **1 コミットだけ**（1193d97a「fix(zephyr): reuse task stack slots for pthread tasks」）
  - 内容: 再接続のたびにタスクのスタックの枠を使い捨てていて、枠を使い切ると範囲外のスタックを使ってしまう問題の修正
  - **本家 1.10.2 の `src/system/zephyr/system.c` にも、同じ趣旨の修正が入っている**（`thread_stack_in_use[]`、`_z_zephyr_task_release_stack()`）
- **再接続中の abort（#42 の判断 2）**: 本家 1.9.0 で再接続が作り直され、ビジーループは無くなっている（前の節）

### 1.10.2 でのビルド（調査用の変更）

- **lease の仕組み**: 1.10.2 では `include/zenoh-pico/config.h` が無くなり、ビルド時に Kconfig から生成する。lease も Kconfig `CONFIG_ZENOH_PICO_TRANSPORT_LEASE`（既定 10000）で設定できる。mROS Z の生成ヘッダの仕組み（#43）は要らなくなる
  - 調査用に、mROS Z の `CMakeLists.txt` を、`config.h` が無ければ生成ヘッダの仕組みを飛ばすように変えた（このブランチだけ）
- **機能の既定**: 1.10.2 の Zephyr 用 Kconfig では、1.8.0 の `config.h` で有効だった機能のうち **12 個が既定で無効**
  - 対象: AUTO_RECONNECT、BATCHING、ENCODING_VALUES、FRAGMENTATION、INTEREST、LIVELINESS、MATCHING、MULTICAST_TRANSPORT、SESSION_CHECK、TCP_NODELAY、UNICAST_PEER、UNICAST_TRANSPORT
  - そのままでは、liveliness の API と `z_encoding_application_cdr` が見つからずビルドできない
  - これらを有効にする設定ファイル `zenoh_1_10.conf`（＋ lease 60000）を `-DEXTRA_CONF_FILE` で渡すと、pub_string のビルドが**警告 0 で通った**。生成された設定の機能は 1.8.0 とすべて同じになった（違いは、1.10 で無くなった `Z_FEATURE_PERIODIC_TASKS` だけ）
  - **mROS Z の C のコードは変更なしでビルドできた**（API の変更による修正は不要だった。pub_string の時点）
- 13:4x **全 23 サンプル（CI と同じ一覧）を 1.10.2 でビルド: 23 個ともビルドが通った**（`build_all_1.10.2.txt`）
  - 警告は 22 サンプルで 0 件。cpp_check の 14 件は、zenoh-pico を使わないサンプルに `zenoh_1_10.conf` を渡したための Kconfig の警告で、試し方によるもの
  - サイズ（pub_string、lease 60000）: FLASH は 1.8.0 の 220,520 B → 1.10.2 の 226,340 B（+5.8 KB、+2.6%）。RAM は 326,780 B で同じ
- 13:5x 実機の試験を開始:
  1. 基本の動作: pub_string、mturtle_teleop、client_add_two_ints を各 120 秒。前回の lease の比較と同じ相手・同じ操作（`hw_basic.sh`）
  2. #42 の abort の再現試験: joy（assert の包み付き）、lease 2 秒、出し入れ 40 回（`joy_1.10.2_lease2000.elf`）
- 14:05〜14:12 **基本の動作（1.10.2、lease 60000）: 3 サンプルとも合格、1.8.0 と同等**（ログ: `hw_<sample>/`）

  | サンプル | 1.10.2 | 1.8.0（前回、lease 60000） |
  |---|---|---|
  | pub_string（`ros2 topic echo`） | publish 123、受信 120 | publish 125、受信 121 |
  | mturtle_teleop（turtlesim、キー 4 回） | Twist 32、cmd_vel 33 行、`TURTLE MOVED` | 同じ |
  | client_add_two_ints（`add_two_ints_server`） | 成功 121、失敗 0 | 成功 122、失敗 0 |

  - 数の小さな違いは、接続までの時間の差（どちらも ros2 側の起動前の分を受け取れていない）
  - どれも、ボードの接続は 2 分間 1 本のまま（「2 本」は、書き込み直後に前のファームの古い接続が残っていたもの）。abort・エラーなし
- 14:1x #42 の abort の再現試験（1.10.2、lease 2 秒）を開始（`repro_up.sh 40 joy_repro`）
- 14:12〜14:29 **#42 の abort の再現試験（1.10.2、lease 2 秒、出し入れ 40 回）: abort 0 回、40 回とも 100〜101 通を受信**（ログ: `joy_repro/`）
  - ただし、切れ方が 1.8.0 と違った: lease 切れ（`expired`）は 0 回で、代わりに `Send keep alive failed.` が 101 回（約 22〜25 秒ごとに、2 秒おきに 2〜3 回続けて）。ルータが先に TCP を閉じていて、keepalive の送信の失敗で検知している。再接続の直後にまた切られることがある（1.8.0 で abort の引き金になっていたのと同じ状況）が、101 回とも回復した
  - 1.10.2 の lease の判定（`src/transport/unicast/lease.c`）は、1.8.0 と同じ「lease の周期ごとに受信の有無を見る」形。タスクは executor（future）の上で動き、再接続中（`_Z_TRANSPORT_STATE_RECONNECTING`）は lease と keepalive のタスクが休む
  - なぜ 1.10.2 ではルータが先に閉じるのかは調べていない。lease 2 秒は再現を速めるための人工的な条件なので、1.8.0 と単純には比べられない
- 14:3x 実際の使い方に近い条件の試験を開始: 1.10.2 + lease 60 秒で、rmw_zenohd を SIGSTOP で 130 秒止めて再起動する × 5（`cut130.sh`、joy、zenoh-pico のログ付き）
- 14:32〜14:47 **ルータを止める試験（1.10.2、lease 60 秒、SIGSTOP 130 秒 × 5）: 5 回とも再接続し、その後の購読者は 20 秒で 200〜201 通を受信。abort 0 回**（ログ: `cut130/`）
  - **ただし 1.8.0 と大きく違った**:
    - ルータが止まっている 130 秒の間に、**lease で 1 回も切れなかった**（1.8.0 では 5 回とも、SIGSTOP の 83〜103 秒後に lease で切れた）
    - 切断に気づいたのは、SIGKILL の約 20 秒後の `Send keep alive failed.`。1.8.0 では数秒だった
    - 再接続も、SIGKILL から約 21 秒かかった（ルータが戻った後）
  - 推定（未確認）: 1.10.2 では lease・keepalive・read のタスクが executor の上で動く。ルータが読まない間に、TCP の送信（10 Hz の publish か keepalive）がブロックして、lease の判定が回らないのかもしれない
  - 意味: ルータが応答しないまま TCP が切れない状況（ルータのハング、**ネットワークケーブルが抜けたとき**も同じ）で、1.10.2 は lease で気づけない可能性がある。TCP の再送のタイムアウトまで待つことになる
- 14:4x zenoh-pico のモジュールを 1193d97a に戻した（作業ツリーの変更なし）。orin の rmw_zenohd は active（MainPID 118265、NRestarts=21）。ボードには 1.10.2 の joy（lease 60 秒）が入ったまま

### 本家の新しい版に移る案のまとめ

**確認済み**

1. fork の唯一の修正（スタックの枠の再利用）と同じ趣旨の修正は、本家 1.10.2 に入っている（ソース）
2. 本家 1.10.2 で、mROS Z の C/C++ のコードは**変更なしで全 23 サンプルがビルドできる**（必要なのは、Kconfig で 12 個の機能を有効にすることと、lease の設定の仕方の変更だけ）。FLASH は +5.8 KB（+2.6%）、RAM は同じ
3. ルータ側（rmw_zenoh 0.2.13）は zenoh-c 1.10.1。1.10.2 にすると版がそろう
4. 実機（1.10.2、H743 + orin）:
   - pub_string、mturtle_teleop、client_add_two_ints は 1.8.0 と同等に動いた
   - #42 の再現試験（lease 2 秒、40 回の出し入れ、再接続 101 回）で abort 0 回
   - ルータの停止（130 秒 × 5）からも 5 回とも回復し、abort 0 回

**未確認・リスク**

- **ルータが応答しないまま TCP が切れないとき、lease で切れなかった（130 秒）**（1.8.0 では切れた）。ケーブルが抜けたときなどに、切断に気づくのが大きく遅れる可能性がある。原因は未調査
- 強制終了の後の再接続が約 20 秒と、1.8.0（数秒）より遅い
- lease 2 秒の条件では、1.8.0 と切れ方が違った（ルータが先に閉じる）。理由は未調査
- 試したのは 3 サンプルの基本の動作と joy だけ。Action、Service Server、大きなメッセージ（fragmentation）、画像、長時間の動作は、1.10.2 では試していない
- fork の `cqif-zephyr-1.10.1` ブランチとの違い（本家 1.10.2 にない修正があるか）は見ていない

**移る場合の作業（案）**

1. west.yml: zenoh-pico を本家 eclipse-zenoh/zenoh-pico の 1.10.2 にする（fork が要らなくなる）。または fork の `cqif-zephyr-1.10.1`
2. mROS Z の Kconfig で、必要な 12 個の機能を `select` で有効にする（サンプルごとの prj.conf に書かずに済むように）
3. lease: #43 の生成ヘッダの仕組みを外し、`CONFIG_ZENOH_PICO_TRANSPORT_LEASE=60000` にする（`CONFIG_MROS_Z_ZENOH_LEASE_MS` から渡す方法は要検討。int は `select` できない）
4. 上の未確認の項目（特に、応答しないルータを lease で検知できない件）を調べてから移るのが安全

## 応答しないルータを lease で検知できない件の調査（1.10.2、2026-12-15 15:xx〜、依頼による）

- zenoh-pico のモジュールを、再び 1.10.2 に切り替えた（終わったら 1193d97a に戻す）
- ソースで分かったこと:
  - 1.10.2 では、keepalive・lease・read の 3 つのタスクが、**同じ executor（バックグラウンドのスレッド）の上の future** として動く（`_zp_start_transport_tasks`、session.c:745〜）。1.8.0 は、lease タスク（keepalive も兼ねる）と read タスクがそれぞれ専用のスレッドだった
  - lease の判定（`_zp_unicast_lease_task_fn`）は、1.8.0 と同じく「lease の周期ごとに `_received` を見る」。`_received` が立つのは、ルータからのメッセージを処理したときだけ（read.c:50、rx.c:88）
- 前回の 130 秒の試験のログ（`cut130/mcu.log`）の読み直し:
  - ルータを止めていた最初の約 124 秒の間、main の publish は止まらずに続いていた
  - publish が止まったのは、14:34:05 ごろ（TCP の送信バッファが一杯になったと推定）から再接続（14:34:31）までの約 27 秒だけ
  - → 「送信がブロックして lease の判定が回らない」だけでは、最初の 120 秒を説明できない
- 次の手: lease と keepalive のタスクが動くたびに、時刻と `_received`・`_transmitted`・lease の値を printk で出す（20〜60 秒に 1 回なので、タイミングへの影響は小さい）。受信を処理したときも出す（差分 `lease_debug.patch`）。130 秒止める試験を 2 回（`cut130_dbg/`）
- 15:16〜15:22 **計測 1（`cut130_dbg/`、130 秒 × 2）: keepalive と lease のタスクが、ルータを強制終了した瞬間にしか動いていなかった**
  - `keepalive_fn` と `lease_fn` の printk が出たのは 2 回だけ。ボードの起動からの時刻で 151 秒と 340 秒で、その差（189 秒）は 2 回の SIGKILL の間隔（188 秒）とほぼ同じ
  - ルータを止めている間だけでなく、**ルータがふつうに動いている間（再接続後の約 170 秒）も、keepalive（20 秒ごとのはず）と lease（60 秒ごとのはず）は一度も動いていない**
  - read タスクの受信（`rx`）は、ルータからのデータ（約 25〜30 秒ごと）のたびに出ている
  - 1 回目の SIGKILL の後: `keepalive_fn` → `lease_fn`（received=1）→ 20 秒後の時刻の `keepalive_fn`（transmitted=0）→ `Send keep alive failed.` が、ほぼ同時に出た。止まっていたタスクが、TCP が切れた時点でまとめて動いたように見える
- ソースの確認:
  - executor のスケジュール（`src/runtime/executor.c` の `_z_executor_get_next_fut`）は、起床時刻を過ぎたタスクを実行待ちに入れる作りで、問題は見当たらない
  - Zephyr 向けの時刻の関数（`z_clock_now` は `clock_gettime(CLOCK_MONOTONIC)`）も問題なし
  - TCP の受信のタイムアウト（`SO_RCVTIMEO` 100 ms）は、`tcp_zephyr.c` の 65 行で設定している。受信の経路にも、明らかにブロックする箇所はない
- 仮説: executor は 1 つのスレッドでタスクを順に実行するので、どれか 1 つのタスクの関数が戻らないと、ほかのタスクの番が来ない。read タスクの受信（または送信）が、タイムアウトせずにブロックしているのではないか
- 計測 2（`cut130_dbg2/`、130 秒 × 1）: read タスクが 100 回呼ばれるごとに時刻を出す。executor でタスクの関数 1 回の実行に 2 秒以上かかったら、関数のアドレスとかかった時間を出す（差分 `lease_debug2.patch`）
  - 関数のアドレス: `_zp_unicast_read_task_fn` = 0x0801dccc、`_zp_unicast_lease_task_fn` = 0x0801d930、`_zp_unicast_keep_alive_task_fn` = 0x0801da80
- 15:24〜15:28 **計測 2（`cut130_dbg2/`）: 受信のタイムアウト（100 ms）が効いていなかった**
  - **最初の接続の間**: read タスクは、起動から 171 秒で約 318 万回呼ばれていた（毎秒約 1 万 8 千回）。受信がすぐ戻って空回りしている（100 ms のタイムアウトで待っていない）
    - この間の printk は、read の大量の出力でログが捨てられ、keepalive と lease が動いていたかは見えなかった
  - **再接続の後**: read タスクの 1 回の実行に **12,851 ms と 23,964 ms** かかっていた（executor の計測）。受信が、データが来るまでブロックしている（ルータのデータは約 25〜30 秒ごと）
    - この間、同じスレッドの keepalive と lease は番が来ない → **ルータが黙ると、TCP が切れるまで read が戻らず、lease の判定が回らない**ことを直接説明する
  - SIGKILL（TCP の切断）の直後に、止まっていた keepalive が動いて `Send keep alive failed.` → 再接続、という順も合う
- 計測 3（`cut130_dbg3/`）: 受信の戻り値・errno・かかった時間を数える（1 秒以上かかった呼び出しと、20 万回ごとに出す）。TCP を開いたときのソケットのフラグ（O_NONBLOCK）も出す。read の printk は 20 万回ごとに間引く（差分 `lease_debug3.patch`）
- 15:29〜15:33 **計測 3（`cut130_dbg3/`）: 受信のタイムアウトが効かない理由が分かった**
  - 最初の接続の間: `recv()` は約 250 万回、**すぐに 0 を返していた**（エラー -1 は 0 回、実データは 5 回 = ルータの keepalive）。接続は生きているので、受信バッファの空きが 0 で長さ 0 の `recv()` を繰り返している可能性がある（未確認）
  - 再接続の後: 新しいソケット（フラグ 0 = ブロッキング）で、`recv()` が **12.8 秒と 24.1 秒ブロックした**
  - **原因**: mROS Z の設定では、Zephyr の `CONFIG_NET_CONTEXT_RCVTIMEO` が無効。この場合 Zephyr の `setsockopt(SO_RCVTIMEO)` は `ENOPROTOOPT` で失敗する（`zephyr/subsys/net/lib/sockets/sockets_inet.c` の 2438 行と 2942 行）。zenoh-pico 1.10.2 の `tcp_zephyr.c` は、この失敗を**記録するだけで無視する**（コメント「Zephyr may reject this option depending on the network stack configuration.」）。そのため、受信のタイムアウトが無いブロッキングのソケットになる
  - **1.8.0 でも同じ**だった: 1.8.0 の `network.c` にも「FIXME: setting the setsockopt is consistently failing」とあり、失敗を無視している。つまり、受信のタイムアウトは 1.8.0 でも効いていなかった
  - 1.8.0 で問題にならなかったのは、lease タスク（keepalive も兼ねる）が専用のスレッドだったから。1.10.2 では、read・keepalive・lease が同じ executor のスレッドで順に動くので、read がブロックすると lease の判定が回らない
- 15:3x 直し方の候補を試す: Zephyr の `CONFIG_NET_CONTEXT_RCVTIMEO=y` を足して（`rcvtimeo.conf`）、130 秒止める試験を 2 回（`cut130_rcvtimeo/`、計測用の printk は残したまま）
- 15:35〜15:41 **`CONFIG_NET_CONTEXT_RCVTIMEO=y` を足すと、ルータが黙っても lease で検知できた（`cut130_rcvtimeo/`、130 秒 × 2、実機で確認）**
  - keepalive が 20 秒ごと、lease の判定が 60 秒ごとに、ふつうに動くようになった（接続の間も、ルータを止めている間も）
  - lease 切れ（`Closing session because it has expired after 60000ms`）は、ルータを止めてから **104 秒後（1 回目）と 83 秒後（2 回目）**。1.8.0 の 130 秒試験（83〜103 秒）と同じ範囲
  - lease 切れの後は、ルータが止まったままの間、約 11 秒ごとに接続を試し直していた（1 回の試みが 10 秒で時間切れ）
  - SIGKILL の後、ルータが戻ってから **2〜8 秒で再接続**した。その後の 35 秒の購読は 10 Hz で抜けなし（n=200、max_gap 101 ms）
  - abort 0、zenoh のエラー行 0
  - 気になる点（未調査）: 再接続を試している間、古い fd の `recv()` が `ECONNRESET`（errno 104）を返し続け、約 10 秒で 100 万回以上空回りしていた。動作には影響していないが、CPU を使い続ける
- **まとめ**
  - 確認済み（実機）: 1.10.2 で lease が効かなかった原因は、受信のタイムアウトが無効なことによる read タスクのブロック。Zephyr の `CONFIG_NET_CONTEXT_RCVTIMEO=y` で直り、130 秒の停止を 2 回とも lease で検知して、再接続できた
  - 確認済み（ソース）: 1.8.0 でも `setsockopt(SO_RCVTIMEO)` は同じ理由で失敗していて、zenoh-pico はそれを無視している。1.8.0 では lease が専用スレッドなので、影響が出なかった
  - 推定: 1.8.0 で接続中に `recv()` が長さ 0 ですぐ戻り続けていた（計測 3 の約 250 万回）のも、この設定が無いことと関係があるかもしれない。CPU を空回りで使っている可能性がある（未確認）
  - 未確認: 1.8.0 に `CONFIG_NET_CONTEXT_RCVTIMEO=y` を足した場合の動き（ほかのサンプルへの影響も含む）。1.10.2 に移る場合は、mROS Z の Kconfig か `prj.conf` で有効にする必要がある
- 後片付け: zenoh-pico の計測用の変更（`lease_debug3_final.patch` に保存）を戻し、モジュールを 1193d97a に戻した。orin の rmw_zenohd は active（NRestarts=27、設定は変えていない）

## 1.8.0 に `CONFIG_NET_CONTEXT_RCVTIMEO=y` を足す試験（2026-12-15）

- 依頼: 「1.8.0 に RCVTIMEO を足して試して」。zenoh-pico は今のまま（fork の 1193d97a）、lease 60000。ログと手順は `~/mros-z_ws/notes_logs/rcvtimeo_180_20261215/`
- 試験 1（`run_dbg.sh`）: mturtle_teleop_joy に recv の計数（10 秒ごとの呼び出し回数、戻り値の内訳、1 秒以上かかった呼び出し。`recv_count.patch`）を入れて、rmw_zenohd を SIGSTOP で 130 秒止める。RCVTIMEO なしで 1 回（`cut130_off/`）、ありで 5 回（`cut130_on/`）
- 試験 2: 計数を外し、RCVTIMEO ありで pub_string・mturtle_teleop・client_add_two_ints を各 120 秒動かし、#43 のとき（`fix_lease_20261215/s4_*_60000`）と比べる
  - サイズ（pub_string）: FLASH 220,520 → 220,656 B（+136）、RAM 326,780 → 326,908 B（+128）
- **試験 1 の結果（実機で確認、15:45〜16:03）**
  - RCVTIMEO なし（1 回）: 再接続の後の `recv()` は、データが来るまでブロックしていた（ルータを止めている間は 149.7 秒、ふだんは 13〜24 秒）。lease は専用スレッドなので、ルータを止めてから 103 秒で lease 切れを検知し、SIGKILL の 6 秒後に再接続した（#43 のときと同じ）
    - 1.10.2 で見た「長さ 0 ですぐ戻る `recv()` の空回り」は、1.8.0 では出なかった（10 秒あたりの呼び出しは 1〜6 回）。あの空回りは 1.10.2 だけのもの
  - RCVTIMEO あり（5 回）: `recv()` は、データが無いと **100 ms で `EAGAIN`（errno 11）を返す**ようになった（10 秒あたり約 100 回、200 ms 以上かかった呼び出しは 0 回）。zenoh-pico はこれをエラーにせず、読み直している（zenoh のエラー行 0）
    - lease 切れ: ルータを止めてから 103、83、84、83、83 秒（5 回とも検知）
    - 再接続: SIGKILL の約 5 秒後（5 回とも）。その後の 20 秒の購読は 10 Hz で抜けなし（max_gap 100〜101 ms）
    - abort 0
- **試験 2 の結果（実機で確認、計数なし、各 120 秒）**: #43 のときと同じ動き

  | サンプル | RCVTIMEO あり | #43 のとき（なし） |
  |---|---|---|
  | pub_string | publish 123、orin で受信 120 | 125、121 |
  | mturtle_teleop | Twist 32、orin の cmd_vel 33 行、TURTLE MOVED | 32、33、TURTLE MOVED |
  | client_add_two_ints | 応答 121（失敗 0） | 122（失敗 0） |

- **まとめ**
  - 確認済み（実機）: 1.8.0 に `CONFIG_NET_CONTEXT_RCVTIMEO=y` を足しても、lease の検知・再接続・3 サンプルの動きは変わらない。悪い影響は見つからなかった。受信は 100 ms ごとに戻るようになる
  - 1.8.0 では、足さなくても lease は効く（lease が専用スレッドのため）。足す利点は、1.10.2 に移るときに必須になる設定を、先に入れて確かめておけること
  - 未確認: ほかの 20 サンプル（特に大きなメッセージの pub_image、pub_long_string_sub_crc）、長時間（10 分以上）の動作

## 全サンプルを RCVTIMEO ありで試す（2026-12-15、移行に向けて）

- 依頼: 「残りのサンプルも RCVTIMEO ありで試して！1.10.2に移行したい！」
- 道具: `~/mros-z_ws/notes_logs/rcvtimeo_180_20261215/all_samples.sh`。`tools/hw_test.sh` で 23 サンプルを 1 本ずつ、ビルド・書き込み・判定する。相手役は orin の `ros2 topic echo / pub`、`topic_tools relay`、`ros2 service call`、`ros2 action send_goal`、demo の add_two_ints_server、minimal_action_server、turtlesim、`host/` のスクリプト。判定はマイコンのログと、相手役の出力（受信・`SUCCEEDED`・`sum=5`・`TURTLE MOVED` など）の両方
  - 最初の実行では、ループの中の ssh が標準入力（サンプルの表）を読んでしまい、1 本目で止まった。表を別の fd から読むように直して、2 本目から回し直した
- **1.8.0（1193d97a）+ `CONFIG_NET_CONTEXT_RCVTIMEO=y`: 23 サンプルすべて PASS（実機で確認、16:24〜）**。結果は `all_v180/result.tsv`
- **1.10.2（6a881c21）+ `zenoh_1_10.conf` + RCVTIMEO: 23 サンプル中 22 が PASS、action_client_fibonacci が 1 回 FAIL（実機で確認、17:0x〜）**。結果は `all_v1102/result.tsv`
  - FAIL の中身: 最初の goal に応答が無く（`no response to send_goal`）、`passed 0, failed 1` で判定の時間（140 秒）に「failed 0」の行が出なかった。2 回目以降の goal は 13 回すべて成功。orin のサーバのログに、最初の goal は届いていない
  - 相手役（action server）は、書き込みの 1 秒後に起動する。ボードが最初の goal を送るときに、サーバがまだ準備できていない「起動の競争」と考えられる（推定）
  - 再試験 1: サーバを先に起動して 10 秒待ってから、ボードを 3 回リセット → 3 回とも `passed 5, failed 0`（`ac_v1102_prestart/`）
  - 再試験 2: 最初と同じ条件（サーバとボードをほぼ同時に起動）で 2 回 → 2 回とも PASS、`no response` 0 回（`all_v1102_ac1/`、`all_v1102_ac2/`）。FAIL は再現しなかった
  - 参考: client_add_two_ints も、最初の 1 回だけ `call failed` になる。これは 1.8.0 でも同じで、同じく起動の競争と考えられる（判定は PASS）
  - 未確認: 起動の競争で 1.10.2 のほうが失敗しやすいかどうか（1.10.2 で 3 回中 1 回、1.8.0 で 1 回中 0 回で、比べるには回数が足りない）
  - サイズ（pub_string）: FLASH 220,656 → 226,468 B（+5.8 KB）、RAM 326,908 B（同じ）
- 後片付け: zenoh-pico を 1193d97a に戻した。orin の rmw_zenohd は active、試験で起動したプログラムは残っていない

## zenoh-pico 1.10.2 への移行（2026-12-15、ブランチ feature/zenoh-pico-1.10.2）

- 依頼: 「その内容で移行の PR まで進めて！fork の持ち主への提案資料（1.8.0_patch への修正は不要になるけれども1.8.0を使う際には有益なのでなにかの形で残したい」
- ブランチは `investigate/zenoh-pico-upgrade`（調査の NOTES を含む）から作った
- 変更:
  - `west.yml`: zenoh-pico を本家 eclipse-zenoh/zenoh-pico の 1.10.2（6a881c21）に
  - `Kconfig`: `MROS_Z` が、1.10.2 で既定が無効の 12 の機能と `NET_CONTEXT_RCVTIMEO` を `select` する。`ZENOH_PICO_TRANSPORT_LEASE` の既定を `MROS_Z_ZENOH_LEASE_MS` にする（mros-z の Kconfig の末尾で、同じ名前の項目に default を足す）
    - 判断: 機能は 23 の prj.conf に書くのでなく、Kconfig の `select` にした。rmw_zenoh と話すのに要る機能なので、サンプルごとに書き忘れる余地をなくすため
    - 判断: `CONFIG_MROS_Z_ZENOH_LEASE_MS` は残した（#43 からの使い方を変えない）
  - `CMakeLists.txt`: 1.8.0 用の `zenoh_generic_config.h` の生成を外し、2 つの lease の値が違えばビルドを止める確認だけにした
  - 23 の `prj.conf` の参照先の URL を 1.10.2 に
  - `patches/zenoh-pico-1.8.0/`（削除して [#83](https://github.com/yamati-kz/mrosz-test/issues/83) に移動）: 1.8.0 向けの修正（`_z_reopen` の patch）、fork の持ち主への提案文（英語、未提出）、1.8.0 に戻す場合の注意（日本語）
  - README: 版の表、lease の節（しくみ、RCVTIMEO、1.10.2 の実機の結果）
- 確認（PC）:
  - pub_string をビルド → `CONFIG_ZENOH_PICO_TRANSPORT_LEASE=60000`、12 の機能と `CONFIG_NET_CONTEXT_RCVTIMEO=y` が有効。警告 0
  - `-DCONFIG_MROS_Z_ZENOH_LEASE_MS=30000` → zenoh-pico の lease も 30000。`-DCONFIG_ZENOH_PICO_TRANSPORT_LEASE=20000` だけを指定 → 意図どおりビルドが止まる
  - `sh tests/host/run.sh` 合格、`tests/zephyr/c_api` のビルド成功（警告 0）
- 実機（このブランチの設定のまま、追加の conf なし）: 実行中（`~/mros-z_ws/notes_logs/migrate_1102_20261215/`）
- 18:0x〜18:38 **実機（このブランチの設定のまま、追加の conf なし）**（`~/mros-z_ws/notes_logs/migrate_1102_20261215/`）
  - 23 サンプル（`all_branch/`）: 22 本 PASS、action_client_fibonacci が FAIL（最初の goal だけ `no response to send_goal`、その後 13 回成功）
  - lease 2000 で購読者の出し入れ 40 回（`joy_repro/`、`CONFIG_ZENOH_PICO_TRANSPORT_LEASE=2000`、RCVTIMEO あり）: `abort()` 0 回、40 回とも 20 秒で 99〜101 通
  - rmw_zenohd を 130 秒 SIGSTOP → SIGKILL × 3（`cut130/`）: lease 切れは止めてから 109、84、84 秒後（3 回とも検知）。SIGKILL から 8〜11 秒でボードの接続が戻り、購読は 10 Hz で抜けなし。abort 0、zenoh のエラー行 0
  - CI（run 49499907526）: success
- 18:4x〜19:03 **action_client_fibonacci の最初の goal の失敗を調べた**
  - 時刻付きで単独に 12 回（相手役のサーバを書き込みの 1 秒後に起動）: 12 回とも最初の goal が成功（`ac_timing/`、`ac_timing2/`）
    - 最初の 4 回は、終わりにサーバを止めた後の goal の `no response` を数えてしまい、失敗に見えた（スクリプトの誤り。最初の結果の行で判定するように直した）
  - 失敗したのは 23 本を続けて回したとき（2 回）で、どちらも直前が ros2_action_server_not_composable（ボードが `/fibonacci` の Action Server）だった
  - 仮説: 書き込みでボードをリセットすると、ルータは古いセッション（とその Server）を lease 切れか TCP の切断に気づくまで残す。新しいボードの Client は、古い Server を見つけて最初の goal を送り、返事が来ない
  - 確かめ方（`ac_stale.sh`）: ボードを Action Server のファームにして 20 秒（orin の `ros2 action list` に `/fibonacci` が出る）→ Client のファームに書き換えて、orin のサーバを起動
    - 1.10.2（このブランチ）: 3 回中 3 回、最初の goal が失敗（`ac_stale/`）
    - 1.8.0（1193d97a + RCVTIMEO）: 3 回中 3 回、最初の goal が失敗（`ac_stale_180/`）
  - 結論（実機で確認）: 1.10.2 で悪くなったのではなく、試験の順番による。1.8.0 の 23 本の試験で起きなかったのは、ビルドの時間で古いセッションが先に切れていたためと考えられる（推定）。README の「トラブル対処」に書いた

## 長時間の連続動作の試験（1.10.2、2026-12-15 20:10〜23:12、依頼による）

- 依頼: 「長時間の連続動作の試験を回して」
- ファーム: main（ad72d19、zenoh-pico 1.10.2、RCVTIMEO あり、lease 60000）。ログの確認のため `-DZENOH_DEBUG=2 -DZENOH_LOG_PRINT=printk` を付けた
- 道具とログ: `~/mros-z_ws/notes_logs/longrun_20261215/`（`longrun.sh`、`run.sh`）。マイコンのログ（時刻付き）、相手役のログ、ルータから見たボードの接続（1 分ごとの `ss`）、1 分ごとの集計（`events.log`）を残した
- **A: 購読 2 時間**（mturtle_teleop のジョイスティック版、10 Hz で publish。orin は turtlesim と `watch_cmd_vel.py --joy-watch`）
  - 7200 秒で 72,077 通を受信。10 秒ごとの数は 719 回とも 100〜101 通（抜けなし）。受信の間隔の最大は 104 ms
  - lease 切れ 0 回、abort・FATAL・assert 0 回
  - ルータから見たボードの接続は、書き込みの直後に見えた 1 本（書き込み前の古い接続）を除き、2 時間ずっと同じ 1 本（再接続なし）
- **B: サービスの呼び出し 1 時間**（client_add_two_ints。orin は `ros2 run demo_nodes_cpp add_two_ints_server`）
  - 3600 秒で 3,615 回の呼び出しが全部成功（`N + 3 = M`）。失敗、タイムアウトの行は 0
  - orin 側の受信は 3,615 回とも約 1 秒の間隔（最大 1.010 秒）
    - マイコンのログでは結果の行が 2 秒ごとに 2 行ずつ並ぶ。orin 側の間隔は 1 秒なので、ログの行の取り込み方によるもので、呼び出しが遅れたのではない（原因は調べていない）
  - lease 切れ 0 回、abort・FATAL・assert 0 回。接続は書き込み前の 1 本（A のもの）を除き 1 本のまま
- ルータ（rmw_zenohd）: 試験の間、MainPID 165367、NRestarts 36 のまま（再起動なし）
- 見ていないもの: メモリ（ヒープ、スタック）の使用量の推移、ルータの再起動をはさむ長時間の試験

## 書き込み直後の最初の `ros2 param set` に返事がない件の調査（#49、2026-12-16 21:28〜21:42、依頼による）

- 依頼: 「#49 の調査を始めて」
- ファーム: main（e964eea）の `workspace/parameter_cpp`（通常ビルド、zenoh-pico 1.10.2、lease 60000）
- 見方: ルータの liveliness（`@ros2_lv/**`）を Lenovo の zenoh（Python、1.10.1、読み取りだけ）で購読し、`set_parameters` の Server の登録と削除を、セッションの ID（zid。起動のたびに変わる）ごとに時刻付きで記録した。orin の `ss`（0.5 秒ごと）、マイコンのログ、`set` の開始と終了と合わせた。時計の差は約 0.04 秒
- 道具とログ: `~/mros-z_ws/notes_logs/issue49_20261216/`（`lv_watch.py`、`run1.sh`、`run2.sh`、`merge.sh`）

| 試験 | 周 | 最初の `set` | 新しい Server の登録（起動から） |
|---|---|---|---|
| A: 書き込みが終わった直後（起動の約 0.2 秒前）に開始 | 6 | 成功 4、返事なし 2 | 成功した周は 1.0〜1.4 秒、返事なしの周はどちらも 1.9 秒 |
| C: 書き込みの途中（開始の約 2.7 秒後）に開始 | 3 | 返事なし 3 | 1.9 秒（`set` は登録より前） |
| D: 起動の約 1.9 秒後に開始 | 5 | 成功 4、返事なし 1 | 成功した周は 1.6〜1.9 秒、返事なしの周は 6.4 秒（IP アドレスの取得が遅かった） |

- 分かったこと（実機で確認）:
  - 書き込みでリセットしても、ルータには古いボードの Server が残る。14 周すべてで、新しい Server が登録されたあとも、しばらく新旧の両方があった
  - 返事がなかった 6 周では、どれも古い接続の送信待ち（`ss` の Send-Q）に 130 バイトが溜まり、その接続ごと消えた。成功した 8 周では溜まっていない。つまり、`set` は古い Server に送られていた
  - 分かれ目は、問い合わせがルータに届く時点で新しい Server が登録済みかどうか。新旧の両方があるときは、古い方が残っていても成功した
  - 古い Server が消えたあとも、新しいボードに送り直されることはない。`ros2 param set` は `spin_until_future_complete` に時間の上限を付けておらず、rmw_zenoh の `queries_default_timeout` は 600 秒。#49 の「9 分以上止まったまま」と合う
  - SIGINT（Ctrl-C と同じ）では、3 回とも約 0.2 秒で終わった。SIGTERM では終わらなかった
  - `set` を送らないと（B、2 周）、古い Server は新しい Server の登録から 21 秒後と 0.6 秒後に消えた。どちらも lease（60 秒）より早い
- 推定（未確認）: 古い Server が消えるきっかけは、ルータが古い接続に何か送ったときに、新しく起動したボードが TCP の RST を返すこと。パケットは採っていない
- 直し方の検討: 返事がないのは、新しいボードがルータにつながる前に送られた `set` だけ。その時点のボードは通信できないので、ボード側の起動時の処理では防げない。lease を短くしても、今回の返事なしは起動前後の数秒で起きているので、防げない見込み（試していない）。使い方の注意として README の「トラブル対処」に書いた
