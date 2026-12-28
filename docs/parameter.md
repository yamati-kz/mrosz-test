# Parameter（#18、既知の問題 #26）

[← README に戻る](../README.md)

## Parameter（#18）

> **注意（#26）:** パラメータの `set` のあとに、まれにボードが `abort()` で落ちることがあった（zenoh-pico 1.8.0 のとき）。1.10.2 では再現しなくなったが、原因は未特定。Issue は 2026-12-28 に閉じた。再発したら開き直す。`ros2 param set` を使う用途では、この点に注意すること。詳細は下の「既知の問題（#26）」を参照。

`rclcpp::Node` のパラメータ API と、`ros2 param` から操作できる Parameter Services を実装した。
最初にパラメータ API を使った時点で、`<node>/get_parameters` など 6 つの Service と `/parameter_events` の Publisher を作る（使わなければ、何も作らない）。

```cpp
node->declare_parameter<std::string>("my_parameter", "world");
auto handle = node->add_on_set_parameters_callback(
    [](const std::vector<rclcpp::Parameter> &params) {
        rcl_interfaces::msg::SetParametersResult r;
        r.successful = true;   // false を返すと、変更を拒否できる
        return r;
    });
std::string v = node->get_parameter("my_parameter").as_string();
```

- 型: bool / int / double / string と、それぞれの配列、byte 配列
- 範囲（integer_range / floating_point_range）と read_only の検査、`set_parameters_atomically`
- `rcl_interfaces` の msg / srv は `interfaces/msgs/`、`interfaces/srvs/` に同梱し、`tools/mros_z_gen.py` で生成
- Kconfig の既定値を、`MROS_Z_MAX_SERVICES` 10、`MROS_Z_MAX_PUBLISHERS` 6 に引き上げた（Parameter が Service 6 つと Publisher 1 つを使う）
- 未対応: 動的型付け（`allow_undeclared_parameters`）、`use_sim_time` などの予約パラメータ、`/parameter_events` の購読

サンプル `workspace/parameter_cpp` の確認（orin 側）:

```sh
ros2 param list /mros_z_node
ros2 param get /mros_z_node my_parameter
ros2 param set /mros_z_node my_parameter ROS
ros2 param describe /mros_z_node count
ros2 topic echo /parameter_events
```

#### 動作確認の結果（Nucleo-H743ZI2 と orin、ROS 2 Jazzy、rmw_zenoh_cpp）

| 確認 | 結果 |
|---|---|
| `ros2 param list /mros_z_node` | `count`、`enabled`、`gain`、`my_parameter` が出る |
| `ros2 param get /mros_z_node my_parameter` | `String value is: world` |
| `ros2 param set /mros_z_node my_parameter ROS` | `Set parameter successful`。ボードの表示が `Hello ROS!` に変わる |
| `ros2 param set /mros_z_node count 50` | 成功。表示が `count=50` に変わる |
| `ros2 param set /mros_z_node count 200`（範囲 0〜100） | 失敗: `Parameter count doesn't comply with integer range.` |
| `ros2 param set /mros_z_node count hello`（型違い） | 失敗: `Wrong parameter type, parameter {count} is of type {integer}, setting it to type {string} is not allowed.` |
| `ros2 param describe /mros_z_node count` | 型、説明（`0 to 100`）、範囲（最小 0、最大 100、ステップ 1）が出る |
| `set` を繰り返す（30 回、300 回） | 成功する `set` は、すべて反映された（ハンドラ入りのビルド） |
| `ros2 param dump /mros_z_node` | 4 つのパラメータの値が出る。`set` したあとは、変更後の値が出る（2026-12-16） |
| `ros2 param set /mros_z_node enabled false` / `true`（bool） | 成功。`get` に反映される（2026-12-16） |
| `ros2 param set /mros_z_node gain 1.25`、`gain -- -0.1`（double） | 成功。`get` に反映される（2026-12-16） |
| 範囲外の `set` を 22 回連続 | すべて拒否された。ボードは動き続けた |

`/parameter_events` に `/mros_z_node` からの通知が出ることは、2026-12-16 に確認した（`ros2 topic echo` で、`set` 50 回分の通知を受信）。

#### 既知の問題（#26）

zenoh-pico 1.8.0 を使っていたとき、パラメータの `set` のあとに、**まれにボードが `abort()` で落ちる**ことがあった。1.10.2 に移行してからの試験では**再現しなくなったが、原因は未特定**。直ったとは確認できていない。決めてあった再現の条件をすべて試したので、2026-12-28 に Issue を閉じた。再発したら Issue を開き直し、下の「落ちた状態を、リセットせずにデバッガから読む」の手順で調べる。

