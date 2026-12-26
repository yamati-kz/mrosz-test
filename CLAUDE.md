# CLAUDE.md（mros-z の実機テストと開発の進め方）

このファイルは、Lenovo（ビルド用 PC）で Claude Code を動かすときの手順書。まず読むこと。

## 環境

| 機器 | 役割 | 接続・場所 |
|---|---|---|
| Lenovo（Ubuntu 24.04） | ビルド、書き込み、シリアル監視。**Claude Code はここで動く** | リポジトリは `~/mros-z_ws/mros-z`、west の作業場所は `~/mros-z_ws`、venv は `~/zephyrproject/.venv`、SDK は `~/zephyr-sdk-1.0.1` |
| NUCLEO-H743ZI2（ST-LINK で USB 接続） | 実機。ボード名 `nucleo_h743zi` | シリアルは `/dev/ttyACM0`、115200 8N1。IP は DHCP で `192.168.0.20`（ルータ側で固定） |
| orin（Jetson Orin Nano、ROS 2 Jazzy） | ROS 2 側の相手。zenoh ルータ（`rmw_zenohd`）が 7447 番で動く | `ssh orin`（ubuntu@192.168.0.11、鍵認証済み）。環境は `. ~/ros2env.sh`、リポジトリは `~/mrosz-test` |

- コマンドを実行する前に、**どの機器で動かすか**を確認する（Lenovo と orin を取り違えない）。orin のコマンドは、Lenovo から `ssh orin '. ~/ros2env.sh; ...'` で実行する。
- ルータの locator は `tcp/192.168.0.11:7447`。IP やルータの設定は変更しない。

## 実機テスト

```bash
cd ~/mros-z_ws/mros-z
export PEER_CMD="ssh orin '. ~/ros2env.sh; <orin 側で動かすコマンド>'"
export PEER_KILL="ssh orin pkill -f <プロセス名の一部>"
tools/hw_test.sh <sample> [-e 期待する正規表現] [-t 秒]       # ビルド、書き込み、ログ判定（PASS / FAIL）
tools/hw_test.sh <sample> -b esp32s3_devkitc/esp32s3/procpu   # ESP32-S3（既定は nucleo_h743zi。hw_sweep.sh も同じ -b）
tools/hw_sweep.sh <sample> -a '-DCONFIG_XXX={}' -v "A B C"    # 条件を変えて繰り返し、表にする
tools/hw_sweep.sh <sample> -a '-DEXTRA_CXXFLAGS=-DX={}' -B "LO HI" -r 50   # 成功と失敗の境目を二分探索
```

- 判定は**書き込み後のログだけ**で行う（ビルド中は前のファームが動いている）。ログは `/tmp/hw_test_*.log`。
- 終了コードは、0=PASS、1=FAIL、2=ビルド・書き込み・準備の失敗。
- サンプルの orin 側の相手役は、`workspace/<sample>/host/` にある（例: `pub_long_string_sub_crc`）。無いものは `ros2 topic echo` や `ros2 topic pub` で代用する。
- 書き込みの方法とシリアルポートは、`-b` のボードで決まる（H743 は `west flash -r openocd`、ESP32-S3 は `west flash --esp-device`。表は `docs/boards.md`）。NXP と Renesas は `-p` が必須で、実機では未確認。
- ビルドは必ず venv を有効にした状態で行う。`hw_test.sh` は自分の中で有効にするので、プロンプトは変わらない。
- `west` を手で実行するときは、先に `source ~/zephyrproject/.venv/bin/activate` を実行し、`~/mros-z_ws` で行う（プロンプトの先頭に `(.venv)` が付けば有効）。コマンドごとに別のシェルで動く場合は、1 つのコマンドの中で `source ... && west ...` とつなぐ。

## 修正と再試験のループ

1. 失敗したら、ログから原因を調べる（エラーコード、abort、タイムアウト、型ハッシュの不一致など）。
2. `feature/<名前>` ブランチで修正し、まず PC 上のテスト（`sh tests/host/run.sh`）を通す。
3. 実機で再試験する。**同じ原因の再試験は最大 5 回まで**。5 回で直らなければ、止めて、試したことと分かったことを報告する。
4. 成功したら、README の該当箇所を更新して push し、PR を作る（本文に実機確認の結果を書く）。
5. CI は `gh api -X POST repos/yamati-kz/mrosz-test/actions/workflows/ci.yml/dispatches -f ref=<branch>` で実行できる。

次の場合は、ループを止めて、人に報告する。

- 配線、電源、ケーブル、ボードの故障が疑われるとき（ST-LINK が見えない、ポートが無い、リンクが上がらない）
- orin のルータが落ちているなど、環境の問題のとき
- 修正が `main` の設計に関わる大きな変更になるとき

## やってはいけないこと

- **マージは、人から明示の依頼があるまで行わない。** PR の作成までを行う。
- `main` への直接 push、force push、ブランチやファイルの削除は行わない。
- ルータ、IP、`~/.ssh`、`/etc` などの環境設定を変更しない。
- 実機で確認していない内容を、「実機確認済み」と書かない。

## これまでに分かったこと（切り分けの記録）

- `z_publisher_put failed: zenoh err -100`（`TX_FAILED`）が、大きなメッセージ（約 3 KB 以上）や起動直後の送信で出るときは、まず `src/mros_z_zenoh_hooks.c` の `__wrap__z_tcp_write` がリンクされているかを確認する（zenoh-pico は変更せずに使う）。以前は `CONFIG_NET_BUF_TX_COUNT` を 80 から 160 にして避けていたが、この対応があれば 80 で通る（`pub_long_string_sub_crc`）。
- 2 KB（zenoh-pico のバッチサイズ）を超えるメッセージは、zenoh-pico が分割して送る。2500 バイトまでは既定の設定で通る。
- `-DEXTRA_CFLAGS=-DZENOH_DEBUG=1` では、zenoh-pico のログは出なかった。原因の特定には、`hw_sweep.sh` による条件の切り分けが有効だった。
- orin で ROS 2 の確認をする前に、`ros2 daemon stop` と `RMW_IMPLEMENTATION=rmw_zenoh_cpp` の設定を確認する。

## 書き方

- 会話は日本語。GitHub の Issue、PR、本家（mROS-base/mros-z）へのコメントは、本家向けは英語、リポジトリ内の README や PR は日本語で、実機確認の結果とリンクを添える。
- 表記は、正式名称が「mROS Z」、ライブラリ名は小文字（zenoh-pico、zenoh-c）、技術名は「Zenoh」。
- サンプルは C++（`.cpp`）で、`workspace/` に置き、mros2-mbed / mros2-esp32 と同じ名前にする。

## リポジトリの構成

`platform/`（ネットワーク接続）、`Kconfig.defaults`（全ボード共通の既定値）、`platform/boards/`（ボードごとの設定の差分、`docs/boards.md`）、`workspace/`（サンプル）、`src/` と `include/`（本体）、`interfaces/`（`msgs/` `srvs/` `actions/`）（型の生成元、`tools/mros_z_gen.py`）、`tests/`（PC 上のテストと C API の確認）、`tools/`（実機テストの道具）。詳細は `README.md` を参照。
