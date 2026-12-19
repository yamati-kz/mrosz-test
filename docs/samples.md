# サンプル別の確認手順（echoback / echoreply / mturtle_teleop）

[← README に戻る](../README.md)

## echoback_string（mros2-mbed / mros2-esp32 と同じサンプル）

マイコンが `/to_linux` へ String を 1 秒周期で publish し、ROS 2 側が折り返した `/to_stm` を subscribe して表示する。

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/echoback_string -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
picocom -q -b 115200 /dev/ttyACM0
```

ROS 2 側（`rmw_zenohd` を起動した状態で）、`/to_linux` を `/to_stm` へ折り返す。

```bash
source /opt/ros/jazzy/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 run topic_tools relay /to_linux /to_stm
```

コンソールに `publishing msg: 'Hello from mros-z onto STM32: N'` と `subscribed msg: 'Hello from mros-z onto STM32: N'` が、同じ番号で出れば合格。

## echoreply_string（mros2-mbed / mros2-esp32 と同じサンプル）

マイコンが `/to_stm` の String を subscribe し、受信した内容をそのまま `/to_linux` へ publish して返す。`echoback_string` と対になる。

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/echoreply_string -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
picocom -q -b 115200 /dev/ttyACM0
```

ROS 2 側（`rmw_zenohd` を起動した状態で、端末ごとに `source` と `export` が必要）。

```bash
# 端末 1: 返ってきた内容を表示する
ros2 topic echo /to_linux std_msgs/msg/String

# 端末 2: マイコンへ送る
ros2 topic pub -r 1 /to_stm std_msgs/msg/String "{data: 'hello'}"
```

マイコンに `subscribed msg: 'hello'` と `publishing msg: 'hello'` が出て、端末 1 に `data: hello` が届けば合格。

## mturtle_teleop（mros2-mbed と同じサンプル）

マイコンのシリアルコンソールから 1 文字ずつ読み、`/turtle1/cmd_vel` へ `geometry_msgs/msg/Twist` を publish する。キー配置は `teleop_twist_keyboard` と同じ（初期値は speed 0.5、turn 1.0）。

| キー | 動作 |
|---|---|
| `u` `i` `o` / `j` `k` `l` / `m` `,` `.` | 進む向き（`i` 前進、`,` 後退、`j` / `l` 左右に回転、`k` 停止、`u` `o` `m` `.` は前進・後退しながら回転） |
| `q` / `z` | 並進と回転の速さを 10% 上げる / 下げる |
| `w` / `x` | 並進の速さだけを 10% 上げる / 下げる |
| `e` / `c` | 回転の速さだけを 10% 上げる / 下げる |

```bash
west build -p always -b nucleo_h743zi mros-z/workspace/mturtle_teleop -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"
west flash -r openocd
picocom -q -b 115200 /dev/ttyACM0   # ここでキーを押す
```

ROS 2 側（`rmw_zenohd` を起動した状態で）、turtlesim を起動する。

```bash
ros2 run turtlesim turtlesim_node
```

- キー入力は Zephyr の `console_getchar()`（`CONFIG_CONSOLE_SUBSYS`、`CONFIG_CONSOLE_GETCHAR`）で読む。publish は入力を待つ `main()` のループから行い、`spin` は使わない
- mros2-mbed では QoS の都合で mROS 用の `mturtlesim` が必要だったが、rmw_zenoh では標準の `turtlesim` で動いた
- mros2-mbed との差分: CR / LF は無視する（端末の Enter で `ERROR: wrong command` が出ないように）。ノード名は他のサンプルと同じ `mros_z_node`

### 実機での確認（2026-12-14、NUCLEO-H743ZI2 と orin）

`tools/hw_test.sh` の `-s`（シリアルへのキー送信）と `PEER_EXPECT`（相手役の出力の判定）で、自動で確認した。orin 側は、画面なしで `turtlesim_node` を起動し、`workspace/mturtle_teleop/host/watch_turtle.py` で `/turtle1/cmd_vel` と `/turtle1/pose` を見る。

```bash
export PEER_CMD="ssh orin '. ~/ros2env.sh; (QT_QPA_PLATFORM=offscreen ros2 run turtlesim turtlesim_node >/dev/null 2>&1 &); sleep 3; python3 -u - --mturtle-watch' < workspace/mturtle_teleop/host/watch_turtle.py"
export PEER_KILL="ssh orin \"pkill -f -- 'mturtle-watch|turtlesim_node'\""
export PEER_EXPECT="TURTLE MOVED" SEND_DELAY=10
tools/hw_test.sh mturtle_teleop -s 'iiiijjq,kxuoml.ec' -e "currently: speed 0.4950 / turn 1.0890" -t 90
```

| 項目 | 結果 |
|---|---|
| publish と受信 | マイコンの publish 13 回を、orin で 13 回とも受信。値も一致（例: `q` の後の `,` は `linear.x=-0.5500`、`x` の後の `u` は `linear.x=0.4950 angular.z=1.1000`） |
| turtlesim | `/turtle1/pose` が初期位置（x=5.544）から動いた（`TURTLE MOVED x=5.648`） |
| 速さの変更 | `q` `x` `e` `c` の後の表示が `speed 0.4950 / turn 1.0890` で、計算どおり |

注: orin 側の購読が立ち上がる前にキーを送ると、最初の数回の cmd_vel が届かなかった（購読が始まった後は取りこぼしなし。18 回中 18 回）。そのため `SEND_DELAY=10` で、キーを送る前に待つ。

