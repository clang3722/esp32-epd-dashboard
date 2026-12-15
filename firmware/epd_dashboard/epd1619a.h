// ============================================================
// SSD1619A 4.2" 400x300 e-paper driver (FPC-194 / GDEY042T81 实际芯片)
// 基于 https://github.com/adwxk/GDEY042T81-SSD1619A-Datasheet 实测资料
// 70 字节 LUT + 0xC5 自定义 LUT 刷新；差分驱动 0x24 当前帧 / 0x26 上一帧
// ============================================================
#ifndef EPD1619A_H
#define EPD1619A_H
#include <Arduino.h>
#include <SPI.h>

#define EPD_SCK   18
#define EPD_MOSI  23
#define EPD_CS1   27
#define EPD_DC1   17
#define EPD_RST1  16
#define EPD_BUSY1 26
#define EPD_BUF_SIZE 15000

// 快速刷新 LUT (T1=10帧, 约237ms)
static const uint8_t EPD_FAST_LUT[70] = {
    0x40, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x80, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x80, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x40, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x00, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x0A, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
};
// 清残影 LUT (T1=31帧, 约808ms)
static const uint8_t EPD_CLEAR_LUT[70] = {
    0x40, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x80, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x80, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x40, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x00, 0x00,0x00,0x00,0x00,0x00,0x00,
    0x1F, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
};

class Epd1619a {
public:
  uint32_t lastBusy = 0, lastTotal = 0;
  uint32_t tWrite = 0, tPrev = 0, tPower = 0;

  void cmd(uint8_t c) {
    digitalWrite(EPD_DC1, LOW); digitalWrite(EPD_CS1, LOW);
    SPI.transfer(c);
    digitalWrite(EPD_CS1, HIGH);
  }
  void data(uint8_t d) {
    digitalWrite(EPD_DC1, HIGH); digitalWrite(EPD_CS1, LOW);
    SPI.transfer(d);
    digitalWrite(EPD_CS1, HIGH);
  }
  void data(const uint8_t* d, size_t len) {
    digitalWrite(EPD_DC1, HIGH); digitalWrite(EPD_CS1, LOW);
    SPI.writeBytes((uint8_t*)d, len);
    digitalWrite(EPD_CS1, HIGH);
  }
  void waitBusy(uint32_t timeoutMs = 6000) {
    uint32_t t0 = millis();
    while (digitalRead(EPD_BUSY1) == HIGH) {
      if (millis() - t0 > timeoutMs) { Serial.println("EPD busy timeout"); break; }
      delay(1);
    }
  }

  void begin() {
    pinMode(EPD_CS1, OUTPUT); digitalWrite(EPD_CS1, HIGH);
    pinMode(EPD_DC1, OUTPUT); digitalWrite(EPD_DC1, HIGH);
    pinMode(EPD_RST1, OUTPUT); digitalWrite(EPD_RST1, HIGH);
    pinMode(EPD_BUSY1, INPUT_PULLUP);
    SPI.begin(EPD_SCK, -1, EPD_MOSI, -1);
    SPI.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));

    digitalWrite(EPD_RST1, LOW); delay(10);
    digitalWrite(EPD_RST1, HIGH); delay(10);
    waitBusy();

    cmd(0x12); delay(10); waitBusy();   // SWRESET
    cmd(0x01); data(0x2B); data(0x01); data(0x00);
    cmd(0x3C); data(0x01);              // Border
    cmd(0x18); data(0x80);              // Temp sensor
    cmd(0x11); data(0x03);              // RAM entry mode
    Serial.println("EPD1619A init done");
  }

  void loadLUT(const uint8_t* lut) {
    cmd(0x32); data(lut, 70);
    cmd(0x3A); data(0x1A);
    cmd(0x3B); data(0x0B);
  }
  void setFullWindow() {
    cmd(0x44); data(0x00); data((400-1)/8);
    cmd(0x45); data(0x00); data(0x00); data(0x2B); data(0x01);
    cmd(0x4E); data(0x00);
    cmd(0x4F); data(0x00); data(0x00);
  }
  void writeImage(const uint8_t* bmp) {
    uint32_t t0 = micros();
    setFullWindow();
    cmd(0x24); data(bmp, EPD_BUF_SIZE);
    tWrite = micros() - t0;
  }
  void clearPrevRAM() {
    setFullWindow();
    cmd(0x26);
    digitalWrite(EPD_DC1, HIGH); digitalWrite(EPD_CS1, LOW);
    static uint8_t ones[256]; memset(ones, 0xFF, sizeof(ones));
    for (int i = 0; i < EPD_BUF_SIZE; i += 256) SPI.writeBytes(ones, 256);
    digitalWrite(EPD_CS1, HIGH);
  }
  // 0xC5 自定义 LUT 刷新（需先 loadLUT）
  void refreshCustom() {
    uint32_t t0 = micros();
    clearPrevRAM();
    uint32_t t1 = micros();
    cmd(0x22); data(0xC5);
    cmd(0x20);
    uint32_t t2 = micros();
    waitBusy();
    uint32_t t3 = micros();
    cmd(0x02);  // PowerOff 必须保留，否则断电花屏
    waitBusy();
    uint32_t t4 = micros();
    tPrev = t1 - t0; lastBusy = (t3 - t2) / 1000;
    tPower = t4 - t3; lastTotal = (t4 - t0) / 1000;
  }
  // OTP 全刷（新建基线）
  void refreshOTP() {
    clearPrevRAM();
    cmd(0x22); data(0xF7);
    cmd(0x20);
    uint32_t t0 = millis();
    waitBusy();
    lastBusy = millis() - t0;
    cmd(0x02);
    waitBusy();
  }
  void sleep() {
    cmd(0x10); data(0x01); delay(100);
  }
};
#endif
