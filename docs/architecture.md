# システム全体の考え方

[← README に戻る](../README.md)

## mROS Z とは

Zephyr RTOS と Zenoh（zenoh-pico）向けの軽量ランタイム。
rclcpp 互換の API でマイコンのアプリを書き、ROS 2（rmw_zenoh）のノードと Zenoh で通信する。

## 設計の考え方

1. **アプリは全ボード共通にする。** `workspace/` のサンプルは、`-b` を変えてビルドする
2. **機種依存を減らす。** 機種固有の事情は、できるだけコードではなく使い方の文書に書く（例: [clock.md](clock.md)）
3. **最上位のディレクトリを増やさない。** ボードの設定は `platform/`、型定義は `interfaces/` にまとめる
4. **変更した場所から、ビルドが必要なボードが分かるようにする**
5. **使う機能だけをリンクする**（[footprint.md](footprint.md)）

## 違いを置く場所

| 違いの種類 | 置き場所 |
|---|---|
| 共通の処理 | `src/`、`include/` |
| 有線・Wi-Fi 共通のネットワーク設定 | `platform/mros_z-platform.cpp` |
| Wi-Fi 固有のコード | `platform/wifi/` |
| 有線 LAN 固有のコード（今はコードなし） | `platform/ethernet/` |
| メーカごとの設定値 | `platform/boards/<メーカ>/Kconfig` |
| 型番ごとの設定値 | `platform/boards/<メーカ>/Kconfig.<系列>` |
| ビルド対象のボード | `platform/boards/<メーカ>/targets` |

## ビルドを減らす

- `tools/affected.sh` が、`main` との差分から、ビルドが必要なボードを表示する
- ビルド先をボードとサンプルごとに分けて残すと（`west config build.dir-fmt "build/{board}/{app}"`）、差分ビルドになる
- 共通部分（`src/` など）を変えたときは、全ボードのビルドが必要
- マイコンが違えば OBJ は共有できない。初回のビルドは、ボードごとに必要
