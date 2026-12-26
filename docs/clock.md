# NUCLEO-H743ZI2 を使うときの時計のずれ（#20）

[← README に戻る](../README.md)

## 使う前に知っておくこと

NUCLEO-H743ZI2 では、`create_wall_timer` や `k_timer` の周期が約 0.7〜1% 短くなる（500 ms 周期が 2.013 Hz になる）。mROS Z は、機種に依存する補正をしない。

## 原因

NUCLEO-H743ZI2 の HSE（8 MHz）は、水晶ではなく、ST-LINK が出す信号である。これが実際には約 8.06 MHz で、PLL の設定（÷2 ×240 ÷2）が正しくても、CPU は 480 MHz ではなく約 483.5 MHz で動く。Zephyr は 480 MHz のつもりで数えるので、`create_wall_timer` や `k_timer` の周期が、同じ割合だけ短くなる。

- ずれは一定ではない。約 5 分間の測定で、+6709〜+7931 ppm の範囲で変わった。以前の測定（2026-12-06）では約 +1.0%
- ST のフォーラムによると、この 8 MHz は ST-LINK のマイコンの内蔵発振器（HSI）から作られている（ST-LINK の内部は測っていない）

## 対処

| 必要な精度 | 対処 |
|---|---|
| 約 1% のずれでよい | 何もしない |
| 時刻や周期の精度が要る | ST-LINK の出力（MCO）を ST のツールで水晶由来の値に変え、PLL の設定も合わせる（未確認） |
| ソフトで補正したい | 以前の補正コード [clock_calib.c](https://github.com/yamati-kz/mrosz-test/blob/64c7789/platform/stm32/clock_calib.c) を、アプリ側に取り込む。LPTIM5 と LSE を使う |

以前の補正コードでは、500 ms 周期が 2.013 Hz から 2.000 Hz になった（2026-12-24、`ros2_talker`、orin の `ros2 topic hz`）。アプリ側に取り込んだ形では、確認していない。
