# gnss-imu-logger

IMU と GNSS の生データを、Teensy 4.1 の同じ時計で時刻付けして microSD に記録するロガーです。
記録したデータは PC に持ち帰り、[study_kalman_filter](https://github.com/torupati/study_kalman_filter) の EKF でのリプレイなど、自己位置推定のアルゴリズム検証などに使います。

## 現在の状態（2026-12-27）

| 段階 | 内容 | 状態 |
|---|---|---|
| 0 | 手持ちの MPU-9250 モジュールで IMU → Teensy 4.1 → SD 記録を確認 | **動作確認済み**（200 Hz・10 秒で 1998 サンプル、取りこぼし 0） |
| 1 | IMU を ICM-42688-P に替え、FIFO とタイムスタンプで記録 | 未着手 |
| 2 | GNSS 受信機（u-blox、型番未定）の UBX RAWX/SFRBX と PPS を同じ時計で記録 | 未着手 |
| 3 | Raspberry Pi を足してリアルタイム RTK（NTRIP） | 構想 |

既知の課題: このMPU-9250 モジュールは、静止時に Z 軸の加速度が約 +0.5 g ずれて読めます。原因は不明です。スケッチでは仮の補正値を引いています。

## 部品

| 品目 | 型番 | 状態 |
|---|---|---|
| マイコン | Teensy 4.1（Ethernet なし） | 入手済み |
| IMU（試験用） | InvenSense MPU-9250 モジュール（[ストロベリー・リナックス](https://strawberry-linux.com/catalog/items?code=12250)） | 入手済み・使用中 |
| GNSS | u-blox 受信機　+ アンテナ | 予定 |
| ブレッドボード | サンハヤト SRH-32 | 使用中 |
| microSD | Teensy 4.1 内蔵スロット（FAT32/exFAT） | 使用中 |

## フォルダ構成

```
firmware/   Teensy のスケッチ（1スケッチ1フォルダ）
hardware/   KiCad 回路図、配線図
docs/       配線、動作確認の手順、CSV の形式
```

## 手順書

1. [MPU-9250 の配線](docs/01_mpu9250_wiring.md)
2. [MPU-9250 の動作確認と記録](docs/02_mpu9250_test_procedure.md)

ログの列と単位は [CSV の形式](docs/csv_format.md) を参照してください。

## ライセンス

[MIT](LICENSE)