1.8.0 のとき（2026-12-07、12-08）に分かったこと:

- `set` のコールバック（`[INFO] [rclcpp]: set ...`）の直後に `abort()` が出る。落ちるのは main スレッド。
- 実機で約 6 回確認した。いずれも、致命的エラーのハンドラ（`k_sys_fatal_error_handler`）を入れていないビルドで、起動後の最初の数回の `set` で落ちた。
- ハンドラ入りのビルドでは、成功する `set` を約 400 回繰り返しても落ちなかった。ただし、ハンドラが落ちる原因を防ぐ理由は分かっていない（タイミング依存の可能性もある）。
- 別の回に、`abort()` なしで出力が止まった。`picocom` を開くとボードがリセットされるので、再起動しただけの可能性もある。
- スタック不足ではない（main スレッドで約 12.8 KB / 16 KB が余っている）。ホストテストの AddressSanitizer / UBSan / valgrind でも問題は出ない。

- 12-08 に、過去に落ちたコミット（a8fae19、ハンドラなし、1.8.0）で `set` を約 100 回試したときは、落ちなかった。1.8.0 でも、いつも再現するわけではない。

1.10.2 での再現試験（2026-12-16、Nucleo-H743ZI2 と orin、ハンドラなしのビルド）: **16 周、成功した `set` 160 回で、`abort()` も出力の停止も 0 回**。1 周は「書き込み → 起動 → `ros2 param set /mros_z_node my_parameter ROS` が 10 回成功するまで繰り返す」。

| 最初の `set` を送り始める時点 | `/parameter_events` の受信 | 周 | 成功した `set` | `abort()` |
|---|---|---|---|---|
| 書き込みの直後 | なし | 6 | 60 | 0 |
| 書き込みの直後 | あり（`ros2 topic echo`） | 5 | 50 | 0 |
| 起動から 25 秒後 | なし | 3 | 30 | 0 |
| 起動から 60 秒後 | なし | 2 | 20 | 0 |

このほか、ハンドラ入りのビルドで、1 回の起動の中で `ros2 param dump`（過去に出力が止まった回の操作）を 2 回、`enabled` と `gain` の成功する `set` を合わせて 5 回試した（2026-12-16）。`abort()` も出力の停止もなかった。

2026-12-27 に、今のサンプル（致命的エラーのハンドラ入り）を H743 と ESP32-S3 で 1 回ずつ動かし、1 回の起動の中で、`my_parameter`、`count`、`gain`、`enabled` の `set` と読み返しを順に 104 回続けた。範囲外と型違いの `set` も 1 回ずつ送った。どちらのボードでも、`set` はすべて成功し、範囲外と型違いは拒否され、`abort()` も出力の停止もなかった。

1.10.2 での長時間の試験（2026-12-27、H743 と ESP32-S3、**ハンドラなしのビルド**、それぞれ 1 回の起動のまま約 2 時間）: **どちらのボードでも、`abort()`、再起動、出力の停止は 0 回**。`workspace/parameter_cpp` の写しからハンドラだけを外したもので試した（リポジトリのサンプルはハンドラ入りのまま）。

起動後に `ros2 param set` を 6 回通してから、次を 1 周としてくり返した。

1. 63 秒、120 秒、300 秒のどれか（周ごとに順に替える）をおいてから、`set` を 2 回
2. 4 つのパラメータの `set` と読み返しを、続けて 300 回（文字列の長さも変える）
3. 範囲外の `set` を 1 回、`ros2 param set` を 5 回、`ros2 param dump` を 3 回

| 項目 | H743 | ESP32-S3（Wi-Fi） |
|---|---|---|
| 周 | 33 | 30 |
| 成功した `set`（合計） | 10,137 | 9,216 |
| `ros2 param dump` の成功 | 99 | 90 |
| 範囲外の `set`（すべて拒否） | 33 | 30 |
| 失敗、時間切れ | 0 | 0 |
| `/parameter_events` の受信 | 10,137（成功した `set` と同数） | 9,216（成功した `set` と同数） |
| 続けて送った `set` などの応答の最大 | 8 ms | 345 ms |
| main のスタックの余り | 12,384 / 16,384 バイトで一定 | 11,856 / 16,384 バイトで一定 |

