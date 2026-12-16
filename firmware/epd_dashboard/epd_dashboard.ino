// ============================================================
// ESP32 电子纸智能信息桌面 400x300 —— 中文完整版（全刷）
// ============================================================
#include <Adafruit_GFX.h>
#ifndef GxEPD_WHITE
#define GxEPD_WHITE 0xFFFF
#define GxEPD_BLACK 0x0000
#endif
#include "epd1619a.h"
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <time.h>
#include <esp_sntp.h>
#include <Preferences.h>
#include "bigfont.h"
#include "cnfont.h"
#include "cnfont2.h"
#include "lunar.h"
#include "fishy.h"

#define FW_VERSION "v1.1.0.1"

Epd1619a epd;
GFXcanvas1 canvas(400, 300);

struct WiFiCfg { const char* ssid; const char* pass; };
const WiFiCfg WIFI_LIST[] = { {"", ""} };  // 默认不内置凭据，请用热点网页 /wifi 配网
const uint8_t WIFI_N = 1;
const float LAT = 23.07, LON = 109.58;
const long TZ = 8*3600;

bool wifiOk=false; int rssi=0;
bool apOn=false; uint32_t apStart=0; uint32_t apLastActivity=0;
bool scanBusy=false;
bool staTrying=false; uint32_t staStart=0; uint32_t staNextTry=0; uint8_t staFail=0;
const uint32_t AP_MS = 15UL * 60000UL;
WebServer server(80);
Preferences prefs;
bool colonOn = true;
bool ntpDone = false;
bool otaBusy = false;
char descBuf[16] = "";
int lastRefreshMin=-1; String ip="--"; char ssid[40]="";
float tNow=NAN, tFeel=NAN, tMax=NAN, tMin=NAN, hum=NAN, wind=NAN;
const char* desc="";
char sunrise[8]="--:--", sunset[8]="--:--";
float pm25=NAN;
uint32_t lastScreen=0, lastWeather=0, refreshMs=0;
String newsTitle="";

// ---- 大字数字 ----
int16_t bigWidth(const char* s){int16_t w=0;for(const char*p=s;*p;p++){char c=(*p==' ')?':':*p;for(int i=0;i<BIGFONT_N;i++)if(BIGFONT[i].ch==c){w+=BIGFONT[i].w+3;break;}}return w;}
void drawBig(const char* s,int16_t x,int16_t y){int16_t cx=x;for(const char*p=s;*p;p++){char c=*p;if(c==' '){for(int i=0;i<BIGFONT_N;i++)if(BIGFONT[i].ch==':'){cx+=BIGFONT[i].w+3;break;}continue;}for(int i=0;i<BIGFONT_N;i++)if(BIGFONT[i].ch==c){int16_t dy=(BIGFONT[i].h<36)?(40-BIGFONT[i].h)/2:0;canvas.drawBitmap(cx,y+dy,BIGFONT[i].bmp,BIGFONT[i].w,BIGFONT[i].h,GxEPD_BLACK);cx+=BIGFONT[i].w+3;break;}}}
// ---- 中文词条 ----
void drawCN(const char* s,int16_t x,int16_t y){for(int i=0;i<CNWORD_N;i++)if(strcmp(s,CNWORDS[i].utf8)==0){canvas.drawBitmap(x,y,CNWORDS[i].bmp,CNWORDS[i].w,CNWORDS[i].h,GxEPD_BLACK);return;}for(int i=0;i<CN2WORD_N;i++)if(strcmp(s,CN2WORDS[i].utf8)==0){canvas.drawBitmap(x,y,CN2WORDS[i].bmp,CN2WORDS[i].w,CN2WORDS[i].h,GxEPD_BLACK);return;}}
static uint8_t epdInv[EPD_BUF_SIZE];
static void epdWriteInv(){const uint8_t* src=canvas.getBuffer();for(int i=0;i<EPD_BUF_SIZE;i++)epdInv[i]=~src[i];epd.writeImage(epdInv);}
int16_t cnW(const char* s){for(int i=0;i<CNWORD_N;i++)if(strcmp(s,CNWORDS[i].utf8)==0)return CNWORDS[i].w;for(int i=0;i<CN2WORD_N;i++)if(strcmp(s,CN2WORDS[i].utf8)==0)return CN2WORDS[i].w;return 0;}

