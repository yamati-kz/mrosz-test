# ボードごとの設定

[← README に戻る](../README.md)

サンプルは、コードも `prj.conf` も変えずに、`-b` を変えるだけで複数のメーカのボード向けにビルドできる。マイコンやボードで変わる設定は、サンプルではなく `platform/boards/<メーカ>/Kconfig` に書く。

## 設定の置き場所

下ほど強い（後のものが前のものを上書きする）。

| 順 | 場所 | 書くもの |
|---|---|---|
| 1 | `Kconfig.defaults` | 全ボード共通の値（ネットワーク、POSIX、zenoh-pico、C++17、ヒープとバッファの大きさ） |
| 2 | `platform/boards/<メーカ>/Kconfig` | ボードやマイコンごとの差分（Wi-Fi か Ethernet か、RAM に合わせたヒープの大きさなど） |
| 3 | `workspace/<サンプル>/prj.conf` | 使う機能（`CONFIG_MROS_Z_PUBLISHER` など）と、そのサンプルだけの値 |
| 4 | `workspace/<サンプル>/boards/<ボード>.conf` | そのサンプルを、そのボードで動かすときだけの値（例: `parameter_cpp`） |
| 5 | `-DCONFIG_...`、`EXTRA_CONF_FILE` | 環境ごとの値（locator、Wi-Fi の SSID とパスワード） |

- 1 と 2 は、`prj.conf` に `CONFIG_MROS_Z_APP=y` があるときだけ効く。書かずに、これまでどおり `CONFIG_MROS_Z=y` などをすべて自分で書いてもよい
- Zephyr の SoC やボードの定義に既定値がある設定は、1 と 2 より優先される。例: ESP32-S3 の `CONFIG_MAIN_STACK_SIZE` は 4096 になる。このため `CONFIG_MAIN_STACK_SIZE` は `prj.conf` に書いている
- マイコンに依存する C のコードは `platform/` に置く（`platform/wifi/`）。時計のずれのような機種固有の事情は、コードではなく使い方の文書に書く（[clock.md](clock.md)）

## ボード

| メーカ | ボード（`-b`） | ネットワーク | 差分 | 確認 |
|---|---|---|---|---|
| ST | `nucleo_h743zi` | Ethernet | なし（共通の値のまま） | 実機、CI（`pub_image` を除くサンプル） |
| Espressif | `esp32s3_devkitc/esp32s3/procpu` | Wi-Fi | `platform/boards/espressif/Kconfig.esp32s3` | 実機、CI（代表のサンプル。Wi-Fi の blob なし）。[esp32s3.md](esp32s3.md) |
| Espressif | `esp32p4_function_ev_board/esp32p4/hpcore` | Ethernet | `platform/boards/espressif/Kconfig.esp32p4` | 実機（ESP32-P4-Function-EV-Board v1.5.2、M5Stack Unit PoE-P4）。`pub_string` と `sub_string` だけ |
| NXP | `frdm_mcxn947/mcxn947/cpu0` | Ethernet | `platform/boards/nxp/Kconfig.mcxn947` | **ビルドだけ**（CI は代表のサンプル） |
| Renesas | `ek_ra8m1` | Ethernet | なし（共通の値のまま） | **ビルドだけ**（CI は代表のサンプル） |

### 実機確認の結果（2026-12-26、設定を `platform/boards/` へ分けた版）

| ボード | 確認したこと | 結果 |
|---|---|---|
| H743 | `pub_string` → orin の `ros2 topic echo` | 1〜20 番を抜けなく受信 |
| H743 | orin の `rclpy` → `sub_string`（通し番号、100 件） | 100 件中 100 件 |
| H743 | orin の `ros2 service call` → `service_add_two_ints` | 5 回とも正しい応答 |
| ESP32-S3 | `pub_string` → H743 の `sub_string` と orin（同時に受信） | H743 は 1〜44 番、orin は 1〜40 番を抜けなく受信（記録を止めた時刻が違う）。0 番はどちらにも届かない（[esp32s3.md](esp32s3.md)） |

ほかのサンプルは、H743 で、最終的な設定値（`.config`）が分ける前と同じことだけを確認した。

### ESP32-P4（2026-12-29、Zephyr 4.5.1）

ESP32-P4-Function-EV-Board v1.5.2 と M5Stack Unit PoE-P4 は、どちらもチップ v1.3 で、Ethernet（IP101）のピンも同じなので、同じファームで動く。Wi-Fi は使わない。Zephyr のボード定義は 4.5.0 からある（4.4.0 には無い）。ルータは orin の `rmw_zenohd`。

| 送信 | 受信 | ボードからボード（1 秒に 1 通） | orin の `ros2 topic pub` → ボード | ボード → orin の `ros2 topic echo` |
|---|---|---|---|---|
| EV Board | Unit PoE-P4 | 1〜37 番を抜けなく受信 | 40 件中 40 件 | 8〜30 番を抜けなく受信 |
| Unit PoE-P4 | EV Board | 2〜39 番を抜けなく受信 | 40 件中 40 件 | 9〜32 番を抜けなく受信 |

