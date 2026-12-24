# ルータとの接続（lease とルータなしの peer 接続）

[← README に戻る](../README.md)

## ルータとの接続の維持（lease、#42）

ボードの zenoh-pico は、ルータから lease の間に何も受信しないと、接続が切れたと判断して閉じ、再接続する。

| 側 | lease | keepalive |
|---|---|---|
| rmw_zenohd（rmw_zenoh_cpp 0.2.13 の既定） | 60000 ms | `keep_alive: 2` → 30 秒ごと |
| zenoh-pico の既定（1.10.2 は `CONFIG_ZENOH_PICO_TRANSPORT_LEASE`、1.8.0 は `Z_TRANSPORT_LEASE`） | 10000 ms | 約 3.3 秒ごと |

zenoh-pico は、接続のときに自分とルータの lease の小さいほうを使う。既定のままだと、ルータが 30 秒ごとにしか送らないのに 10 秒で判断するため、セッションが 20〜30 秒ごとに切れて再接続していた（[#42](https://github.com/yamati-kz/mrosz-test/issues/42)。再接続の途中で `abort()` することもあった）。

そこで、mros-z の Kconfig `CONFIG_MROS_Z_ZENOH_LEASE_MS`（既定 60000）で、ボードの lease を設定できるようにした。

- しくみ: mros-z の Kconfig が、zenoh-pico の `CONFIG_ZENOH_PICO_TRANSPORT_LEASE` の既定を `CONFIG_MROS_Z_ZENOH_LEASE_MS` の値にする。設定するのは `CONFIG_MROS_Z_ZENOH_LEASE_MS` だけにする（2 つの値が違うと、ビルドを止める）
  - zenoh-pico 1.8.0 のときは、lease が生成済みのヘッダ `include/zenoh-pico/config.h` に直接書かれていたため、mros-z の CMake が `Z_TRANSPORT_LEASE` の行だけを置き換えたヘッダを作っていた（#43）。1.10.2 では不要になった
- 受信のタイムアウト（`CONFIG_NET_CONTEXT_RCVTIMEO`）: mros-z の Kconfig が有効にする。zenoh-pico は TCP の受信に 100 ms のタイムアウト（`SO_RCVTIMEO`）を設定するが、Zephyr ではこのオプションが無いと設定が失敗し、zenoh-pico はそれを無視する。zenoh-pico 1.10.2 では受信・keepalive・lease の判定が 1 つのスレッドで順に動くので、受信がブロックしたままになると、ルータが応答しなくなっても lease で検知できなかった（実機で確認。1.8.0 は lease が別のスレッドだったので影響がなかった）
- 副作用: ルータが応答しなくなってから切断を検知するまで、lease の 1〜2 倍（60〜120 秒）かかる。zenoh-pico（`src/transport/unicast/lease.c`）は、lease の周期ごとに「前の判定から何か受信したか」を見るだけなので、直前の判定の後に受信があると、次の判定まで切れない。TCP が切れた場合（ルータの再起動など）は、keepalive の送信の失敗か次の判定で、数秒〜十数秒で検知する（実機では、ルータの強制終了の 7〜8 秒後に検知した）
- ルータの keepalive を短くする場合（ルータの設定を変える場合）は、`-DCONFIG_MROS_Z_ZENOH_LEASE_MS=10000` などで戻せる

zenoh-pico のログ（lease 切れは `Closing session because it has expired after ...ms`）は、次のビルドオプションで出る（出力先を `printk` にしないと出ない）。

```bash
west build ... -- -DEXTRA_CFLAGS="-DZENOH_DEBUG=2 -DZENOH_LOG_PRINT=printk"
```

### 実機での確認（zenoh-pico 1.10.2、2026-12-15、NUCLEO-H743ZI2 と orin、lease 60000）

| 試験 | 結果 |
|---|---|
| rmw_zenohd を 130 秒止めて（SIGSTOP）から終わらせる（5 回、mturtle_teleop_joy。うち 3 回はこのブランチの設定のまま） | 止めてから 83〜109 秒後に lease 切れを検知し、ルータを終わらせて（SIGKILL）から 6〜11 秒で再接続（systemd がルータを起動し直す時間を含む）。その後の購読者が 10 Hz で抜けなく受信。`abort()` 0 回。`CONFIG_NET_CONTEXT_RCVTIMEO` が無いと、130 秒の間 lease で検知できなかった |
| lease 2000 で、orin の購読者の出し入れを 40 回繰り返す（mturtle_teleop_joy、#42 の再現の条件、このブランチの設定のまま） | `abort()` 0 回、40 回とも 20 秒で 99〜101 通を受信（1.8.0 では、再接続の途中の `assert` で止まることがあった。1.10.2 は再接続の作りが新しい） |
| 23 サンプル（`tools/hw_test.sh`、相手役は orin、このブランチの設定のまま） | 22 本が合格。action_client_fibonacci は、直前に同じ名前の Action Server のファームを動かしていたため、最初の goal だけ失敗した（[README の「トラブル対処」](../README.md#トラブル対処)。1.8.0 でも同じ。単独で試すと 12 回とも合格） |

### 実機での確認（zenoh-pico 1.8.0 のとき、2026-12-15、NUCLEO-H743ZI2 と orin、lease 60000）

| 試験 | 結果 |
|---|---|
| mturtle_teleop_joy（`feature/mturtle-teleop-joy` のサンプル）を約 12 分。orin の購読者を 20 秒起動・5 秒停止を 28 回 | lease 切れ 0 回、`abort()` 0 回。受信は毎回 10 秒あたり 100〜101 通。lease 10000 では、同じ試験で 75 秒〜6 分半で `abort()` していた |
| rmw_zenohd を 40 秒止めて（SIGSTOP）から終わらせ、systemd に起動し直させる（5 回） | 5 回とも、数秒で切断を検知して再接続し、その後の購読者が 20 秒で 201 通を受信。`abort()` 0 回 |
| pub_string、mturtle_teleop を各 2 分（lease 60000 と 10000 で比較） | 受信数は同じ（pub_string 121 通、mturtle_teleop は cmd_vel 33 通と `TURTLE MOVED`）。ルータから見たボードの接続は、60000 では 2 分間 1 本のまま、10000 では約 30 秒ごとに張り直し |
| client_add_two_ints を 2 分（同上） | どちらも 122 回成功、失敗 0 回（応答を毎秒受け取るので、10000 でも切れなかった） |

1.8.0 のときは、再接続の途中の `abort()`（zenoh-pico の assert）そのものは直していなかった（原因は #42 に記録、1.8.0 向けの修正案は `patches/zenoh-pico-1.8.0/`）。1.10.2 では再接続の作りが変わり、上の表のとおり起きていない。

## ルータなしでボード同士をつなぐ（peer、#12）

片方のボードが TCP で待ち受け（listen）、もう片方が直接つなぐ。Zenoh ルータもマルチキャストも使わない。

```
[ESP32-S3 pub_string（client）] --Wi-Fi の AP / Ethernet--> [NUCLEO-H743ZI2 sub_string（peer、listen）]
```

```bash
W=$PWD/mros-z/workspace
# 待ち受ける側（H743）。tcp/0.0.0.0:7447 で listen する
west build -p -d build_listen -b nucleo_h743zi $W/sub_string -- -DCONFIG_MROS_Z_MODE_PEER=y
# つなぐ側（ESP32-S3）。locator は、ルータではなく相手のボード
west build -p -d build_connect -b esp32s3_devkitc/esp32s3/procpu $W/pub_string -- \
  "-DEXTRA_CONF_FILE=$W/esp32s3_wifi_sample/prj.conf;$W/esp32s3_wifi_sample/boards/esp32s3_devkitc_esp32s3_procpu.conf;$HOME/.config/mros-z/wifi.conf" \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<待ち受ける側の IP>:7447\" \
  -DCONFIG_MROS_Z_CONNECT_TIMEOUT_MS=-1 -DCONFIG_MROS_Z_RANDOM_ENTITY_ID=y
```

| 設定 | 使う側 | 意味 |
|---|---|---|
| `CONFIG_MROS_Z_MODE_PEER` | 待ち受ける側 | peer にして listen する（既定は client） |
| `CONFIG_MROS_Z_LISTEN_LOCATOR` | 待ち受ける側 | 待ち受ける locator（既定 `tcp/0.0.0.0:7447`） |
| `CONFIG_MROS_Z_CONNECT_TIMEOUT_MS` | つなぐ側 | 相手がまだ起動していないときに待つ時間。`0` は 1 回で失敗（client の既定）、`-1` はつながるまで待つ |
| `CONFIG_MROS_Z_RANDOM_ENTITY_ID` | つなぐ側 | 再起動のあとに、待ち受ける側から切断されるのを防ぐ（下の「制限」） |

- 待ち受ける側の IP アドレスは、つなぐ側のファームに埋め込むので、固定する（[network.md](network.md)）
- つなぐ側は client のままにする。zenoh-pico 1.10.2 の peer は、切れた相手につなぎ直さない（PC で確認）
- 待ち受ける側の `CONFIG_MROS_Z_ZENOH_LEASE_MS` は、既定が 10000 になる。接続のときに小さいほうへ揃うので、つなぐ側は変えなくてよい
- 既定（client）のままなら、動作は変わらない（`pub_string`、`sub_string`、`service_add_two_ints`、`qos` の H743 のファームが、変更前と同一）

### 実機での確認（2026-12-18、NUCLEO-H743ZI2 と ESP32-S3-DevKitC-1、String を 1 秒に 1 通）

どちらのファームにも、ルータの IP は含まれない。この表の確認では、ルータは同じネットワークで動いたまま（止めた状態は次の節）。H743 のログは即時出力（`CONFIG_LOG_MODE_IMMEDIATE=y`）にして数えた。

| 確認したこと | ESP32-S3 → H743 | H743 → ESP32-S3 |
|---|---|---|
| 5 分間の番号の連続 | 309 通、欠落 0 | 312 通、欠落 0 |
| 30 分の連続運転 | 1826 通、欠落 0、切断と再接続 0 回 | 1833 通、欠落 0、切断と再接続 0 回 |
| H743 をリセット | 3/3 復帰（8〜10 秒） | 3/3 復帰（8〜10 秒） |
| ESP32-S3 をリセット | 62/62 復帰（5〜15 秒） | 12/12 復帰（6〜14 秒） |
| H743 を 30 秒遅れて起動 | つながった（2/2） | つながった（2/2） |

リセットから復帰までに送られた分は届かない。復帰後の番号に欠落はない。

### ルータを止めた状態での確認（2026-12-19）

orin のルータ（`rmw_zenohd`）を止め、7447 番で何も待ち受けていないことを確かめてから、上と同じファームと手順で確認した。

| 確認したこと | ESP32-S3 → H743 | H743 → ESP32-S3 |
|---|---|---|
| 5 分間の番号の連続 | 309 通、欠落 0 | 310 通、欠落 0 |
| H743 をリセット | 3/3 復帰（8〜9 秒） | 3/3 復帰（6〜9 秒） |
| ESP32-S3 をリセット | 3/3 復帰（5〜8 秒） | 3/3 復帰（9〜10 秒） |
| H743 を 30 秒遅れて起動 | つながった（10 秒） | つながった（6 秒） |

ルータが動いているときと同じく、復帰後の番号に欠落や入れ違いはなかった。ボードのログにも、ルータの IP は出てこない。

### ROS 2 のノードとボードを直接つなぐ（2026-12-19）

ROS 2 のノードを listen にし、ボードを client にしてつなぐ。mros-z の設定は、`CONFIG_MROS_Z_LOCATOR` をノードの listen 先に向けるだけで、peer の設定は使わない。

```bash
# ROS 2 側（orin）。ルータにはつながず、7449 番で listen する
export ZENOH_CONFIG_OVERRIDE='listen/endpoints=["tcp/0.0.0.0:7449"];connect/endpoints=[];scouting/multicast/enabled=false'
export ZENOH_ROUTER_CHECK_ATTEMPTS=1   # ルータを待たない（警告は出る）
python3 my_node.py
# ボード側（H743、client のまま）
west build -p -d build_direct -b nucleo_h743zi $W/sub_string -- '-DCONFIG_MROS_Z_LOCATOR="tcp/<ROS 2 の PC の IP>:7449"'
```

NUCLEO-H743ZI2 と orin（rclpy のノード）で、String を 1 秒に 1 通、番号を付けて確認した。ルータは動いたままだが、どちらもつないでいない。

| 確認したこと | ROS 2 → H743 | H743 → ROS 2 |
|---|---|---|
| 5 分間の番号の連続 | 300 通、欠落 0 | 301 通、欠落 0 |
| H743 をリセット | 2/2 復帰（3〜4 秒） | 2/2 復帰（3〜4 秒） |
| ROS 2 のノードを再起動 | 2/2 復帰（10 秒） | 2/2 復帰（10 秒） |

**ボードを listen にして ROS 2 のノードからつなぐ形は、使えない。** `ros2 topic pub` から H743 への送信は 38 通すべて届いたが、H743 から `ros2 topic echo` への送信は、5 回とも 12〜20 秒で止まった。

- `ros2 topic echo` が自動で起動するデーモンも H743 につなぎ、2 つのセッションのトークンの番号（どちらも 1 から）が衝突した。H743 は片方を `-108` で切り、相手が 1 秒ごとにつなぎ直して、TCP の接続の枠（`CONFIG_NET_MAX_CONN=8`）が尽きた。原因は下の「制限」の最初の項目と同じで、ROS 2 側の番号は変えられない
- `--no-daemon` でも止まった。最初に「10 秒間応答なし」で切られ、そのあと `-108` が続いた。最初の切断の理由は未確認

### scouting でルータや ROS 2 のノードを探す（2026-12-19）

client で `CONFIG_MROS_Z_LOCATOR` を空にすると、マルチキャスト（`udp/224.0.0.224:7446`）の scouting で相手を探し、最初に返事をした相手につなぐ。IP をファームに書かなくてよい。切れたあとも、探し直してつなぐ。

```bash
west build -p -d build_scout -b nucleo_h743zi $W/sub_string -- \
  '-DCONFIG_MROS_Z_LOCATOR=""' -DCONFIG_MROS_Z_CONNECT_TIMEOUT_MS=-1
```

| 設定 | 意味 |
|---|---|
| `CONFIG_MROS_Z_SCOUTING_TIMEOUT_MS` | 1 回の scouting で返事を待つ時間（既定 1000） |
| `CONFIG_MROS_Z_SCOUTING_WHAT` | 探す相手。1: ルータだけ、2: peer だけ、3: 両方（既定） |
| `CONFIG_MROS_Z_CONNECT_TIMEOUT_MS` | 見つからないときに探し続ける時間。`-1` は見つかるまで、`0` は 1 回だけ（既定） |

- **相手が scouting に返事をする設定になっている必要がある。** rmw_zenohd と ROS 2 のノードは、既定では返事をしない（`scouting/multicast/enabled: false`）。`ZENOH_CONFIG_OVERRIDE='scouting/multicast/enabled=true'` などで有効にする
- zenoh-pico は自分では返事をしない。ボードを見つけてもらうには、待ち受ける側のボードに `CONFIG_MROS_Z_SCOUTING_ANSWER` を付ける（次の節）
- 既定（locator を指定）のファームは、コードが 248 バイト増える（`pub_string`、H743）

NUCLEO-H743ZI2 と orin で確認した。既存のルータ（7447 番）は返事をしない設定のまま変えず、返事をする相手を別のポートで起動した。

| 確認したこと | A: `sub_string`、相手は ROS 2 のノード | B: `pub_string`、相手は 2 つ目の rmw_zenohd |
|---|---|---|
| 相手がいない間 | 探し続けた（26 回）。相手を起動して 6 秒で受信 | ルータだけを探す設定（`WHAT=1`）で、返事をする ROS 2 のノード（peer）にはつながず、探し続けた（30 回）。ルータを起動して 6 秒で受信 |
| 2 分間の番号の連続 | 115 通、欠落 0 | 116 通、欠落 0 |
| 相手を止めて 10 秒後に再起動 | 探し直してつながった（相手の起動から約 6 秒）。欠落 0 | 同じ（約 6 秒）。欠落 0 |
| H743 をリセット | 2/2 つながった（6〜7 秒） | 2/2 つながった（6〜7 秒） |

B では、ROS 2 側の受信のノードを 2 つ目の rmw_zenohd につないで受け取った。既定の設定（ルータの IP を指定）でも、`pub_string` と `service_add_two_ints` が、これまでどおり動くことを `tools/hw_test.sh` で確認した。

### ボードが scouting に返事をする（#63、2026-12-20）

peer（`CONFIG_MROS_Z_MODE_PEER`）のボードに `CONFIG_MROS_Z_SCOUTING_ANSWER=y` を付けると、`udp/224.0.0.224:7446` で Scout を受け、listen している locator を Hello で返す。locator が `0.0.0.0` なら、ボードの IP に置き換える。これで、locator を空にしたボード（client）、PC の zenoh-pico、マルチキャストの scouting を有効にした ROS 2 のノードが、IP を書かずにボードを見つけてつなげる。

```bash
# 待ち受ける側（H743）。見つけてもらう
west build -p -d build_answer -b nucleo_h743zi $W/sub_string -- \
  -DCONFIG_MROS_Z_MODE_PEER=y -DCONFIG_MROS_Z_SCOUTING_ANSWER=y
# つなぐ側（ESP32-S3）。locator を空にし、peer を探す
west build -p -d build_find -b esp32s3_devkitc/esp32s3/procpu $W/pub_string -- \
  -DEXTRA_CONF_FILE=... '-DCONFIG_MROS_Z_LOCATOR=""' -DCONFIG_MROS_Z_CONNECT_TIMEOUT_MS=-1 \
  -DCONFIG_MROS_Z_RANDOM_ENTITY_ID=y -DCONFIG_MROS_Z_SCOUTING_WHAT=2
```

- zenoh-pico 1.10.2 には返事をする機能がないので、mros-z の側でスレッドを 1 つ動かす（`src/mros_z_scout.c`）。Scout と Hello の読み書きには zenoh-pico の内部の関数を使うので、zenoh-pico を更新するときは確認する
- マルチキャストのグループには、zenoh-pico ではなく Zephyr のソケットで参加する（zenoh-pico の Zephyr 版は、参加の条件が逆。本家 PR [#1364](https://github.com/eclipse-zenoh/zenoh-pico/pull/1364)）。このため IGMP（`CONFIG_NET_IPV4_IGMP`）を有効にする
- Hello は、Scout の送り元にユニキャストで返す
- 増える量（`sub_string`、peer、H743、2026-12-21）: FLASH（text+data）170,968 → 176,456（+5,488）、RAM（data+bss）+2,581（大半はスレッドのスタック 2,048、`CONFIG_MROS_Z_SCOUTING_ANSWER_STACK_SIZE`）。UDP のソケットが 1 つ増える
- peer のときは、`CONFIG_NET_MAX_CONN` の既定を 8 にしている（mros-z の Kconfig）。サンプルは IPv6 を無効にしたので、Zephyr の既定が 4 になり、orin の ROS 2 のノードがつなぎ直すうちに `Not enough connection contexts` で接続を受けられなくなった
- **ROS 2 のノードから見つけてもらうときは、ノード側に `scouting/multicast/autoconnect_strategy="always"` も付ける。** rmw_zenoh の既定は、peer 同士では `greater-zid`（自分の zid の方が大きいときだけ自分からつなぐ）。ボードの zid の方が大きいと、ノードは Hello を受けてもつながず、ボードからもつながないので、つながらない。zid は起動のたびに変わるので、付けないと半分くらいの確率でつながらない（orin で、付けずに 8 回中 3 回つながらなかった。付けて 7 回中 7 回つながった）

NUCLEO-H743ZI2（待ち受ける側、`sub_string`）で確認した。

| 探す側 | 結果 |
|---|---|
| PC の zenoh-pico の `z_scout` | `Hello { whatami: "Peer", locators: ["tcp/192.168.0.20:7447"] }` を受け取った |
| ESP32-S3（`pub_string`、locator は空、`WHAT=2`） | 1 回目の scouting で見つけた。2 分間 120 通、欠落 0。H743 のリセット 2/2（7〜10 秒）、ESP32-S3 のリセット 2/2（17〜18 秒）、H743 を 30 秒止めて両方を起動し直す（6 秒）で、見つけ直してつながり、欠落 0 |
| orin の ROS 2 の talker（`ZENOH_CONFIG_OVERRIDE='connect/endpoints=[];listen/endpoints=[];scouting/multicast/enabled=true'`、`ZENOH_ROUTER_CHECK_ATTEMPTS=1`） | ボードを見つけてつながり、39 通すべてを受信した（`Duplicate token id` は出なかった） |
| 同上に `scouting/multicast/autoconnect_strategy="always"` を足す（2026-12-21、main の分割を取り込んだ後） | 7 回中 7 回、ボードを見つけてつながり、送った 58〜59 通すべてを受信した |
| ESP32-S3（同上の `pub_string`、2026-12-21、main の分割を取り込んだ後） | 1 回目の scouting で見つけてつながり、H743 が受信した |
| 同上（2026-12-21、main の `729faf6`） | H743 のリセット 5/5（1〜9 秒で受信に戻る）。orin の talker から 30 分、1,799 通すべてを受信。PC の `z_scout` で 5/5 見つけた |
| orin の talker を止めて起動し直す（2026-12-21） | 修正前: 0/5。H743 が新しい接続を、つなぐたびに「`Duplicate token id 12`」（エラー -108）で切る。90 秒待っても戻らない。**zenoh-pico に修正を当てた後: 5/5（4 秒で受信に戻る）** |
| orin の peer を 2 つ（talker と `ros2 topic pub`）時間差でつなぐ（2026-12-21） | 修正前（talker 48 通、`ros2 topic pub` 34/34 通）も後（49 通、33/33 通）も、両方の通信をすべて受信 |
| ESP32-S3（`pub_string`、`CONFIG_MROS_Z_RANDOM_ENTITY_ID` なし）を、H743 につないだままリセット（2026-12-21） | 修正前 1/5（2 回目から受信に戻らない）。修正後 5/5 |
| ESP32-S3（`pub_string`、`RANDOM_ENTITY_ID` あり）を 20 回リセットし、H743 のヒープ（`k_malloc` の使用量）を測る（2026-12-21） | 修正前: 1 回ごとに 728 バイト増える（12,624 → 27,184）。0001 だけ: 344 バイトずつ（12,500 → 19,380）。**0001 + 0002: 増えない**（12,500 のまま。古い接続が lease で片付くまでの間だけ 13,800） |
| orin の ROS 2 のノードを 2 つ H743（待ち受け）につなぎ、片方を強制終了して起動し直す（2026-12-24、zenoh-pico は変更なし） | `src/mros_z_zenoh_hooks.c` の対応なし: 0/5（2 つ目のノードと送受信できない）。**対応あり: 5/5。さらに 15 回起動し直しても、切断後のヒープは 15,912 バイトのまま** |

ROS 2 のノードが見つけてつなぐ形は、上の「ROS 2 のノードとボードを直接つなぐ」でボードが listen する形と同じ。上の表のとおり、ノード 2 つの同時の接続では切れなかった。ros2cli の daemon を含め、もっと多い場合は確認していない。

### 制限（zenoh-pico 1.10.2）

- 待ち受ける側は、相手の liveliness トークンを、全接続で共通の番号の表に入れ、切断しても消さない（`src/session/liveliness.c`）。番号は起動のたびに 1 から始まるので、`CONFIG_MROS_Z_RANDOM_ENTITY_ID` が無いと、再起動した相手を `Duplicate token id` として毎回切断する
  - **2026-12-24 から、mros-z は zenoh-pico を変更せず、`src/mros_z_zenoh_hooks.c` で避ける**（受信した宣言の番号に相手の番号を足し、相手が切れたら、その相手のトークンと宣言の記録を消す）。2026-12-21〜24 は、zenoh-pico に修正を当てていた（`patches/zenoh-pico-1.10.2/for-1.10.2/0001-liveliness-scope-remote-tokens-per-peer.patch`。以下は、その修正の説明）。トークンを（相手, 番号）で持ち、相手が切れたら（read タスクが切断を見つけたとき、lease 切れのとき）、その相手のトークンを取り消す。liveliness の購読者（Client の Server の監視）にも、取り消しとして届く。H743 の FLASH は +128 バイト（`sub_string`、peer）
  - 修正の後、起動し直した ROS 2 のノードは、つながり直せるようになった（上の表）。`CONFIG_MROS_Z_RANDOM_ENTITY_ID` は、今のまま残す（修正の後のボード同士の試験は、上の表の ESP32-S3 の 5 回だけ）
  - 下の、ヒープが減る問題の残りは、相手が宣言したもの（購読者・queryable・トークン）の記録（`src/session/interest.c` の `_remote_declares`）だった。番号と種類だけで探し、相手が切れても消さない。2 つ目の修正（`0002-interest-scope-remote-declares-per-peer.patch`）で、記録を（相手, 番号, 種類）で探し、相手が切れたらその相手の記録を消す。2 つの修正で、ヒープは増えなくなった（上の表）
  - 本家の main では、宣言の記録の問題は直っている。トークンの問題は残っていて、PR 案がある（未投稿。[patches/zenoh-pico-1.10.2/](../patches/zenoh-pico-1.10.2/README.md)、2026-12-24 に確認）
- （修正前の記録。今は直っている）消えないトークンのため、**つなぐ側が再起動するたびに、待ち受ける側のヒープが 728 バイトずつ減る**（publisher 1 つの ESP32-S3 を 50 回リセットして、12,800 → 49,200 バイト）。待ち受ける側（H743、`CONFIG_HEAP_MEM_POOL_SIZE=150000`）で使える総量は、実機で読むと 149,572 バイトだった。計算上は (149,572 − 12,800 − 一時的な増加 約 2,000) ÷ 728 で、約 185 回で使い切る（使い切るまでの試験はしていない）。待ち受ける側を再起動すると戻る。リセットが無ければ、30 分間増えなかった
- つなぐ側が再起動すると、待ち受ける側は、古い接続が lease で片付くまで（10 秒前後）CPU を使い続け、優先度の低いスレッド（ログの出力など）が動かない。`CONFIG_ZENOH_PICO_RUNTIME_IDLE_READ_TASK_SLEEP` では直らなかった
- 確認していないこと: 3 台以上の接続、Service / Action / Parameter、分割が要る大きなメッセージ、30 分を超える連続運転、ROS 2 のノードが 2 つ以上あるときの直接の接続、ボードを先に起動したときの直接の接続、Wi-Fi の AP の切断、マルチキャストの通信（UDP の peer）、返事をするボードの Wi-Fi の再接続、相手が複数返事をしたときの選び方

