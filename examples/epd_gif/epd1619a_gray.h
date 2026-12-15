// SSD1619A 16灰阶(4bit/px) 驱动：参考 createskyblue/ssd1619a-epd
#ifndef EPD1619A_GRAY_H
#define EPD1619A_GRAY_H
#include "epd1619a.h"

static const uint8_t EPD_GRAY16_LUT[70] = {
  0x05,0x00,0x10,0x10,0x10,0x00,0x01,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x05,0x00,0x05,0x10,0x10,0x00,0x01,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x01,0x01,
  0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,
};

class Epd1619aGray : public Epd1619a {
public:
  void grayInit() {
    // 库的 gray16_init 在配置前先硬件复位，否则状态不对会整体发黑
    digitalWrite(EPD_RST1, LOW); delay(10);
    digitalWrite(EPD_RST1, HIGH); delay(10);
    waitBusy();
    cmd(0x74); data(0x54);
    cmd(0x7E); data(0x3B);
    cmd(0x01); data(0x2B); data(0x01); data(0x00);
    cmd(0x0C); data(0x8B); data(0x9C); data(0xD6); data(0x0F);
    cmd(0x3A); data(0x09);
    cmd(0x3B); data(0x03);
    cmd(0x3C); data(0x03);
    cmd(0x11); data(0x01);
    cmd(0x2C); data(0x00);
    cmd(0x37); data(0x00); data(0x00); data(0x00); data(0x00); data(0x80);
    cmd(0x21); data(0x40);
    cmd(0x22); data(0xC7);
    cmd(0x21); data(0x00);
    cmd(0x32); data(EPD_GRAY16_LUT, 70);
  }
  void grayWriteFrame(const uint8_t* frame) {
    cmd(0x44); data(0x00); data(0x31);
    cmd(0x45); data(0x2B); data(0x01); data(0x00); data(0x00);
    cmd(0x4E); data(0x00);
    cmd(0x4F); data(0x2B); data(0x01);
    cmd(0x24); data(frame, EPD_BUF_SIZE);
  }
  // levels: 60000 bytes, 4bit/px (high nibble first), 0=白 15=黑
  void showGray16(const uint8_t* levels) {
    static uint8_t scratch[EPD_BUF_SIZE];
    // 建立白底基线
    memset(scratch, 0xFF, EPD_BUF_SIZE);
    cmd(0x44); data(0x00); data(0x31);
    cmd(0x45); data(0x00); data(0x00); data(0x2B); data(0x01);
    cmd(0x4E); data(0x00);
    cmd(0x4F); data(0x00); data(0x00);
    cmd(0x24); data(scratch, EPD_BUF_SIZE);
    cmd(0x26); data(scratch, EPD_BUF_SIZE);
    cmd(0x22); data(0xF7); cmd(0x20); waitBusy();
    grayInit();
    uint32_t t0 = millis();
    for (uint8_t pass = 1; pass <= 15; pass++) {
      fillPass(scratch, levels, pass);
      grayWriteFrame(scratch);
      cmd(0x20); waitBusy();
      grayWriteFrame(scratch);
      yield();
    }
    lastBusy = millis() - t0;
  }
  static void fillPass(uint8_t* frame, const uint8_t* levels, uint8_t pass) {
    memset(frame, 0xFF, EPD_BUF_SIZE);
    uint8_t thr = 16 - pass;
    for (int row = 0; row < 300; row++) {
      int srcRow = 299 - row;
      for (int col = 0; col < 400; col++) {
        int idx = srcRow * 400 + col;
        uint8_t pair = levels[idx >> 1];
        uint8_t dark = (idx & 1) ? (pair & 0x0F) : (pair >> 4);
        if (dark >= thr) frame[row * 50 + (col >> 3)] &= ~(0x80 >> (col & 7));
      }
    }
  }

  // 4 灰阶（2bit/px 打包，4像素/字节，高2位在前）：3 pass
  static void fillPass4(uint8_t* out, const uint8_t* packed, uint8_t pass) {
    memset(out, 0xFF, EPD_BUF_SIZE);
    uint8_t thr = 4 - pass;
    for (int row = 0; row < 300; row++) {
      int srcRow = 299 - row;
      for (int col = 0; col < 400; col++) {
        int idx = srcRow * 400 + col;
        int bitpos = idx * 2;
        uint8_t dark = (packed[bitpos >> 3] >> (6 - (bitpos & 7))) & 3;
        if (dark >= thr) out[row * 50 + (col >> 3)] &= ~(0x80 >> (col & 7));
      }
    }
  }
  void showGray4(const uint8_t* packed) {
    static uint8_t scratch[EPD_BUF_SIZE];
    memset(scratch, 0xFF, EPD_BUF_SIZE);
    // 白底重置：清残影 LUT（T1=31）保证白底干净，避免残影累积发黑
    loadLUT(EPD_CLEAR_LUT);
    writeImage(scratch);
    refreshCustom();
    loadLUT(EPD_FAST_LUT);
    grayInit();
    uint32_t t0 = millis();
    for (uint8_t pass = 1; pass <= 3; pass++) {
      fillPass4(scratch, packed, pass);
      grayWriteFrame(scratch);
      cmd(0x20); waitBusy();
      grayWriteFrame(scratch);
      yield();
    }
    lastBusy = millis() - t0;
  }
};
#endif
