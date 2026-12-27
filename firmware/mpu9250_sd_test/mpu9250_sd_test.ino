// MPU-9250 (Strawberry Linux module) -> Teensy 4.1 SPI -> microSD CSV logger test
//
// Wiring (SPI0):
//   module 1 VDD    -> 3.3V        module 6 CS     -> pin 10
//   module 2 VDDIO  -> 3.3V        module 9 INT    -> pin 2
//   module 3 SCLK   -> pin 13      module 10 GND   -> GND
//   module 4 SDI    -> pin 11      module 11 FSYNC -> GND
//   module 5 SDO    -> pin 12      module 7/8 AUX  -> not connected
//
// Records accel/gyro/temp at 200 Hz for LOG_SECONDS to IMU_xxx.CSV on the
// built-in microSD slot. Each sample is read inside the data-ready interrupt
// and timestamped with micros() and the CPU cycle counter, then written to
// the card from loop(), so SD write stalls do not drop samples.

#include <SD.h>
#include <SPI.h>

// ---- settings ----
const int PIN_CS = 10;
const int PIN_INT = 2;
const uint32_t LOG_SECONDS = 10;
const uint8_t SMPLRT_DIV_VALUE = 4;  // 1 kHz / (1 + 4) = 200 Hz
const SPISettings SPI_SETTINGS(1000000, MSBFIRST, SPI_MODE3);  // 1 MHz is valid for all registers

// ---- MPU-9250 registers ----
const uint8_t REG_SMPLRT_DIV = 0x19;
const uint8_t REG_CONFIG = 0x1A;
const uint8_t REG_GYRO_CONFIG = 0x1B;
const uint8_t REG_ACCEL_CONFIG = 0x1C;
const uint8_t REG_ACCEL_CONFIG2 = 0x1D;
const uint8_t REG_INT_PIN_CFG = 0x37;
const uint8_t REG_INT_ENABLE = 0x38;
const uint8_t REG_INT_STATUS = 0x3A;
const uint8_t REG_ACCEL_XOUT_H = 0x3B;
const uint8_t REG_USER_CTRL = 0x6A;
const uint8_t REG_PWR_MGMT_1 = 0x6B;
const uint8_t REG_WHO_AM_I = 0x75;
const uint8_t WHO_AM_I_MPU9250 = 0x71;

const float ACCEL_LSB_PER_G = 8192.0f;   // +-4 g
const float GYRO_LSB_PER_DPS = 65.5f;    // +-500 dps

// Provisional zero-offset correction for THIS module only: at rest it reads about +0.5 g too much on Z
// (1.50 g level, ~0.58 g when tilted 90 deg). Set to 0 for another module, or after a proper calibration.
const float ACCEL_OFFSET_G[3] = {0.0f, 0.0f, 0.50f};

float tempC(int16_t raw) { return raw / 333.87f + 21.0f; }

// ---- sample ring buffer (filled in ISR, drained in loop) ----
struct Sample {
  uint32_t t_us;
  uint32_t cyc;
  int16_t ax, ay, az, temp, gx, gy, gz;
};
const uint32_t BUF_SIZE = 1024;  // power of two, ~5 s at 200 Hz
volatile Sample buf[BUF_SIZE];
volatile uint32_t head = 0;      // written by ISR
volatile uint32_t overruns = 0;
uint32_t tail = 0;               // read by loop

volatile uint32_t intPulses = 0;  // data-ready pulses seen on the INT pin
IntervalTimer pollTimer;          // fallback when no INT pulses arrive
bool polling = false;

File logFile;
bool logging = false;
uint32_t startMs = 0;
uint32_t written = 0;

void writeReg(uint8_t reg, uint8_t value) {
  SPI.beginTransaction(SPI_SETTINGS);
  digitalWrite(PIN_CS, LOW);
  delayMicroseconds(1);
  SPI.transfer(reg & 0x7F);
  SPI.transfer(value);
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
  delayMicroseconds(2);  // keep CS high long enough so the IMU sees the end of the frame
}

