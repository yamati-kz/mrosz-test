# 初期の確認結果（2026-12 初旬）

[← README に戻る](../README.md)

## 確認結果

- `pub_string`: `ros2 topic echo /chatter` で受信できた
- `sub_string`: `ros2 topic pub` の String を受信できた
- `ros2 topic info -v /chatter` で、`mros_z_node` が Publisher / Subscription として表示された
- `ros2 node list` に `/mros_z_node` が表示された

## 残作業（初期の確認項目）

- [x] Nucleo-H743ZI2 でビルドを通す
- [x] `pub_string` → ROS 2（rmw_zenoh_cpp）の `ros2 topic echo /chatter` で受信
- [x] ROS 2 の `ros2 topic pub /chatter ...` → `sub_string` で受信
- [x] Nucleo-H743ZI2 固有の差異の確認（今回の範囲では、追加の overlay なしで動作）
- [x] `sub_string` の受信間隔が約 1.010 秒（送信は 1 Hz 指定）。マイコンの時計が約 1% 速いことが原因とみられる。[#20](https://github.com/yamati-kz/mrosz-test/issues/20) で、タイマを補正するようにした（[clock.md](clock.md)）

