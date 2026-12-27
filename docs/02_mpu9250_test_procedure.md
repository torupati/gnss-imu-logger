# 02. MPU-9250 の動作確認と記録

配線（[01](01_mpu9250_wiring.md)）を終え、microSD（FAT32/exFAT）を Teensy 4.1 のスロットに挿してから始めます。

## 1. SPI の配線診断: `firmware/mpu9250_spi_diag`

書き込むと、2 秒ごとに次のように表示されます。

```
MISO idle=1 | WHO_AM_I mode0@100k=0x71 mode3@100k=0x71 mode0@1M=0x71 mode3@1M=0x71
```

| 表示 | 意味 |
|---|---|
| すべて `0x71` | 正常。次へ進む |
| `MISO idle=0` | MISO（12 番）が GND とショートしているか、モジュール側で別の列に挿さっている |
| `MISO idle=1` で全部 `0x00` | モジュールに電源が来ていないか、CS/SCLK/SDI の配線の問題（まず電源レールの切れ目を確認） |
| `0xFF` | MISO の線が外れている |
| 速度やモードで値が変わる | ジャンパが長いか接触不良 |

## 2. 記録テスト: `firmware/mpu9250_sd_test`

設定（スケッチ先頭）: 200 Hz（`SMPLRT_DIV_VALUE = 4`）、`LOG_SECONDS = 10`、加速度 ±4 g、ジャイロ ±500 dps、DLPF 184 Hz、SPI モード3・1 MHz。

### 手順

1. **USB を 10 秒ほど抜いて IMU の電源を一度切ります。** スケッチを書き直しても IMU の電源は切れないので、前の実行で化けた設定が残ることがあります。
2. 基板を水平に置き、書き込んでシリアルモニタを開きます。
3. 記録中は動かさず、`Done` と `Mode` の行が出るまで待ちます。
4. microSD を PC に挿し、`IMU_000.CSV`, `IMU_001.CSV`, ...（実行ごとに番号が増える）を取り出します。

### 正常な出力の見方

```
WHO_AM_I = 0x71 (expected 0x71)
reg 0x19 = 0x04 (expected 0x04)
...                                         <- "<-- differs" が1行も出ないこと
Accel range: +-4 g  (8192.0 LSB/g)
Gyro range : +-500 dps (65.54 LSB/dps)
Sample rate: 200.0 Hz (1 kHz / (1 + 4)), gyro DLPF 184 Hz, accel DLPF 184 Hz
Accel offset correction [g]: x=0.000 y=0.000 z=0.500 (provisional)
accel offset regs: XA=0x16F2 YA=0x18CE ZA=0x23EC
INT_STATUS=0x01  raw az= 12280 | a[g]= ... 1.0000 ...  T=xx.xx C  INT pin=0   <- 値が毎回少しずつ変わること
Logging 10 s to IMU_000.CSV ...
t=  0.00 s  a[g]= ...                       <- 1秒ごとに最新サンプル
Done: 2000 samples written, 0 dropped (buffer overrun).
Mode: INT pin, INT pulses: 2000
Expected about 2000 samples.
```

| 確認項目 | 合格の目安 |
|---|---|
| `reg` の行 | `<-- differs` がない |
| `Mode` | `INT pin`（`polling (INT wire not working)` なら INT の線を確認。CSV は取れているが時刻の精度が落ちる） |
| サンプル数 | `Expected` とほぼ同じ（±数サンプル）、`dropped` が 0 |
| 水平に静置 | `a[g]` が約 (0, 0, 1.00)、`w[dps]` が 0 付近 |
| 90° 傾けて静置 | 下を向いた軸が約 1.00 g、z が約 0 |

`ACCEL_OFFSET_G` の z = 0.50 は、いま使っているモジュール専用の仮の値です。別の IMU に替えたら 0 に戻してください。

## 3. 解析

CSV の列は [csv_format.md](csv_format.md) の通りです。WSL2 側で、たとえば次のようにサンプル間隔と静止時の平均を確認します。

```python
import pandas as pd
df = pd.read_csv("IMU_000.CSV")
dt = df["t_us"].diff().dropna() * 1e-6
print(dt.describe())                       # 平均 0.005 s、ばらつきが小さいこと
print(df[["ax_g", "ay_g", "az_g", "gx_dps", "gy_dps", "gz_dps", "temp_c"]].mean())
```