- 約 40 秒ずつの確認。長時間の動作、ほかのサンプル、PoE での給電は未確認
- コンソールと書き込みは USB Serial/JTAG。`tools/hw_test.sh` での書き込みは未確認（`esptool` で 0x2000 に書いた）
- **起動ローダの表示の後、`*** Booting Zephyr` が出ずに止まる場合**: EV Board で、別のファームから書き換えた直後に起きた。CPU のコア 1 が停止したまま残り、Zephyr のシステムタイマー（コア 1 の停止中は止まる設定）が進まないため、Ethernet の初期化の待ちから抜けない（JTAG で確認）。通常のリセットでは直らず、`esptool --after watchdog-reset` で書き込むと直った。その後は通常のリセットでも起動する

### NUCLEO-H743ZI2（2026-12-29、Zephyr 4.5.1）

Zephyr を 4.4.0 から 4.5.1 に上げた版で確認した。ルータは orin の `rmw_zenohd`。

| サンプル | 確認したこと | 結果 |
|---|---|---|
| `pub_string` | orin の `ros2 topic echo` で受信 | 4〜26 番の 23 件を抜けなく受信 |
| `sub_string` | orin の `ros2 topic pub`（1 秒に 2 通）を受信 | 40 件中 40 件 |
| `sub_string` | Unit PoE-P4 の `pub_string` を受信 | 675〜698 番の 24 件を抜けなく受信 |

- エラーと警告のログはなし。約 30 秒ずつの確認で、ほかのサンプルと長時間の動作は 4.5.1 では未確認
- LAN のケーブルを約 15 秒抜いて戻すと、再起動なしで復帰した（1 回だけの確認、`pub_string`）。ping が戻ってから約 15 秒後に、送信が orin へ届き始めた。その間の 55〜88 番の 34 件は届かず、送り直しもされない。その後は抜けなし
- 切断中は、シリアルのログも約 25 秒途切れた（後からまとめて出て、59 件のログが捨てられた）。ログが止まっていても、プログラムは動いていることがある。つなぎ直した直後の `z_publisher_put failed: zenoh err -100` は、ルータに再接続するまで続く
- 切断が長い場合、`sub_string` での切断、P4 の 2 台での切断は未確認

### 実機テストの道具（`tools/hw_test.sh`）

`-b` のボードで、書き込みの方法とシリアルポートの既定値が決まる。`tools/hw_sweep.sh` にも同じ `-b` と `-p` を渡せる。

| ボード（`-b`） | 書き込み | シリアルポートの既定 | 確認 |
|---|---|---|---|
| `nucleo_*`（省略時は `nucleo_h743zi`） | `west flash -r openocd` | `/dev/ttyACM0` | 実機（H743） |
| `esp32s3_devkitc/esp32s3/procpu` | `west flash --esp-device <ポート>` | `/dev/serial/by-id` の CP2102N | 実機 |
| その他（NXP、Renesas など） | `west flash`（west の既定の runner） | なし（`-p` が必須） | **未確認** |

- ESP32-S3 では、ビルドに `~/.config/mros-z/wifi.conf` を自動で足す（場所は環境変数 `WIFI_CONF` で変えられる）
- その他のボードで `-p` を必須にしているのは、つながっている別のボードのログを読んで、誤って合格にしないため

型番ごとの差分は `platform/boards/<メーカ>/Kconfig.<系列>` に分け、`Kconfig` から `rsource` で読み込む。ビルド対象のボードは `platform/boards/<メーカ>/targets` に書く（[architecture.md](architecture.md)）。

## ボードを追加する

1. まず、何も足さずにビルドする

   ```bash
   west build -p -b <ボード名> mros-z/workspace/pub_string
   ```

2. ビルドの最後に出る RAM の使用率を見る。足りないか余裕がなければ、`platform/boards/<メーカ>/Kconfig.<系列>` に差分を書き、同じ場所の `Kconfig` に `rsource "Kconfig.<系列>"` を足す（`Kconfig` は、作るだけで読み込まれる）

   ```
   if SOC_MCXN947_CPU0

   configdefault HEAP_MEM_POOL_SIZE
   	default 120000

   endif
   ```

   条件には、マイコンの違いなら `SOC_...`、基板の違いなら `BOARD_...` を使う

3. `build/zephyr/.config` で、書いた値になっているか確かめる（上の「優先される」場合に気付くため）
4. ハードウェア乱数（`CONFIG_ENTROPY_GENERATOR`）と、Ethernet か Wi-Fi のドライバが Zephyr にあるか確かめる
5. `platform/boards/<メーカ>/targets` にボード名を足す
6. `.github/workflows/ci.yml` の `matrix.include` に、代表のサンプルを足す