void readRegs(uint8_t reg, uint8_t *dst, size_t n) {
  SPI.beginTransaction(SPI_SETTINGS);
  digitalWrite(PIN_CS, LOW);
  delayMicroseconds(1);
  SPI.transfer(reg | 0x80);
  for (size_t i = 0; i < n; i++) dst[i] = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
  delayMicroseconds(2);  // CS high time between frames
}

uint8_t readReg(uint8_t reg) {
  uint8_t v;
  readRegs(reg, &v, 1);
  return v;
}

void readSample(uint32_t cyc, uint32_t t_us);

void onIntPin() {
  uint32_t cyc = ARM_DWT_CYCCNT;
  uint32_t t_us = micros();
  intPulses++;
  readSample(cyc, t_us);
}

// Fallback: poll INT_STATUS at 2 kHz and read when RAW_DATA_RDY is set
void onPollTimer() {
  uint32_t cyc = ARM_DWT_CYCCNT;
  uint32_t t_us = micros();
  if (readReg(REG_INT_STATUS) & 0x01) readSample(cyc, t_us);
}

void readSample(uint32_t cyc, uint32_t t_us) {
  uint8_t raw[14];
  readRegs(REG_ACCEL_XOUT_H, raw, sizeof(raw));  // also clears the interrupt status

  if (head - tail >= BUF_SIZE) {  // buffer full: drop this sample
    overruns++;
    return;
  }
  volatile Sample &s = buf[head & (BUF_SIZE - 1)];
  s.t_us = t_us;
  s.cyc = cyc;
  s.ax = (int16_t)((raw[0] << 8) | raw[1]);
  s.ay = (int16_t)((raw[2] << 8) | raw[3]);
  s.az = (int16_t)((raw[4] << 8) | raw[5]);
  s.temp = (int16_t)((raw[6] << 8) | raw[7]);
  s.gx = (int16_t)((raw[8] << 8) | raw[9]);
  s.gy = (int16_t)((raw[10] << 8) | raw[11]);
  s.gz = (int16_t)((raw[12] << 8) | raw[13]);
  head++;
}

