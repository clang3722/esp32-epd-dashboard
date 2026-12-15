#include "../epd1619a.h"
#include "../epd1619a_gray.h"
#include "../gif_gray4.h"
Epd1619aGray epd;
void setup() {
  Serial.begin(115200); delay(500);
  Serial.println("=== GIF4 gray test ===");
  epd.begin();
}
void loop() {
  for (int i = 0; i < GIF4_NFRAMES; i++) {
    uint32_t t0 = millis();
    epd.showGray4(gif4_frames[i]);
    Serial.printf("frame %d: total=%lu ms\n", i, (unsigned long)(millis()-t0));
  }
  Serial.println("loop done");
  delay(3000);
}
