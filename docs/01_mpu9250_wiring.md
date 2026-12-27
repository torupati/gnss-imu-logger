# 01. MPU-9250 の配線（Teensy 4.1, SPI0）

回路図: [hardware/teensy_mpu9250/teensy_mpu9250.pdf](../hardware/teensy_mpu9250/teensy_mpu9250.pdf)（KiCad: `teensy_mpu9250.kicad_sch`）

![回路図](../hardware/teensy_mpu9250/teensy_mpu9250.svg)

## 1. 接続表

ピン番号は、ストロベリー・リナックス製モジュールの端子番号です。

| モジュール | 信号 | Teensy 4.1 | メモ |
|---|---|---|---|
| 1 VDD | 電源 | 3.3V | **VIN(5V) にはつながない**（MPU-9250 は最大 3.6 V） |
| 2 VDDIO | I/O 電源 | 3.3V | VDD と両方必要 |
| 3 SCL/SCLK | SPI クロック | 13 (SCK) | Teensy の近くに 100 Ω 前後の直列抵抗を入れる（47〜220 Ω） |
| 4 SDA/SDI | SPI MOSI | 11 (MOSI) | |
| 5 AD0/SDO | SPI MISO | 12 (MISO) | |
| 6 CS | チップセレクト | 10 | |
| 9 INT | データ準備完了割り込み | 2 | |
| 10 GND | GND | GND | GND はつなげるところすべてつなぐ |
| 11 FSYNC | 未使用 | GND | 未接続でも動く |
| 7, 8 AUX | 外部 I2C | 未接続 | |

## 2. 通電前の確認

1. テスターで、Teensy の 3.3V と GND の間がショートしていないこと。
2. USB をつないだら、モジュールの 1 VDD と 10 GND の間が約 3.3 V あること。
3. Teensy の 10 番ピンとモジュールの 6 CS の間が導通していること（1 列ずれやすい）。
