#include <SPI.h>
#include <ESP_I2S.h>

// LEDs (active high)
#define LED_ACT 38
#define LED_USR 39
#define LED_VOICE 40

// ICM-42688-P SPI Pins
#define IMU_MISO 13
#define IMU_MOSI 11
#define IMU_SCK 12
#define IMU_CS 10
#define IMU_INT1 9

// Microphone (ICS-43434)
#define MIC_SCK 15
#define MIC_WS 16
#define MIC_SD 17

// Level shifter
#define NEO_PIN 14
#define BTN_BOOT 0

I2SClass i2s;
SPISettings imuSpi(1000000, MSBFIRST, SPI_MODE0);

void imuWrite(uint8_t reg, uint8_t val) {
  SPI.beginTransaction(imuSpi);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg & 0x7F); // bit 7 = 0 for write
  SPI.transfer(val);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
}
uint8_t imuRead(uint8_t reg) {
  SPI.beginTransaction(imuSpi);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg | 0x80); // bit 7 = 1 for read
  uint8_t val = SPI.transfer(0x00);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
  return val;
}
void imuReadBurst(uint8_t start_reg, uint8_t *buf, size_t len) {
  SPI.beginTransaction(imuSpi);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(start_reg | 0x80);
  for (size_t i = 0; i < len; i++) buf[i] = SPI.transfer(0x00);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
}

bool initIMU() {
  pinMode(IMU_CS, OUTPUT);
  digitalWrite(IMU_CS, HIGH);
  SPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);
  delay(20);

// imu from default i2c to spi
  digitalWrite(IMU_CS, LOW);
  delayMicroseconds(10);
  digitalWrite(IMU_CS, HIGH);
  delay(5);

  // init sequence 
  imuWrite(0x2B, 0x01);
  imuWrite(0x00, 0x73); // soft reset
  delay(100);

  imuWrite(0x7F, 0x01);
  imuWrite(0x51, 0x6B);
  imuWrite(0x51, 0x68);
  imuWrite(0x7F, 0x00);

  // normal mode(0x30=0x00)
  imuWrite(0x30, 0x00);
  delay(100);

  uint8_t id = imuRead(0x1F); // CHIP_ID register and expected is 0xA1
  Serial.printf("[IMU] CHIP_ID = 0x%02x (%s)\n", id, (id == 0xA1) ? "ok" : "check wiring");
  return (id == 0xA1);
}

bool initMic() {
  i2s.setPins(MIC_SCK, MIC_WS, -1, MIC_SD);
  bool ok = i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT);
  Serial.printf("[MIC] I2S init: %s\n", ok ? "ok" : "fail");
  return ok;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("Gyre Smoke Test");

  pinMode(LED_ACT, OUTPUT);
  pinMode(LED_USR, OUTPUT);
  pinMode(LED_VOICE, OUTPUT);
  pinMode(NEO_PIN, OUTPUT);
  pinMode(BTN_BOOT, INPUT_PULLUP);

  // blink all 3 leds
  int leds[] = {LED_ACT, LED_USR, LED_VOICE};
  for (int pin : leds) {
    digitalWrite(pin, HIGH);
    delay(200);
    digitalWrite(pin, LOW);
  }
  Serial.println("[LED] boot sequence done");

  initIMU();
  initMic();
}

void loop() {
  // 1. toggle act led and level shifter output (5v square wave on j4 pin 2)
  static bool state = false;
  state = !state;
  digitalWrite(LED_ACT, state);
  digitalWrite(NEO_PIN, state);
  // 2. boot button onto usr led
  bool bootPressed = (digitalRead(BTN_BOOT) == LOW);
  digitalWrite(LED_USR, bootPressed);
  // 3. read imu raw data
  uint8_t raw[12];
  imuReadBurst(0x00, raw, 12);
  int16_t ax = (int16_t)((raw[1] << 8) | raw[0]);
  int16_t ay = (int16_t)((raw[3] << 8) | raw[2]);
  int16_t az = (int16_t)((raw[5] << 8) | raw[4]);
  int16_t gx = (int16_t)((raw[7] << 8) | raw[6]);
  int16_t gy = (int16_t)((raw[9] << 8) | raw[8]);
  int16_t gz = (int16_t)((raw[11] << 8) | raw[10]);
  // 4. sample mic
  int32_t samples[64];
  size_t n = i2s.readBytes((char *)samples,sizeof(samples)) / sizeof(int32_t);
  int32_t peak = 0;
  for (size_t i = 0; i < n; i++) {
    int32_t v = abs(samples[i] >> 8);
    if (v > peak) peak = v;
  }
  digitalWrite(LED_VOICE, peak > 50000);
  Serial.printf("ACC[%6d, %6d, %6d] | GYRO[%6d, %6d, %6d] | MIC_PEAK=%7ld | BOOT=%d\n", ax, ay, az, gx, gy, gz, (long)peak, bootPressed);
  delay(250);
}