// ---- 时间 ----
time_t clkBaseEpoch=0; uint32_t clkBaseMillis=0;
time_t nowEpoch(){ if(clkBaseEpoch>1700000000) return clkBaseEpoch + (time_t)((millis()-clkBaseMillis)/1000); return time(nullptr); }
void syncClockBase(){ clkBaseEpoch=time(nullptr); clkBaseMillis=millis(); }
bool timeOk(){return nowEpoch()>1700000000;}
void clockStr(char* b,int off){time_t now=nowEpoch()+off;struct tm t;if(timeOk()){localtime_r(&now,&t);snprintf(b,6,"%02d:%02d",t.tm_hour,t.tm_min);}else{uint32_t s=millis()/1000;snprintf(b,6,"%02u:%02u",(s/3600)%24,(s/60)%60);}}
const char* weekdayCN(){if(!timeOk())return"";time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);static const char* w[]={"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};return w[t.tm_wday];}

// ---- 天气 ----
const char* wcName(int c){switch(c){case 0:return"晴";case 1:case 2:return"多云";case 3:return"阴";case 45:case 48:return"雾";case 51:case 53:case 55:case 56:case 57:return"小雨";case 61:case 63:case 65:case 66:case 67:return"中雨";case 71:case 73:case 75:case 77:return"雪";case 80:case 81:case 82:return"阵雨";case 95:case 96:case 99:return"雷阵雨";default:return"";}}
int windLevel(float ms){if(ms<0.3)return 0;if(ms<1.6)return 1;if(ms<3.4)return 2;if(ms<5.5)return 3;if(ms<8.0)return 4;if(ms<10.8)return 5;if(ms<13.9)return 6;if(ms<17.2)return 7;if(ms<20.8)return 8;return 9;}
const char* aqiName(float p){if(p<=35)return"优";if(p<=75)return"良";if(p<=115)return"轻度污染";if(p<=150)return"中度污染";return"污染";}
const char* dailyQuote(){static const char* q[]={"Stay hungry, stay foolish.","Less is more.","Keep it simple.","Slow and steady wins.","Be water, my friend.","Done is better than perfect.","Progress, not perfection.","Every day is a new start.","Small steps, big changes.","Breathe. You are doing fine.","Do one thing at a time.","Kindness costs nothing.","Start where you are.","Keep going, keep growing.","The best time is now.","Make it simple, not perfect.","Hustle in silence, shine in results.","One day at a time.","Look up, it's a new day.","Your pace is your pace.","Rest is part of the work.","Tiny habits, lasting change.","Choose joy, again and again.","Trust the process.","You are more than your grades.","Nothing wasted, lessons learned.","A little progress each day.","Be kind to yourself today.","Dream big, start small.","Enjoy the little things."};time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);return q[t.tm_yday%30];}
const char* dailyLine(){static const char* q[]={"生活需要一点留白。","少熬夜，多喝水。","今天也要元气满满。","慢慢来，比较快。","万事开头难。","吃好睡好，其余随缘。"};time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);return q[(t.tm_yday)%6];}
int daysTo(int mon,int day){time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);int y=t.tm_year+1900;struct tm dt={0};dt.tm_year=y-1900;dt.tm_mon=mon-1;dt.tm_mday=day;time_t tt=mktime(&dt);if(tt<now){dt.tm_year=y+1-1900;tt=mktime(&dt);}return (tt-now)/86400+1;}

