// 自定义图片 + 刷新率测试：GDEY042T81 4.2" 400x300 (SSD1683)
// ESP32-WROOM-32 + Waveshare 通用驱动板
//
// 接线：
//   GND->GND  3V3->3V3  SCK->18  SDA(MOSI)->23
//   RST->16   DC->17     CS1->27  BUSY->26   CS2 不接
//
// 测试内容：
//   1) 全刷显示一张自定义图片（400x300）
//   2) 底部 400x100 区域连续 10 帧局部刷新，统计每帧耗时/帧率
//   3) 串口打印全部耗时

#include <GxEPD2_BW.h>
#include <Adafruit_GFX.h>
#include "epd_image_data.h"
#include "GxEPD2_420_FAST_LUT_GDEY042T81.h"

#define EPD_CS   27
#define EPD_DC   17
#define EPD_RST  16
#define EPD_BUSY 26

GxEPD2_BW<GxEPD2_420_FAST_LUT_GDEY042T81, GxEPD2_420_FAST_LUT_GDEY042T81::HEIGHT>
  display(GxEPD2_420_FAST_LUT_GDEY042T81(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("=== EPD: image + fps test ===");

  uint32_t t = millis();
  display.init(115200);
  Serial.printf("init: %lu ms\n", (unsigned long)(millis() - t));

  // ---- A/B: fast full update vs normal full update ----
  display.epd2.selectFastFullUpdate(true);
  t = millis();
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
  } while (display.nextPage());
  Serial.printf("A fast-full white: %lu ms\n", (unsigned long)(millis() - t));

  display.epd2.selectFastFullUpdate(false);
  t = millis();
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_BLACK);
  } while (display.nextPage());
  Serial.printf("B normal-full black: %lu ms\n", (unsigned long)(millis() - t));
  display.epd2.selectFastFullUpdate(true);
  delay(1000);

  // ---- 1) 自定义图片全刷 ----
  t = millis();
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawBitmap(0, 0, epd_image, EPD_IMG_W, EPD_IMG_H, GxEPD_BLACK);
  } while (display.nextPage());
  Serial.printf("image full refresh: %lu ms\n", (unsigned long)(millis() - t));
  delay(2500);

  // ---- 2) 局部刷新动画帧 ----
  uint32_t total = 0;
  for (uint8_t i = 0; i < EPD_FRAME_COUNT; i++) {
    uint32_t f = millis();
    display.setPartialWindow(0, 200, 400, 100);
    display.firstPage();
    do {
      display.fillRect(0, 200, 400, 100, GxEPD_WHITE);
      display.drawBitmap(0, 200, epd_frames[i], EPD_FRAME_W, EPD_FRAME_H, GxEPD_BLACK);
    } while (display.nextPage());
    uint32_t d = millis() - f;
    total += d;
    Serial.printf("frame %u: %lu ms\n", i + 1, (unsigned long)d);
  }
  uint32_t avg = total / EPD_FRAME_COUNT;
  Serial.printf("partial avg: %lu ms  (~%.2f fps)\n",
                (unsigned long)avg, avg ? 1000.0 / avg : 0.0);

  // ---- 3) 全刷帧率对照 ----
  t = millis();
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawBitmap(0, 0, epd_frames[9], EPD_FRAME_W, EPD_FRAME_H, GxEPD_BLACK);
  } while (display.nextPage());
  Serial.printf("full refresh one frame: %lu ms\n", (unsigned long)(millis() - t));

  Serial.println("done, hibernating");
  display.hibernate();
}

void loop() {
  delay(10000);
}
