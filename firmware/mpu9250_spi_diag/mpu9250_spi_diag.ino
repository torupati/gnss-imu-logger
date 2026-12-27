// MPU-9250 SPI wiring diagnostic for Teensy 4.1 (same wiring as mpu9250_sd_test)
// Prints, every 2 s:
//   - MISO (pin 12) level with pull-up while CS is high (1 = OK, 0 = MISO shorted to GND)
//   - WHO_AM_I read with SPI mode 0/3 at 100 kHz and 1 MHz (expect 0x71)
#include <SPI.h>

const int PIN_CS = 10;
const int PIN_MISO = 12;

uint8_t readWhoAmI(uint32_t hz, uint8_t mode) {
  SPI.beginTransaction(SPISettings(hz, MSBFIRST, mode));
  digitalWrite(PIN_CS, LOW);
  delayMicroseconds(1);
  SPI.transfer(0x75 | 0x80);
  uint8_t v = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
  return v;
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {
  }
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  delay(200);
}

void loop() {
  // 1) MISO idle level: SDO is high-impedance while CS is high, so the pull-up should read 1
  SPI.end();
  pinMode(PIN_MISO, INPUT_PULLUP);
  delay(2);
  int misoIdle = digitalRead(PIN_MISO);
  SPI.begin();

  // 2) WHO_AM_I with different modes/speeds
  uint8_t m0_slow = readWhoAmI(100000, SPI_MODE0);
  uint8_t m3_slow = readWhoAmI(100000, SPI_MODE3);
  uint8_t m0_fast = readWhoAmI(1000000, SPI_MODE0);
  uint8_t m3_fast = readWhoAmI(1000000, SPI_MODE3);

  Serial.printf("MISO idle=%d | WHO_AM_I mode0@100k=0x%02X mode3@100k=0x%02X mode0@1M=0x%02X mode3@1M=0x%02X\n",
                misoIdle, m0_slow, m3_slow, m0_fast, m3_fast);
  delay(2000);
}
