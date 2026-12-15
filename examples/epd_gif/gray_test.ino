#include "../epd1619a.h"
#include "../epd1619a_gray.h"
#include "../gray16_frame.h"
Epd1619aGray epd;
void setup() {
  Serial.begin(115200); delay(500);
  Serial.println("=== gray16 test ===");
  epd.begin();
  uint32_t t0 = millis();
  epd.showGray16(gray16_frame);
  Serial.printf("gray16 show: %lu ms total, busy=%lu ms\n", (unsigned long)(millis()-t0), (unsigned long)epd.lastBusy);
  Serial.println("done");
}
void loop(){ delay(10000); }
