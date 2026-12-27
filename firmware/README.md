# firmware/

Teensy 4.1 用のスケッチです。1スケッチ1フォルダで、各フォルダが PlatformIO のプロジェクト（`platformio.ini`）を兼ねています。Arduino IDE でもそのまま開けるように、フォルダ名と `.ino` の名前をそろえています。

```bash
pio run -d firmware/mpu9250_sd_test -t upload   # ビルドして書き込み
pio device monitor -d firmware/mpu9250_sd_test  # シリアルモニタ
```

| スケッチ | 用途 | 状態 |
|---|---|---|
| [`mpu9250_spi_diag/`](mpu9250_spi_diag/) | MPU-9250 の SPI 配線診断。2秒ごとに MISO のアイドルレベルと、SPI モード0/3・100 kHz/1 MHz での `WHO_AM_I` を表示 | 実機で使用済み |
| [`mpu9250_sd_test/`](mpu9250_sd_test/) | MPU-9250 → Teensy 4.1 → microSD の記録テスト（200 Hz, 10 秒, INT 割り込み） | 2026-12-27 版で 1998 サンプル/10 秒・取りこぼし0を確認。az 補正・設定表示・温度表示を加えた最新版は実機未確認 |
