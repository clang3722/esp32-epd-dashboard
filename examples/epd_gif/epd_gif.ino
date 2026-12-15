// SSD1619A 高刷 GIF 测试：GIF 帧转 400x300 1bit，快速 LUT 播放
#include "epd1619a.h"
#include "gif_frames.h"

Epd1619a epd;

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("=== EPD1619A GIF test ===");
  epd.begin();
  static uint8_t white[EPD_BUF_SIZE];
  memset(white, 0xFF, sizeof(white));
  epd.writeImage(white);
  epd.refreshOTP();
  epd.loadLUT(EPD_FAST_LUT);
  Serial.printf("GIF frames: %d\n", GIF_NFRAMES);
}

void loop() {
  for (int i = 0; i < GIF_NFRAMES; i++) {
    epd.loadLUT(EPD_FAST_LUT);
    epd.writeImage(gif_frames[i]);
    epd.refreshCustom();
    Serial.printf("frame %d: total=%lu ms busy=%lu ms\n",
      i, (unsigned long)epd.lastTotal, (unsigned long)epd.lastBusy);
  }
  Serial.println("loop done, replaying...");
  delay(2000);
}
