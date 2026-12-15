// ============================================================
// SSD1619A 刷新验证程序
// 测试：白→黑 / 黑→白 / 文字互换 / 复杂↔纯色 / 连续100帧 / 残影清理
// ============================================================
#include <Adafruit_GFX.h>
#include "epd1619a.h"

Epd1619a epd;
GFXcanvas1 canvas(400, 300);

void show(const char* name, bool clearLut = false) {
  epd.loadLUT(clearLut ? EPD_CLEAR_LUT : EPD_FAST_LUT);
  epd.writeImage(canvas.getBuffer());
  epd.refreshCustom();
  Serial.printf("[%s] write=%.1f prev=%.1f busy=%lu pwr=%.1f total=%lu ms\n",
    name, epd.tWrite/1000.0, epd.tPrev/1000.0,
    (unsigned long)epd.lastBusy, epd.tPower/1000.0, (unsigned long)epd.lastTotal);
}

void fillWhite(){ canvas.fillScreen(1); }
void fillBlack(){ canvas.fillScreen(0); }

void textPattern(bool invert) {
  canvas.fillScreen(invert ? 0 : 1);
  canvas.setTextColor(invert ? 1 : 0);
  canvas.setFont();  // 默认字体
  canvas.setTextSize(2);
  canvas.setCursor(20, 40);  canvas.print("ESP32 E-Paper");
  canvas.setTextSize(1);
  canvas.setCursor(20, 90);  canvas.print("SSD1619A Fast Refresh Test");
  for (int i = 0; i < 10; i++) {
    canvas.setCursor(20 + i*36, 130);
    canvas.printf("%02d", i);
  }
  canvas.drawRect(10, 20, 380, 240, invert ? 1 : 0);
}

void complexPattern() {
  canvas.fillScreen(1);
  canvas.setTextColor(0);
  canvas.drawCircle(200, 150, 110, 0);
  canvas.drawCircle(200, 150, 80, 0);
  canvas.drawLine(20, 20, 380, 280, 0);
  canvas.drawLine(380, 20, 20, 280, 0);
  for (int x = 0; x < 400; x += 20)
    for (int y = 0; y < 300; y += 20)
      if (((x/20) + (y/20)) % 2 == 0) canvas.fillRect(x, y, 10, 10, 0);
  canvas.setTextSize(2);
  canvas.setCursor(120, 150); canvas.print("COMPLEX");
}

void barPattern(int variant) {
  canvas.fillScreen(1);
  for (int i = 0; i < 10; i++) {
    int y = 20 + i * 28;
    if (i % 2 == 0) canvas.fillRect(20, y, 360, 12, 0);
    else canvas.fillRect(20, y, 40 + variant * 3, 12, 0);
  }
  canvas.setTextColor(0);
  canvas.setTextSize(2);
  canvas.setCursor(150, 270); canvas.printf("F%d", variant);
}

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("=== EPD1619A verify start ===");
  epd.begin();

  // 0) 开机 OTP 白屏
  fillWhite();
  epd.writeImage(canvas.getBuffer());
  epd.refreshOTP();
  Serial.printf("[OTP-white] busy=%lu total=%lu ms\n", (unsigned long)epd.lastBusy, (unsigned long)epd.lastTotal);
  delay(1500);

  // A) 白 -> 黑
  fillBlack(); show("A white->black"); delay(1500);
  // B) 黑 -> 白
  fillWhite(); show("B black->white"); delay(1500);
  // C) 文字正 -> 反
  textPattern(false); show("C text normal"); delay(1500);
  textPattern(true);  show("C text invert"); delay(1500);
  // D) 复杂 -> 纯色
  complexPattern(); show("D complex"); delay(1500);
  fillBlack(); show("D complex->black"); delay(1500);
  // E) 纯色 -> 复杂
  fillWhite(); show("E white"); delay(800);
  complexPattern(); show("E white->complex"); delay(1500);

  // F) 连续 100 帧不同画面
  uint32_t minT = 99999, maxT = 0, sumT = 0;
  for (int i = 0; i < 100; i++) {
    barPattern(i);
    show("F100");
    if (epd.lastTotal < minT) minT = epd.lastTotal;
    if (epd.lastTotal > maxT) maxT = epd.lastTotal;
    sumT += epd.lastTotal;
  }
  Serial.printf("F100 summary: min=%lu max=%lu avg=%lu ms\n",
    (unsigned long)minT, (unsigned long)maxT, (unsigned long)(sumT / 100));

  // G) 残影测试：先只 fast 造残影，再对比清残影 LUT
  delay(1500);
  fillWhite(); show("G before-clear white"); delay(2000);
  textPattern(false); show("G before-clear text"); delay(2000);
  fillWhite(); show("G after-fast white"); delay(2000);
  // 清残影 LUT 再刷同样的白
  show("G clearLUT white", true); delay(2000);
  // 再测清残影 LUT 刷文字
  textPattern(false); show("G clearLUT text", true); delay(2000);
  // 回到快速
  fillWhite(); show("G final fast white");

  Serial.println("=== verify done ===");
}

void loop() { delay(10000); }
