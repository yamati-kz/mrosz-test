# mros-z

Zephyr RTOS と Zenoh（zenoh-pico）向けの軽量ランタイム。ROS 2（rmw_zenoh）のノードと、Zenoh を介して通信する。

> 状態: **#5「とにかく動かす」の途中**。試作 `zenoh_zephyr_litex` の処理を `src/` へ移植済みだが、
> **実機（Nucleo-H743ZI2）でのビルド・動作確認はまだ**。

## 当面の対象（#5）

- Topic は `std_msgs/msg/String` のみ
- Zenoh は client モード
- 評価ボード: ST Nucleo-H743ZI2（Zephyr のボード名 `nucleo_h743zi`）
- Zephyr 本体と zenoh-pico は、このリポジトリに含めず、`west.yml` で外から取得する

## ディレクトリ構成（mros2-mbed / mros2-esp32 に準拠）

```
mros-z/
├── CMakeLists.txt       # Zephyr モジュールのビルド定義
├── Kconfig              # CONFIG_MROS_Z, CONFIG_MROS_Z_LOCATOR など
├── west.yml             # Zephyr と zenoh-pico を外から参照（含めない）
├── zephyr/module.yml    # Zephyr モジュールとして登録するための定義
├── include/mros_z/      # 公開ヘッダ
├── src/                 # mros-z 本体
└── workspace/           # サンプル（mros2 系と同じ名前の置き場）
    ├── common/          #   サンプル共通（DHCP 待ちなど）
    ├── pub_string/      #   /chatter に String を publish
    └── sub_string/      #   /chatter の String を受信
```

## ビルド手順

前提: Zephyr SDK（Arm 用ツールチェイン）、west、Python venv は導入済みとする。

```bash
# 1. ワークスペースを作る（Zephyr と zenoh-pico が一緒に取得される）
mkdir ~/mros-z_ws && cd ~/mros-z_ws
west init -m https://github.com/mROS-base/mros-z --mr main .
west update
west zephyr-export
pip install -r zephyr/scripts/requirements.txt

# 2. ビルド（ルータの locator は環境に合わせて指定する）
west build -b nucleo_h743zi mros-z/workspace/pub_string -p -- \
  -DCONFIG_MROS_Z_LOCATOR=\"tcp/<ホストIP>:7447\"

# 3. 書き込み
west flash
```

コンソールは ST-LINK の仮想 COM ポート（115200 8N1）。

## 動作確認の構成（実装が済んだあと）

```
[Nucleo-H743ZI2] --TCP--> [zenohd ルータ(ホスト)] <--> [ROS 2 (rmw_zenoh_cpp)]
```

- ホストで `zenohd` を起動する
- ROS 2 側は `RMW_IMPLEMENTATION=rmw_zenoh_cpp` を指定し、`ros2 topic echo /chatter` で受信、
  `ros2 topic pub /chatter std_msgs/msg/String ...` で送信する

## 残作業（#5）

- [ ] Nucleo-H743ZI2 でビルドを通す（`west build -b nucleo_h743zi ...`）
- [ ] `pub_string` → ROS 2（rmw_zenoh_cpp）の `ros2 topic echo /chatter` で受信できること
- [ ] ROS 2 の `ros2 topic pub /chatter ...` → `sub_string` で受信できること
- [ ] Nucleo-H743ZI2 固有の差異の確認（Zephyr 公式ドキュメントに ZI2 の記載がないため）