ほかのスレッドのスタックの余りも、両ボードとも最後の 1 時間余りは減っていない。いちばん少ないのは、ESP32-S3 の `logging` スレッドの 112 / 1,024 バイト。

ESP32-S3 での、再起動と起動直後の `set` のくり返し（2026-12-27、ハンドラなしのビルド）: **16 周、成功した `set` 160 回で、`abort()`、予期しない再起動、出力の停止は 0 回**。1 周は「リセット → 起動 → `ros2 param set /esp32s3_node my_parameter ROS` が 10 回成功するまで繰り返す → 10 秒見守る」。条件の内訳は、上の H743 の 16 周と同じ。H743 では周ごとに書き込んだが、こちらは書き込まずにリセットだけをした。

| 最初の `set` を送り始める時点 | `/parameter_events` の受信 | 周 | 成功した `set` | `abort()` |
|---|---|---|---|---|
| リセットの直後 | なし | 6 | 60 | 0 |
| リセットの直後 | あり（`ros2 topic echo`、50 件すべて受信） | 5 | 50 | 0 |
| リセットから 25 秒後 | なし | 3 | 30 | 0 |
| リセットから 60 秒後 | なし | 2 | 20 | 0 |

- リセットの直後に送った 11 周では、最初の 1〜2 回の `set` が時間切れになった（合計 15 回）。どれも、ボードの起動が終わる前に送ったもの。リセット前の Server がルータに残る現象（#49）とみている。起動後の `set` の失敗は 0 回。
- この状態の `ros2 param set` は、応答を待ったまま止まり、`timeout 20` では終わらないことがあった。`timeout -k 1 6 ros2 param set ...` のように、強制終了を付けて試した。
- 「あり」の周で使った `ros2 topic echo` のプロセスが、試験後も orin に残っていた。試験後に見た購読の数は 0 だったので、「なし」の周への影響はないとみている（試験中の購読の数は確かめていない）。

これで、過去に落ちた条件（起動直後の `set`、数回 `set` したあと 63 秒おいてからの `set`）、出力が止まった回の操作（`ros2 param dump`）、長時間のくり返しを、1.10.2 で両ボードとも試し、どれも再現しなかった。ただし、原因が分かったわけではなく、直ったとは確認できていない。ヒープの使用量の推移は測っていない。

調べるための道具として、`workspace/parameter_cpp` に次を入れてある。

- 致命的エラー時に、スタック上のコードのアドレスを表示する（`arm-zephyr-eabi-addr2line -e build/zephyr/zephyr.elf -f -C <アドレス>` で関数名になる）。
- 10 秒ごとに、全スレッドのスタックの余りを `[stack] ...` として表示する（`CONFIG_THREAD_STACK_INFO`、`CONFIG_INIT_STACKS`）。
- `-DABORT_TRACE=ON` でビルドすると、同様のハンドラを別ファイル（`src/abort_trace.c`）から入れる。

##### 落ちた状態を、リセットせずにデバッガから読む

`west debug` と `west attach` は、ボードをリセットするなどして、落ちた状態を失う。落ちたら、`picocom` を開き直したり書き込んだりせずに、次を実行する。`ELF` は、**書き込んだものと同じ ELF** にする。

```bash
ELF=$HOME/mros-z_ws/build/zephyr/zephyr.elf
SDK=$HOME/zephyr-sdk-1.0.1
OCD=$SDK/hosttools/sysroots/x86_64-pokysdk-linux/usr
$SDK/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gdb $ELF -batch \
  -ex "target extended-remote | $OCD/bin/openocd -s $OCD/share/openocd/scripts -f board/st_nucleo_h743zi.cfg -c 'reset_config none' -c 'gdb_port pipe; log_output /tmp/ocd.log'" \
  -ex "monitor halt" -ex "info registers" \
  -ex "p _kernel.cpus[0].current == &z_main_thread" \
  -ex "x/120xw \$psp" \
  -ex "x/120xw z_main_thread.callee_saved.psp" \
  -ex "monitor resume" -ex "detach"
```

- `p` の結果が 1 なら、main スレッドが動いていたので、`$psp` の方を読む。0 なら、`z_main_thread.callee_saved.psp` の方を読む。
- 出力のうち `0x080.....` の値がコードのアドレスの候補。`$SDK/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-addr2line -e $ELF -f -C -p <アドレス...>` で関数名にする。
- 2026-12-16 に、**動いているボード**で確認した。リセットせずに main のスタックを読めて、再開後もボードは動き続けた。`abort()` で落ちた状態のボードでは、まだ試していない。

