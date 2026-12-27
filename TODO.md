# 今後の課題

mros-z に残っている課題の一覧（2026-12-27 時点）。README、NOTES.md、Issue に分かれていたものを、ここに集めた。

- 詳しい内容は、リンク先（Issue、README、NOTES.md）を正とする。ここには要点と、終わったと言える条件だけを書く
- 終わった課題は、結果を README か NOTES.md に書いてから、この一覧から消す
- 「優先」は、すぐ進められるか、ほかに影響するかで付けた目安

## 1. 優先して進めるもの

| 課題 | 今の状態 | 終わったと言える条件 |
|---|---|---|
| Parameter の `set` で、まれに `abort()` する（[#26](https://github.com/yamati-kz/mrosz-test/issues/26)） | 1.10.2 では、16 周、`set` 160 回と、4 つの型の `set` 約 100 回の連続（H743 と ESP32-S3 で 1 回ずつ、2026-12-27）で再現しない。原因は未特定 | 原因が分かる。または、下の「2. 実機での確認」の Parameter の条件でも再現しないことを確かめて、扱いを決める |

#26 がまた起きたら、ボードをリセットせずに、[docs/parameter.md](docs/parameter.md) の「落ちた状態を、リセットせずにデバッガから読む」の手順でスタックを読む。

## 2. 実機での確認が残っているもの

| 対象 | まだ確認していないこと |
|---|---|
| 2026-12-26 の構成変更（時計の補正の削除、ディレクトリの移動）の後の版 | [docs/status.md](docs/status.md) の「構成変更の後の実機確認」にないサンプル（`Image` や `Imu` などのメッセージ型、大きなメッセージ、`echoback_string` と `echoreply_*`、`mturtle_teleop`、公式サンプルの `ros2_listener` と Action Server 2 種など） |
| NXP FRDM-MCXN947、Renesas EK-RA8M1 | 実機での動作（ビルドだけ確認）。`tools/hw_test.sh` での書き込みも未確認 |
| Parameter（#26） | `set` の長時間のくり返し。数回 `set` したあと、時間をおいてからの `set`。`ros2 param dump` のくり返し（どれも 1.10.2 で） |
| 長時間の動作 | メモリ（ヒープ、スタック）の使用量の推移。ルータの再起動をはさむ長時間の動作（1.10.2 では、購読 2 時間とサービス 1 時間まで確認済み） |
| Action Client | 何分もかかる Goal（確認は約 14 秒まで）。結果待ちの時間切れを既定の 10 秒にした場合の失敗（#29） |
| 大きなメッセージ | 大きい画像（`Image` の確認は 768 バイトまで。`String` は 4343 バイトまで） |
| メッセージ生成 | 上限つきの `string<=N`、`T[<=N]` を含む型の型ハッシュ（`--verify-ros` で確かめる） |
| ESP32-S3（`workspace/esp32s3_wifi_sample`） | AP の電源断とルータの再起動からの復帰、2 時間を超える連続動作、16000 バイトの publish で `abort()` する原因（C++ のヒープ不足とみられる）、約 4000 バイトを超える受信（今はエラーを出して捨てる。4000 バイト以下は確認済み。`CONFIG_ZENOH_PICO_FRAG_MAX_SIZE` を大きくした場合は未確認）、PSRAM の有無。Zenoh のセッションの開き直し（Zephyr の pthread は、静的なスタックを解放しようとするように読める。5 回の開き直しでは異常なし） |
| ルータの構成 | `rmw_zenohd` の設定を変えた場合の動作 |
| NUCLEO-H753ZI の時計のずれ | H743ZI2 と同じく ST-LINK の 8 MHz を使うので、同じずれが出る可能性がある（未測定）。周期を測る（[docs/clock.md](docs/clock.md)） |
| ルータなしの接続（[#12](https://github.com/yamati-kz/mrosz-test/issues/12)） | 3 台以上、Service / Action / Parameter、大きなメッセージ、ROS 2 のノード 2 つ以上との直接の接続（1 つなら、ノードが listen、ボードが client で動く）、AP の切断（docs/connection.md の「ルータなしでボード同士をつなぐ」） |

## 3. まだ対応していない機能

| 分野 | 内容 |
|---|---|
| サンプル | `pub_camera_image`（mros2-mbed にある） |
| Parameter | `allow_undeclared_parameters`、`use_sim_time` などの予約パラメータ、`/parameter_events` の購読 |
| 実行 | `spin_all`。`MultiThreadedExecutor` の時分割（今は、コールバックが待つときだけ切り替わる） |
| 接続 | マルチキャストの通信（UDP の peer、[#63](https://github.com/yamati-kz/mrosz-test/issues/63)。scouting は、探す側と返事をする側の両方に対応済み、docs/connection.md）。Zephyr の zenoh-pico 1.10.2 は、マルチキャストのグループに参加しない（本家の [#1364](https://github.com/eclipse-zenoh/zenoh-pico/pull/1364) が未マージ。コードの確認だけ） |
| ノード | 1 つのファームで複数のノード名（今は `CONFIG_MROS_Z_NODE_NAME` の 1 つだけ） |
| QoS | Service と Action の QoS の指定（Action の `status` は、ROS 2 では `transient_local`）、`deadline` / `lifespan` / `liveliness` |
| Service | `rmw_request_id_t` 付きのコールバック、公式の `examples_rclcpp_minimal_client` の無修正ビルド |
| メッセージ型 | `wchar`（生成時にエラーで止める。ROS 2 の `.msg` でも使えない） |

## 4. 移植と最適化

- ESP32、Raspberry Pi Pico などの他のボードへの対応（実機で確認済みは NUCLEO-H743ZI2 と ESP32-S3-DevKitC-1。NXP FRDM-MCXN947 と Renesas EK-RA8M1 はビルドだけ）。mros2-esp32 の `m5stack_sample` も、このときに扱う
- ROM / RAM の使用量の削減の続き（libc のヒープ 64 KB の調整を含む）。2026-12-20 に、Service の共通部分のまとめ、CDR の読み書きの共通化、client で zenoh-pico の peer を外すことで、FLASH を 27 サンプルすべてで減らした（H743 で 3.1〜3.4 KB、`parameter_cpp` は 8.0 KB）。続けて、使う機能だけをリンクするようにし（#67）、H743 で FLASH を 49〜60 KB、RAM を約 14 KB 減らした（docs/footprint.md）

## 5. 方針を決める必要があるもの

| 課題 | 決めること |
|---|---|
| zenoh-nostd への移行（[#19](https://github.com/yamati-kz/mrosz-test/issues/19)） | 移行するか、その方法 |
| 公式リポジトリへの Zephyr ライブラリとしての登録（[#15](https://github.com/yamati-kz/mrosz-test/issues/15)） | 登録先、時期、必要な準備 |
| `install-zephyr-ubuntu.sh`（[#1](https://github.com/yamati-kz/mrosz-test/issues/1)） | スクリプトが添付されているだけなので、リポジトリに入れるか、閉じるか |
| zenoh-pico 1.10.2 の `ze_declare_advanced_subscriber` のデッドロック（[docs/qos.md](docs/qos.md)） | 本家に報告するか（未投稿。英語の文案は作成済み）。mros-z では `subscriber_detection` を使わずに避けている。調べた結果は下の「デッドロックの調査結果」 |
| zenoh-pico 1.10.2 の listen 側が、切断した相手のトークンを消さない（[#64](https://github.com/yamati-kz/mrosz-test/issues/64)、docs/connection.md の「制限」） | 本家に PR を出すか（未投稿。PR 案 1 は [#83](https://github.com/yamati-kz/mrosz-test/issues/83) にある）。mros-z では `src/mros_z_zenoh_hooks.c` で避けている。宣言の記録が残る問題は、本家の main で直っている |
| zenoh-pico 1.10.2 の、TCP の送信が途中で切れる問題と、つなぎ直しの 2 つの問題（[docs/esp32s3.md](docs/esp32s3.md)） | 本家に修正の PR がすでにある（#1351・#1371、#1347、#1374。どれも未マージ）ので、新しい PR は出さない。マージされた版が出たら、`src/mros_z_zenoh_hooks.c` から外す |
| zenoh-pico 1.10.2 が、上限を超えた受信を情報レベルのログだけで捨てる（[docs/esp32s3.md](docs/esp32s3.md)） | 本家に PR を出すか（未投稿。PR 案 2 は [#83](https://github.com/yamati-kz/mrosz-test/issues/83) にある）。mros-z では `src/mros_z_zenoh_hooks.c` でエラーを表示する。関連: 上限を超えた後も捨て続けることがある問題（[zenoh-pico#1404](https://github.com/eclipse-zenoh/zenoh-pico/issues/1404)、mros-z では未確認） |
| `pub_image` を CI に戻す（[#81](https://github.com/yamati-kz/mrosz-test/pull/81) で、`ci.yml` と `main` の必須チェックから外した） | 戻す時期と、CI の準備の段階が長引いたときの扱い（ジョブの時間制限、再実行、west と SDK のキャッシュなど）。外したきっかけは、2026-12-26 の CI で `Setup Zephyr` が 17 分以上進まなかったこと。同じ日の `main` の CI では、この段階に約 23 分かかった後、ビルドは成功した（1 分半）。`sub_imu` でも長引いたので、`pub_image` に固有の問題ではないとみられる（原因は未特定）。戻すまでは、`pub_image` がビルドできなくなっても CI では気付けない。戻すときは、`ci.yml` で成功することを確かめてから、必須チェックに足す |
| NXP と Renesas のビルドを、`main` の必須チェックに入れる | 入れるか。今は CI で 6 件（`pub_string`、`sub_string`、`service_add_two_ints` を 2 ボード）をビルドしているが、必須チェックの 35 件には入っていないので、失敗してもマージできる |
| zenoh-pico 1.8.0 の fork への修正の提案 | 提案文と patch は [#83](https://github.com/yamati-kz/mrosz-test/issues/83) にある（未提出）。提出するか |

### デッドロックの調査結果（zenoh-pico 1.10.2、2026-12-17）

`subscriber_detection = true` に戻した `workspace/qos` を使い、ROS 2 側の相手がいない状態で、実機のリセットをくり返した。

| ビルド | 結果 |
|---|---|
| 1.10.2 のまま | 7 回の試験とも、3 回以内のリセットで停止 |
| 1.10.2 のまま、`subscriber_detection = false`（今の mros-z の回避策） | 40 回とも停止なし |
| 1.10.2 + 本家の PR #1199 | 40 回とも停止なし |
| 1.10.2 + トークンの宣言中に購読者の mutex を持たない修正 | 40 回とも停止なし |

- 修正を当てた 2 つは、`workspace/qos/host/check_qos.py` も 2 周ずつ合格した
- 本家の PR #1199 は未マージ（2026-12-17 時点）。1.10.2 にはそのままでは当たらず、`src/session/liveliness.c` の 1 行を合わせた
- 本家の `main`（2026-12-14 の 9a47465）でも、該当する 2 ファイルは 1.10.2 と同じ（コードを読んだだけで、動かしていない）
- 確認していないこと: zenoh-pico 自体のテスト、セッションを閉じるときと購読をやめるときの動作、単独の再現プログラム
- 文案、差分、ログは、リポジトリには入れていない（ビルド用 PC の `~/mros-z_ws/notes_logs/qos_20261216/`）
- zenoh-pico を更新するときは、この問題が直っているかを確かめる。直っていれば、`src/mros_z_subscription.c` の回避策を外せる

## 6. 優先順位が最も低いもの

ほかの課題が片付いてから進める。

| 課題 | 今の状態 | 終わったと言える条件 |
|---|---|---|
| `mturtle_teleop_joy` の追加 | `feature/mturtle-teleop-joy` に作りかけがある。止めた理由の `abort()`（#42）は、zenoh-pico 1.10.2 への移行後は起きていない（10 Hz の publish を 2 時間、NOTES.md） | 今の main に合わせて PR にする。ジョイスティックの実際の操作（アナログ入力の変化）を実機で確認する |

## 7. 直さずに、使い方で避けているもの

課題として作業する予定はないが、知らないと困るもの。

| 現象 | 避け方 |
|---|---|
| 書き込み・リセットの直後に送った `ros2 param set` に返事がない（[#49](https://github.com/yamati-kz/mrosz-test/issues/49)）。Client の最初の呼び出しも、同じ名前の古い Server に送られることがある | ルータに残った古い Server が原因で、ボードの起動時の処理では防げない。ボードのログで Server の登録を確かめてから送る。詳細は [docs/troubleshooting.md](docs/troubleshooting.md) |
| 応答しないルータの検知に、最大で lease の 2 倍（既定の 60 秒なら 120 秒）かかる（#42） | 短くしたいときは `CONFIG_MROS_Z_ZENOH_LEASE_MS` を変える。ただし、短くしすぎると接続が切れる。[docs/connection.md](docs/connection.md) の「ルータとの接続の維持（lease、#42）」を参照 |