bool setupImu() {
  writeReg(REG_PWR_MGMT_1, 0x80);  // device reset
  delay(100);
  writeReg(REG_USER_CTRL, 0x10);   // I2C_IF_DIS: SPI only
  writeReg(REG_PWR_MGMT_1, 0x01);  // clock: PLL with gyro reference
  writeReg(0x6C, 0x00);            // PWR_MGMT_2: enable all accel and gyro axes
  writeReg(0x23, 0x00);            // FIFO_EN: FIFO not used here
  delay(10);

  uint8_t who = readReg(REG_WHO_AM_I);
  Serial.printf("WHO_AM_I = 0x%02X (expected 0x%02X)\n", who, WHO_AM_I_MPU9250);
  if (who != WHO_AM_I_MPU9250) return false;

  writeReg(REG_CONFIG, 0x01);            // gyro DLPF 184 Hz, internal rate 1 kHz
  writeReg(REG_SMPLRT_DIV, SMPLRT_DIV_VALUE);
  writeReg(REG_GYRO_CONFIG, 0x08);       // +-500 dps
  writeReg(REG_ACCEL_CONFIG, 0x08);      // +-4 g
  writeReg(REG_ACCEL_CONFIG2, 0x01);     // accel DLPF 184 Hz
  writeReg(REG_INT_PIN_CFG, 0x10);       // active high, push-pull, 50 us pulse, cleared by any read
  writeReg(REG_INT_ENABLE, 0x01);        // raw data ready interrupt
  delay(50);

  // Diagnostics: read back the configuration and check that the sensor is sampling
  const uint8_t regs[] = {REG_SMPLRT_DIV, REG_CONFIG, REG_GYRO_CONFIG, REG_ACCEL_CONFIG, REG_ACCEL_CONFIG2,
                          REG_INT_PIN_CFG, REG_INT_ENABLE, REG_USER_CTRL, REG_PWR_MGMT_1, 0x6C /*PWR_MGMT_2*/, 0x23 /*FIFO_EN*/};
  const uint8_t expect[] = {SMPLRT_DIV_VALUE, 0x01, 0x08, 0x08, 0x01, 0x10, 0x01, 0x10, 0x01, 0x00, 0x00};
  for (size_t i = 0; i < sizeof(regs); i++) {
    uint8_t v = readReg(regs[i]);
    Serial.printf("reg 0x%02X = 0x%02X (expected 0x%02X)%s\n", regs[i], v, expect[i], v == expect[i] ? "" : "  <-- differs");
  }
  // Print the measurement settings, decoded from what the IMU actually holds
  {
    const int accelFs[] = {2, 4, 8, 16};
    const int gyroFs[] = {250, 500, 1000, 2000};
    uint8_t ac = readReg(REG_ACCEL_CONFIG), gc = readReg(REG_GYRO_CONFIG), div = readReg(REG_SMPLRT_DIV);
    int afs = accelFs[(ac >> 3) & 0x03], gfs = gyroFs[(gc >> 3) & 0x03];
    Serial.printf("Accel range: +-%d g  (%.1f LSB/g)\n", afs, 32768.0f / afs);
    Serial.printf("Gyro range : +-%d dps (%.2f LSB/dps)\n", gfs, 32768.0f / gfs);
    Serial.printf("Sample rate: %.1f Hz (1 kHz / (1 + %d)), gyro DLPF 184 Hz, accel DLPF 184 Hz\n", 1000.0f / (1 + div), div);
    Serial.printf("Accel offset correction [g]: x=%.3f y=%.3f z=%.3f (provisional)\n",
                  ACCEL_OFFSET_G[0], ACCEL_OFFSET_G[1], ACCEL_OFFSET_G[2]);
  }

  // Accelerometer offset registers (factory trim, 15-bit, 0.98 mg/LSB). Corrupted values shift the accel reading.
  uint8_t offs[8];
  readRegs(0x77, offs, 8);  // XA_OFFS_H/L, (0x79 reserved), YA_OFFS_H/L, (0x7C reserved), ZA_OFFS_H/L
  Serial.printf("accel offset regs: XA=0x%02X%02X YA=0x%02X%02X ZA=0x%02X%02X\n",
                offs[0], offs[1], offs[3], offs[4], offs[6], offs[7]);
  for (int i = 0; i < 5; i++) {
    uint8_t st = readReg(REG_INT_STATUS);
    uint8_t raw[14];
    readRegs(REG_ACCEL_XOUT_H, raw, sizeof(raw));
    int16_t ax = (int16_t)((raw[0] << 8) | raw[1]), ay = (int16_t)((raw[2] << 8) | raw[3]), az = (int16_t)((raw[4] << 8) | raw[5]);
    int16_t t = (int16_t)((raw[6] << 8) | raw[7]);
    int16_t gx = (int16_t)((raw[8] << 8) | raw[9]), gy = (int16_t)((raw[10] << 8) | raw[11]), gz = (int16_t)((raw[12] << 8) | raw[13]);
    Serial.printf("INT_STATUS=0x%02X  raw az=%6d | a[g]=%7.4f %7.4f %7.4f  w[dps]=%8.3f %8.3f %8.3f  T=%.2f C  INT pin=%d\n", st, az,
                  ax / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[0], ay / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[1], az / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[2],
                  gx / GYRO_LSB_PER_DPS, gy / GYRO_LSB_PER_DPS, gz / GYRO_LSB_PER_DPS, tempC(t), digitalRead(PIN_INT));
    delay(100);
  }
  return true;
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {
  }

  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  pinMode(PIN_INT, INPUT);
  SPI.begin();
  delay(100);  // MPU-9250 start-up time

  if (!setupImu()) {
    Serial.println("MPU-9250 not found. Check wiring (CS/SCLK/SDI/SDO, 3.3V, GND).");
    while (true) delay(1000);
  }

  if (!SD.begin(BUILTIN_SDCARD)) {
    Serial.println("SD card init failed. Is a FAT32/exFAT card inserted?");
    while (true) delay(1000);
  }
  char name[16];
  for (int i = 0; i < 1000; i++) {
    snprintf(name, sizeof(name), "IMU_%03d.CSV", i);
    if (!SD.exists(name)) break;
  }
  logFile = SD.open(name, FILE_WRITE);
  if (!logFile) {
    Serial.println("Could not create log file.");
    while (true) delay(1000);
  }
  logFile.println("t_us,cycles,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,temp_c");
  Serial.printf("Logging %lu s to %s ...\n", (unsigned long)LOG_SECONDS, name);

  readReg(REG_ACCEL_XOUT_H);  // clear any pending interrupt
  startMs = millis();
  logging = true;
  attachInterrupt(digitalPinToInterrupt(PIN_INT), onIntPin, RISING);
}