// ---- 网络：AP 与 STA 独立管理 ----
void startAP(){WiFi.mode(WIFI_AP_STA);WiFi.softAP("EPD-Screen","12345678");apOn=true;apStart=millis();apLastActivity=apStart;Serial.printf("AP IP %s\n",WiFi.softAPIP().toString().c_str());}
void stopAP(){WiFi.softAPdisconnect(true);apOn=false;Serial.println("AP off");}
void apTick(){
  if(!apOn || otaBusy) return;
  if(WiFi.softAPgetStationNum()>0){ apLastActivity=millis(); return; }
  if(millis()-apLastActivity > AP_MS) stopAP();
}
uint32_t staBackoffMs(uint8_t f){ static const uint32_t b[5]={5000,10000,20000,40000,60000}; if(f<1) f=1; if(f>5) f=5; return b[f-1]; }
void connectWiFi(){
  if(apOn) WiFi.mode(WIFI_AP_STA); else WiFi.mode(WIFI_STA);
  wifiOk=false; staTrying=false; staFail=0; staNextTry=0;
}
void wifiTick(){
  if(otaBusy || scanBusy) return;
  if(WiFi.status()==WL_CONNECTED){
    if(!wifiOk){
      wifiOk=true; ip=WiFi.localIP().toString(); rssi=WiFi.RSSI();
      strncpy(ssid, WiFi.SSID().c_str(), sizeof(ssid)-1);
      configTime(TZ,0,"pool.ntp.org","ntp.aliyun.com");
      staFail=0; staTrying=false;
      Serial.printf("wifi ok %s\n", ip.c_str());
    }
    return;
  }
  if(wifiOk){ wifiOk=false; staTrying=false; }
  if(staTrying){
    if(millis()-staStart >= 15000){
      staTrying=false; staFail++;
      staNextTry=millis()+staBackoffMs(staFail);
      Serial.printf("wifi fail #%u, retry in %lu s\n",staFail,(unsigned long)(staBackoffMs(staFail)/1000));
    }
    return;
  }
  if(staFail>0 && (int32_t)(millis()-staNextTry) < 0) return;
  String s0=prefs.getString("ssid",""); String p0=prefs.getString("pass","");
  if(s0.length()==0) return;
  Serial.printf("wifi try %s\n",s0.c_str());
  WiFi.disconnect(); WiFi.begin(s0.c_str(), p0.c_str());
  staTrying=true; staStart=millis();
}
void saveState(){
  if(timeOk()) prefs.putLong("epoch",(long)nowEpoch());
  prefs.putFloat("tNow",tNow);prefs.putFloat("tFeel",tFeel);prefs.putFloat("tMax",tMax);prefs.putFloat("tMin",tMin);
  prefs.putFloat("hum",hum);prefs.putFloat("wind",wind);prefs.putFloat("pm25",pm25);
  prefs.putString("desc",String(desc));
  prefs.putString("sunrise",String(sunrise));prefs.putString("sunset",String(sunset));
}
void loadState(){
  long ep=prefs.getLong("epoch",0);
  if(ep>1700000000){struct timeval tv={(time_t)ep,0};settimeofday(&tv,nullptr);syncClockBase();}
  tNow=prefs.getFloat("tNow",NAN);tFeel=prefs.getFloat("tFeel",NAN);tMax=prefs.getFloat("tMax",NAN);tMin=prefs.getFloat("tMin",NAN);
  hum=prefs.getFloat("hum",NAN);wind=prefs.getFloat("wind",NAN);pm25=prefs.getFloat("pm25",NAN);
  String dd=prefs.getString("desc","");if(dd.length()){strncpy(descBuf,dd.c_str(),15);desc=descBuf;}
  String sr=prefs.getString("sunrise","");if(sr.length()){strncpy(sunrise,sr.c_str(),5);sunrise[5]=0;}
  String ss2=prefs.getString("sunset","");if(ss2.length()){strncpy(sunset,ss2.c_str(),5);sunset[5]=0;}
}
void fetchWeather(){if(!wifiOk)return;WiFiClientSecure c;c.setInsecure();HTTPClient http;char url[400];snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset&timezone=auto",LAT,LON);http.begin(c,url);http.setConnectTimeout(5000);http.setTimeout(8000);int code=http.GET();Serial.printf("w http %d\n",code);if(code==200){DynamicJsonDocument d(2048);if(!deserializeJson(d,http.getString())){JsonObject cu=d["current"];if(!cu.isNull()){tNow=cu["temperature_2m"]|NAN;hum=cu["relative_humidity_2m"]|NAN;tFeel=cu["apparent_temperature"]|NAN;wind=cu["wind_speed_10m"]|NAN;int wc=cu["weather_code"]|(-1);if(wc>=0)desc=wcName(wc);}JsonObject dy=d["daily"];if(!dy.isNull()){tMax=dy["temperature_2m_max"][0].as<float>();tMin=dy["temperature_2m_min"][0].as<float>();const char* sr=dy["sunrise"][0];const char* ss=dy["sunset"][0];if(sr&&ss){strncpy(sunrise,sr+11,5);sunrise[5]=0;strncpy(sunset,ss+11,5);sunset[5]=0;}}}}http.end();}
void fetchAir(){if(!wifiOk)return;WiFiClientSecure c;c.setInsecure();HTTPClient http;char url[200];snprintf(url,sizeof(url),"https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.2f&longitude=%.2f&current=pm2_5",LAT,LON);http.begin(c,url);http.setConnectTimeout(5000);http.setTimeout(8000);int code=http.GET();Serial.printf("air http %d\n",code);if(code==200){DynamicJsonDocument d(2048);if(!deserializeJson(d,http.getString())){JsonObject cu=d["current"];if(!cu.isNull())pm25=cu["pm2_5"].as<float>();}}http.end();}



// ---- 农历 / 节气 ----
static const char* LUNAR_MON[]={"正月","二月","三月","四月","五月","六月","七月","八月","九月","十月","冬月","腊月"};
static const char* LUNAR_DAY[]={"初一","初二","初三","初四","初五","初六","初七","初八","初九","初十","十一","十二","十三","十四","十五","十六","十七","十八","十九","二十","廿一","廿二","廿三","廿四","廿五","廿六","廿七","廿八","廿九","三十"};
static const char* JIEQI_NAMES[24]={"冬至","小寒","大寒","立春","雨水","惊蛰","春分","清明","谷雨","立夏","小满","芒种","夏至","小暑","大暑","立秋","处暑","白露","秋分","寒露","霜降","立冬","小雪","大雪"};
int lunarIdx(){
  if(!timeOk()) return -1;
  time_t now=nowEpoch(); struct tm t; localtime_r(&now,&t);
  struct tm b={0}; b.tm_year=126; b.tm_mon=0; b.tm_mday=1; b.tm_hour=12; b.tm_isdst=-1;
  time_t base=mktime(&b);
  struct tm d=t; d.tm_hour=12; d.tm_min=0; d.tm_sec=0; d.tm_isdst=-1;
  long idx=(mktime(&d)-base)/86400;
  if(idx<0||idx>=LUNAR_NDAYS) return -1;
  return (int)idx;
}
const char* jieqiName(){
  if(!timeOk()) return "";
  time_t now=nowEpoch(); struct tm t; localtime_r(&now,&t);
  int y=t.tm_year+1900,m=t.tm_mon+1,dd=t.tm_mday;
  if(y<LUNAR_Y0||y>LUNAR_Y1) return "";
  int base=(y-LUNAR_Y0)*24;
  for(int k=0;k<24;k++){
    int i=base+k;
    if(JQ_M[i]>m||(JQ_M[i]==m&&JQ_D[i]>=dd)) return JIEQI_NAMES[JQ_I[i]];
  }
  return "";
}

// ---- 页面 ----
void drawScreen(){
  uint32_t t0=millis();char b[40];
  canvas.fillScreen(GxEPD_WHITE);canvas.setTextColor(GxEPD_BLACK);canvas.setTextWrap(false);
  {

    // 顶栏：时间大字居中 + 在线状态
    clockStr(b,0); if(!colonOn) b[2]=' '; drawBig(b,(400-bigWidth(b))/2,2);
    drawCN(wifiOk?"在线":"离线",340,10);
    if (apOn) {
      int left = (int)((AP_MS - (millis() - apLastActivity)) / 60000) + 1; if(left<1) left=1;
      char ab[16]; snprintf(ab, sizeof(ab), "AP %dm", left);
      canvas.setFont(&FreeSans9pt7b);
      canvas.setCursor(340, 46); canvas.print(ab);
    }

    // 日期行
    time_t now=nowEpoch(); struct tm t;
    if(timeOk()) localtime_r(&now,&t); else { t.tm_mon=0; t.tm_mday=1; t.tm_wday=0; }
    canvas.setFont(&FreeSans9pt7b);
    int16_t cx=14; char nb[4];
    snprintf(nb,4,"%d",t.tm_mon+1);
    canvas.setCursor(cx,62); canvas.print(nb); cx=canvas.getCursorX()+2;
    drawCN("月",cx,46); cx+=cnW("月")+2;
    snprintf(nb,4,"%d",t.tm_mday);
    canvas.setCursor(cx,62); canvas.print(nb); cx=canvas.getCursorX()+4;
    drawCN("日",cx,46); cx+=cnW("日")+4;
    drawCN(weekdayCN(),cx,46); cx+=cnW(weekdayCN())+4;
    drawCN("·",cx,46); cx+=cnW("·")+4;
    drawCN("农历",cx,46); cx+=cnW("农历")+3;
    {
      int li=lunarIdx();
      if(li>=0){
        if(LUNAR_LEAP[li]){drawCN("闰",cx,46);cx+=cnW("闰")+1;}
        const char* mn=LUNAR_MON[LUNAR_M[li]-1];
        drawCN(mn,cx,46);cx+=cnW(mn)+2;
        const char* dn=LUNAR_DAY[LUNAR_D[li]-1];
        drawCN(dn,cx,46);
      }
    }

    canvas.drawFastHLine(14,72,372,GxEPD_BLACK);

    // 天气区：左温度大字 + 中描述 + 右三项
    if(!isnan(tNow)){
      char tb[8]; snprintf(tb,8,"%.0f",tNow);
      drawBig(tb,16,78);
      drawCN("℃",16+bigWidth(tb)+4,94);
      if(desc[0]) drawCN(desc,110,84);
      canvas.setFont(&FreeSans9pt7b);
      int16_t lx=160; char fl[8];
      drawCN("体感",lx,84);
      canvas.setCursor(lx+cnW("体感")+8,100);
      if(isnan(tFeel)) canvas.print("--"); else { snprintf(fl,8,"%.0f",tFeel); canvas.print(fl); canvas.print("°"); }
      drawCN("最高",lx,110);
      canvas.setCursor(lx+cnW("最高")+8,126);
      if(isnan(tMax)) canvas.print("--"); else { snprintf(fl,8,"%.0f",tMax); canvas.print(fl); canvas.print("°"); }
      drawCN("最低",lx,136);
      canvas.setCursor(lx+cnW("最低")+8,152);
      if(isnan(tMin)) canvas.print("--"); else { snprintf(fl,8,"%.0f",tMin); canvas.print(fl); canvas.print("°"); }
    } else {
      drawBig("--",16,78);
      drawCN("等待联网",150,90);
    }
    {
      const char* jq=jieqiName();
      if(jq[0]){ drawCN("节气",16,140); drawCN(jq,16+cnW("节气")+4,140); }
    }
    // 右侧小大肥鱼：按小时换一张
    {
      int hour = 12;
      time_t now2 = nowEpoch(); struct tm t2;
      if (timeOk()) { localtime_r(&now2, &t2); hour = t2.tm_hour; }
      int fi = (hour * 2 + (t2.tm_min / 30)) % FISHY_N;
      canvas.drawBitmap(304, 74, fishy_imgs[fi], FISHY_W, FISHY_H, GxEPD_BLACK);
    }

    canvas.drawFastHLine(14,168,372,GxEPD_BLACK);

    // 湿度/风速/空气质量 三等分
    canvas.setFont(&FreeSans9pt7b);
    char v[16];
    drawCN("湿度",20,176);
    canvas.setCursor(20+cnW("湿度")+4,192);
    if(isnan(hum)) canvas.print("--"); else { snprintf(v,16,"%.0f%%",hum); canvas.print(v); }
    drawCN("风速",150,176);
    canvas.setCursor(150+cnW("风速")+4,192);
    if(isnan(wind)) canvas.print("--"); else { snprintf(v,16,"%d级",windLevel(wind)); canvas.print(v); }
    drawCN("空气",250,176);
    canvas.setCursor(250+cnW("空气")+4,192);
    if(isnan(pm25)) canvas.print("--");
    else { snprintf(v,16,"%.0f",pm25); canvas.print(v); drawCN(aqiName(pm25), canvas.getCursorX()+2, 176); }

    canvas.drawFastHLine(14,200,372,GxEPD_BLACK);

    // 日出日落 + 世界时钟
    drawCN("日出",20,206); canvas.setCursor(20+cnW("日出")+4,222); canvas.print(sunrise);
    drawCN("日落",150,206); canvas.setCursor(150+cnW("日落")+4,222); canvas.print(sunset);
    { const char* d = dailyQuote(); canvas.setFont(&FreeSans9pt7b); int16_t qx1,qy1; uint16_t qw,qh; canvas.getTextBounds(d,0,0,&qx1,&qy1,&qw,&qh); canvas.setCursor((400-qw)/2-qx1, 246); canvas.print(d); }

    canvas.drawFastHLine(14,256,372,GxEPD_BLACK);

    // 倒计时
    canvas.setFont(&FreeSans9pt7b);
    int16_t x=20; char rm[8];
    drawCN("距离",x,262); x+=cnW("距离")+2;
    drawCN("元旦",x,262); x+=cnW("元旦")+2;
    snprintf(rm,8,"%d",daysTo(1,1));
    canvas.setCursor(x,278); canvas.print(rm);
    drawCN("天",canvas.getCursorX()+2,262);
    x=canvas.getCursorX()+2+cnW("天")+16;
    drawCN("距离",x,262); x+=cnW("距离")+2;
    drawCN("高考",x,262); x+=cnW("高考")+2;
    snprintf(rm,8,"%d",daysTo(6,7));
    canvas.setCursor(x,278); canvas.print(rm);
    drawCN("天",canvas.getCursorX()+2,262);
  }
  // 刷新：首次 OTP 全刷，之后 237ms 快速，每 20 次清残影一次
  static bool firstRef = true;
  static uint32_t lastClear = 0;
  if (firstRef) { firstRef=false; lastClear=millis(); epd.loadLUT(EPD_FAST_LUT); epdWriteInv(); epd.refreshCustom(); }
  else {
    bool clr = (millis() - lastClear >= 10000);
    if (clr) lastClear = millis();
    epd.loadLUT(clr ? EPD_CLEAR_LUT : EPD_FAST_LUT);
    epdWriteInv();
    epd.refreshCustom();
    if (clr) epd.loadLUT(EPD_FAST_LUT);
  }
  refreshMs=millis()-t0;
  Serial.printf("screen %lu ms\n",(unsigned long)refreshMs);
}

void setup(){
  Serial.begin(115200);delay(500);Serial.println("=== EPD CN full ===");
  epd.begin();
  WiFi.setSleep(false);
  prefs.begin("epd",false);
  loadState();
  startAP();
  drawScreen();
  server.on("/", HTTP_GET, [](){
    server.sendHeader("Connection", "close");
    server.send(200, "text/html",
      "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
      "<style>body{font-family:system-ui,-apple-system,sans-serif;max-width:420px;margin:20px auto;padding:0 14px;color:#222;background:#f5f5f5}"
      "h3{margin:6px 0 14px}form{background:#fff;border-radius:12px;padding:16px;box-shadow:0 1px 4px rgba(0,0,0,.08)}"
      "input,select{width:100%;box-sizing:border-box;padding:10px;margin:7px 0;font-size:16px;border:1px solid #ccc;border-radius:8px;background:#fff}"
      "input[type=submit]{background:#222;color:#fff;border:0;border-radius:8px;padding:12px;font-weight:600}"
      "a{display:inline-block;margin-top:14px;color:#0a66cc;text-decoration:none}</style>"
      "<h3>ESP32 电子纸</h3><form method='POST' action='/update' enctype='multipart/form-data'>"
      "<input type='file' name='update'><input type='submit' value='上传固件'></form>"
      "<p><a href='/wifi'>WiFi 设置</a></p><p><a href='/about'>关于本机</a></p>");
  });
  server.on("/update", HTTP_POST, [](){
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
    otaBusy = false;
    delay(1000);
    ESP.restart();
  }, [](){
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      otaBusy = true;
      Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      Update.write(upload.buf, upload.currentSize);
    } else if (upload.status == UPLOAD_FILE_END) {
      Update.end(true);
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
      otaBusy = false;
    }
  });
  static const char* wcss = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<style>body{font-family:system-ui,-apple-system,sans-serif;max-width:420px;margin:20px auto;padding:0 14px;color:#222;background:#f5f5f5}"
    "h3{margin:6px 0 14px}form{background:#fff;border-radius:12px;padding:16px;box-shadow:0 1px 4px rgba(0,0,0,.08)}"
    "input,select{width:100%;box-sizing:border-box;padding:10px;margin:7px 0;font-size:16px;border:1px solid #ccc;border-radius:8px;background:#fff}"
    "input[type=submit]{background:#222;color:#fff;border:0;border-radius:8px;padding:12px;font-weight:600}"
    "label{font-size:14px;color:#555}a{display:inline-block;margin-top:14px;color:#0a66cc;text-decoration:none}</style>";
  server.on("/wifi", HTTP_GET, [](){
    String h = wcss;
    h += "<h3>WiFi 设置</h3><p><a href='/wifiscan?start=1'>扫描附近网络</a></p>";
    h += "<form method='POST' action='/wifisave'><label>SSID</label><input name='ssid2' placeholder='Wi-Fi 名称'>";
    h += "<label>密码</label><input name='pass' type='password' placeholder='密码'>";
    h += "<input type='submit' value='保存并重启'></form><p><a href='/'>返回</a></p>";
    server.send(200,"text/html",h);
  });
  server.on("/wifiscan", HTTP_GET, [](){
    if (server.hasArg("start")) {
      WiFi.scanDelete();
      if (staTrying) { WiFi.disconnect(); staTrying = false; }
      WiFi.scanNetworks(true, false);
      scanBusy = true;
      server.sendHeader("Location", "/wifiscan");
      server.send(302, "text/plain", "");
      return;
    }
    int r = WiFi.scanComplete();
    String h = wcss;
    h += "<h3>WiFi 扫描</h3>";
    if (r == WIFI_SCAN_RUNNING) {
      h += "<meta http-equiv='refresh' content='2;url=/wifiscan'>";
      h += "<p>正在扫描附近网络…<br>手机可能短暂掉线 1~2 秒，请稍候</p>";
    } else if (r >= 0) {
      scanBusy = false;
      h += "<p>扫描到 " + String(r) + " 个网络 <a href='/wifiscan?start=1'>重新扫描</a></p>";
      h += "<form method='POST' action='/wifisave'><label>选择网络</label><select name='ssid'>";
      for (int i=0;i<r;i++){ String s2=WiFi.SSID(i); if(s2.length()) h += "<option>" + s2 + "</option>"; }
      h += "</select><label>手动输入 SSID（可选）</label><input name='ssid2' placeholder='搜不到就填这里'>";
      h += "<label>密码</label><input name='pass' type='password' placeholder='密码'>";
      h += "<input type='submit' value='保存并重启'></form>";
    } else {
      scanBusy = false;
      h += "<p>扫描失败（" + String(r) + "）<a href='/wifiscan?start=1'>再试一次</a></p>";
    }
    h += "<p><a href='/'>返回</a></p>";
    if (r != WIFI_SCAN_RUNNING) WiFi.scanDelete();
    server.send(200,"text/html",h);
  });
  server.on("/about", HTTP_GET, [](){
    String h = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>";
    h += "<style>body{font-family:system-ui,-apple-system,sans-serif;max-width:420px;margin:20px auto;padding:0 14px;color:#222;background:#f5f5f5}";
    h += "h3{margin:6px 0 14px}table{width:100%;border-collapse:collapse;background:#fff;border-radius:12px;overflow:hidden;box-shadow:0 1px 4px rgba(0,0,0,.08)}";
    h += "td{padding:10px 14px;border-bottom:1px solid #eee;font-size:15px}td:first-child{color:#666;width:42%}";
    h += "a{display:inline-block;margin-top:14px;color:#0a66cc;text-decoration:none}</style>";
    h += "<h3>关于本机</h3><table>";
    h += "<tr><td>固件版本</td><td>" FW_VERSION "</td></tr>";
    h += "<tr><td>编译时间</td><td>" __DATE__ " " __TIME__ "</td></tr>";
    h += "<tr><td>芯片</td><td>" + String(ESP.getChipModel()) + " rev" + String(ESP.getChipRevision()) + "</td></tr>";
    h += "<tr><td>CPU</td><td>" + String(ESP.getCpuFreqMHz()) + " MHz</td></tr>";
    h += "<tr><td>Flash</td><td>" + String(ESP.getFlashChipSize()/1048576) + " MB</td></tr>";
    h += "<tr><td>SDK</td><td>" + String(ESP.getSdkVersion()) + "</td></tr>";
    h += "<tr><td>核心库</td><td>" + String(ESP.getCoreVersion()) + "</td></tr>";
    h += "<tr><td>空闲内存</td><td>" + String(ESP.getFreeHeap()) + " 字节</td></tr>";
    h += "<tr><td>MAC</td><td>" + WiFi.macAddress() + "</td></tr>";
    h += "<tr><td>WiFi</td><td>" + String(wifiOk ? "已连接" : "未连接") + (wifiOk ? " " + ip + " (" + String(rssi) + " dBm)" : "") + "</td></tr>";
    h += "<tr><td>热点</td><td>" + String(apOn ? "开启" : "关闭") + "</td></tr>";
    h += "<tr><td>NTP</td><td>" + String(ntpDone ? "已同步" : "未同步") + "</td></tr>";
    h += "<tr><td>运行时间</td><td>" + String(millis()/1000) + " 秒</td></tr>";
    h += "<tr><td>上次刷新</td><td>" + String(refreshMs) + " ms</td></tr>";
    h += "</table><p><a href='/'>返回</a></p>";
    server.send(200,"text/html",h);
  });
  server.on("/wifisave", HTTP_POST, [](){
    String s2 = server.arg("ssid");
    if (server.arg("ssid2").length()) s2 = server.arg("ssid2");
    prefs.putString("ssid", s2);
    prefs.putString("pass", server.arg("pass"));
    server.send(200,"text/html","<meta charset='utf-8'>已保存，重启中...");
    delay(800);
    ESP.restart();
  });
  connectWiFi();
  server.begin();
  drawScreen();
  lastWeather=lastScreen=millis();
}
void loop(){
  apTick();
  if (wifiOk || apOn) server.handleClient();
  wifiTick();
  static bool wifiWasOk=false;
  if (wifiOk && !wifiWasOk){ wifiWasOk=true; fetchWeather(); fetchAir(); saveState(); drawScreen(); }
  if (!wifiOk) wifiWasOk=false;
  if (!otaBusy && timeOk()) {
    time_t now = nowEpoch(); struct tm t; localtime_r(&now, &t);
    int bucket = t.tm_min * 12 + t.tm_sec / 5;
    if (bucket != lastRefreshMin) { lastRefreshMin = bucket; colonOn = ((t.tm_sec / 5) % 2 == 0); drawScreen(); }
  } else if (millis() - lastScreen >= 60000) { lastScreen = millis(); drawScreen(); }
  if(!otaBusy && wifiOk && millis()-lastWeather>=900000){lastWeather=millis();fetchWeather();fetchAir();saveState();drawScreen();}
  static uint32_t lastNtp=0;
  if(wifiOk&&millis()-lastNtp>=600000){lastNtp=millis();configTime(TZ,0,"pool.ntp.org","ntp.aliyun.com");}
  if(sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED){ if(!ntpDone){ntpDone=true;syncClockBase();Serial.println("ntp synced");} } else { ntpDone=false; }
  { time_t sys=time(nullptr); long d=(long)(sys - nowEpoch()); if(d>2||d<-2) syncClockBase(); }
  delay(otaBusy ? 1 : 50);
}