void loop() {
  if (!logging) return;

  // No pulses on the INT pin after 200 ms: check the INT wire, and keep logging by polling
  if (!polling && intPulses == 0 && millis() - startMs > 200) {
    detachInterrupt(digitalPinToInterrupt(PIN_INT));
    Serial.println("WARNING: no pulses on INT (pin 2). Check the INT wire. Falling back to polling INT_STATUS.");
    polling = true;
    pollTimer.begin(onPollTimer, 500);  // every 500 us
  }

  // drain the ring buffer to the card
  while (tail != head) {
    Sample s;
    noInterrupts();
    s.t_us = buf[tail & (BUF_SIZE - 1)].t_us;
    s.cyc = buf[tail & (BUF_SIZE - 1)].cyc;
    s.ax = buf[tail & (BUF_SIZE - 1)].ax;
    s.ay = buf[tail & (BUF_SIZE - 1)].ay;
    s.az = buf[tail & (BUF_SIZE - 1)].az;
    s.temp = buf[tail & (BUF_SIZE - 1)].temp;
    s.gx = buf[tail & (BUF_SIZE - 1)].gx;
    s.gy = buf[tail & (BUF_SIZE - 1)].gy;
    s.gz = buf[tail & (BUF_SIZE - 1)].gz;
    tail++;
    interrupts();

    logFile.printf("%lu,%lu,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%.2f\n",
                   (unsigned long)s.t_us, (unsigned long)s.cyc,
                   s.ax / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[0], s.ay / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[1],
                   s.az / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[2],
                   s.gx / GYRO_LSB_PER_DPS, s.gy / GYRO_LSB_PER_DPS, s.gz / GYRO_LSB_PER_DPS,
                   tempC(s.temp));
    written++;

    // once per second, show the latest sample on the serial monitor
    if (written % 200 == 1) {
      Serial.printf("t=%6.2f s  a[g]=%7.4f %7.4f %7.4f  w[dps]=%8.3f %8.3f %8.3f  T=%.2f C\n",
                    (millis() - startMs) / 1000.0f,
                    s.ax / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[0], s.ay / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[1],
                    s.az / ACCEL_LSB_PER_G - ACCEL_OFFSET_G[2],
                    s.gx / GYRO_LSB_PER_DPS, s.gy / GYRO_LSB_PER_DPS, s.gz / GYRO_LSB_PER_DPS, tempC(s.temp));
    }
  }

  if (millis() - startMs >= LOG_SECONDS * 1000) {
    detachInterrupt(digitalPinToInterrupt(PIN_INT));
    pollTimer.end();
    logFile.close();
    logging = false;
    Serial.printf("Done: %lu samples written, %lu dropped (buffer overrun).\n", (unsigned long)written, (unsigned long)overruns);
    Serial.printf("Mode: %s, INT pulses: %lu\n", polling ? "polling (INT wire not working)" : "INT pin", (unsigned long)intPulses);
    Serial.printf("Expected about %lu samples.\n", (unsigned long)(LOG_SECONDS * 1000 / (1 + SMPLRT_DIV_VALUE)));
  }
}
