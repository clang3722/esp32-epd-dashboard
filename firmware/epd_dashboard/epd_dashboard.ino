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
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <time.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <Preferences.h>
#include "bigfont.h"
#include "cnfont.h"
#include "cnfont2.h"
#include "lunar.h"
#include "fishy.h"

#define FW_VERSION "v1.2.1"

Epd1619a epd;
GFXcanvas1 canvas(400, 300);

struct WiFiCfg { const char* ssid; const char* pass; };
const WiFiCfg WIFI_LIST[] = { {"", ""} };  // 默认不内置凭据，请用热点网页 /wifi 配网
const uint8_t WIFI_N = 1;
const float LAT_DEF = 23.07, LON_DEF = 109.58;
float lat = LAT_DEF, lon = LON_DEF;   // 天气坐标，网页可改，存 NVS
const long TZ = 8*3600;

bool wifiOk=false; int rssi=0;
bool apOn=false; uint32_t apStart=0; uint32_t apLastActivity=0;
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
const char* dailyQuote(){
  static const char* q[]={
    "Stay hungry, stay foolish.","Less is more.","Keep it simple.","Slow and steady wins.","Be water, my friend.",
    "Done is better than perfect.","Progress, not perfection.","Every day is a new start.","Small steps, big changes.","Breathe. You are doing fine.",
    "Do one thing at a time.","Kindness costs nothing.","Start where you are.","Keep going, keep growing.","The best time is now.",
    "Make it simple, not perfect.","Hustle in silence, shine in results.","One day at a time.","Look up, it's a new day.","Your pace is your pace.",
    "Rest is part of the work.","Tiny habits, lasting change.","Choose joy, again and again.","Trust the process.","You are more than your grades.",
    "Nothing wasted, lessons learned.","A little progress each day.","Be kind to yourself today.","Dream big, start small.","Enjoy the little things.",
    "Believe in your own pace.","Slow down and breathe.","Show up, even today.","You can do hard things.","One step at a time.",
    "A calm mind goes far.","Speak kindly to yourself.","Good things take time.","Focus on what matters.","Be curious, not perfect.",
    "Stars need darkness to shine.","Plant seeds, trust the season.","You are enough as you are.","A little patience goes far.","Make room for small joys.",
    "Fail forward.","Read a little, learn a little.","Sleep well, start fresh.","Say no when you need to.","Your effort counts.",
    "Take the first small step.","Breathe in, breathe out.","Stay curious.","Build, test, learn, repeat.","Quiet work speaks loudly.",
    "Keep your own scoreboard.","Be brave, gently.","Today is enough.","Talk less, listen more.","Grow at your own speed."
  };
  time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);
  return q[t.tm_yday % (int)(sizeof(q)/sizeof(q[0]))];
}
const char* dailyLine(){static const char* q[]={"生活需要一点留白。","少熬夜，多喝水。","今天也要元气满满。","慢慢来，比较快。","万事开头难。","吃好睡好，其余随缘。"};time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);return q[(t.tm_yday)%6];}
int daysTo(int mon,int day){time_t now=nowEpoch();struct tm t;localtime_r(&now,&t);int y=t.tm_year+1900;struct tm dt={0};dt.tm_year=y-1900;dt.tm_mon=mon-1;dt.tm_mday=day;time_t tt=mktime(&dt);if(tt<now){dt.tm_year=y+1-1900;tt=mktime(&dt);}return (tt-now)/86400+1;}

// ---- 监控 / Debug / 日志 ----
bool debugMode = false;
uint32_t lastDrawStart = 0;

const char* resetReasonStr(){
  switch(esp_reset_reason()){
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    default: return "OTHER";
  }
}

#define LOG_CAP 8192
static char logBuf[LOG_CAP];
static uint16_t logStart=0, logLen=0, logLines=0;
static uint32_t monitorLastMs=0, monitorBeatMs=0, monitorRefreshCnt=0, monitorRefreshMsSum=0;
static double monitorChargeMas=0;
static float monitorCurMa=0;
static uint8_t monitorApCli=0;

void logClear(){ logStart=0; logLen=0; logLines=0; }
void logDropOneLine(){
  if(!logLen) return;
  uint16_t i=0;
  while(i<logLen && logBuf[(logStart+i)%LOG_CAP]!='\n') i++;
  if(i<logLen) i++;
  logStart=(uint16_t)((logStart+i)%LOG_CAP);
  logLen-=i;
  if(logLines) logLines--;
}
void logWriteRaw(const char* s, uint16_t n){
  if(!debugMode || n==0) return;
  if(ESP.getFreeHeap()<22000) return;            // 堆太低就不写，防止挤爆内存
  if(n>LOG_CAP/2) n=LOG_CAP/2;
  while(logLen+n>LOG_CAP) logDropOneLine();      // 满了丢最旧的行，固定 8KB 上限
  for(uint16_t i=0;i<n;i++){
    logBuf[(logStart+logLen)%LOG_CAP]=s[i];
    logLen++;
    if(s[i]=='\n') logLines++;
  }
}
void logLine(const char* fmt, ...){
  if(!debugMode) return;
  char msg[140]; va_list ap; va_start(ap,fmt); vsnprintf(msg,sizeof(msg),fmt,ap); va_end(ap);
  uint32_t sec=millis()/1000; char line[176];
  int n=snprintf(line,sizeof(line),"[%02lu:%02lu:%02lu] %s\n",(unsigned long)(sec/3600),(unsigned long)((sec/60)%60),(unsigned long)(sec%60),msg);
  if(n<0) return;
  if(n>(int)sizeof(line)-1) n=sizeof(line)-1;
  logWriteRaw(line,(uint16_t)n);
}
String logText(){
  String s; s.reserve(logLen+1);
  for(uint16_t i=0;i<logLen;i++) s+=logBuf[(logStart+i)%LOG_CAP];
  return s;
}

// 估算电流（mA）：板子没接电流计，按当前各模块状态估的
float currentEstimate(){
  float ma=28.0f;                                 // ESP32 唤醒 + modem sleep 底噪
  if(wifiOk) ma+=16.0f;                           // STA 已连接
  if(apOn) ma+=22.0f;                             // AP 广播
  if(apOn && monitorApCli>0) ma+=14.0f;           // 有客户端连着
  if(otaBusy) ma+=40.0f;
  if(millis()-lastDrawStart<1500) ma+=45.0f;      // 屏幕刷新/清残影期间
  return ma;
}
void monitorTick(){
  uint32_t now=millis();
  if(now-monitorLastMs<1000) return;
  uint32_t dt=now-monitorLastMs; monitorLastMs=now;
  uint8_t cli=apOn?WiFi.softAPgetStationNum():0;
  if(cli!=monitorApCli){ monitorApCli=cli; logLine("ap clients=%u",cli); }
  monitorCurMa=currentEstimate();
  monitorChargeMas+=(double)monitorCurMa*dt/1000.0;   // mA·s
  if(now-monitorBeatMs>=60000){
    monitorBeatMs=now;
    logLine("I=%.1fmA Q=%.3fmAh heap=%lu rssi=%d ap=%d cli=%u debug=%d scr=%lu",
      monitorCurMa,monitorChargeMas/3600.0,(unsigned long)ESP.getFreeHeap(),rssi,apOn?1:0,cli,debugMode?1:0,
      (unsigned long)monitorRefreshCnt);
  }
}

// ---- 网络：AP 与 STA 独立管理 ----
void startAP(){WiFi.mode(WIFI_AP_STA);WiFi.softAP("EPD-Screen","12345678");apOn=true;apStart=millis();apLastActivity=apStart;Serial.printf("AP IP %s\n",WiFi.softAPIP().toString().c_str());logLine("AP on");}
void stopAP(){WiFi.softAPdisconnect(true);apOn=false;Serial.println("AP off");logLine("AP off");}
void apTick(){
  if(!apOn || otaBusy) return;
  if(debugMode) return;                           // debug 模式下热点常开，不自动关
  if(millis()-apLastActivity > AP_MS) stopAP();
}
uint32_t staBackoffMs(uint8_t f){ static const uint32_t b[5]={5000,10000,20000,40000,60000}; if(f<1) f=1; if(f>5) f=5; return b[f-1]; }
void connectWiFi(){
  if(apOn) WiFi.mode(WIFI_AP_STA); else WiFi.mode(WIFI_STA);
  wifiOk=false; staTrying=false; staFail=0; staNextTry=0;
}
void wifiTick(){
  if(otaBusy) return;
  if(WiFi.status()==WL_CONNECTED){
    if(!wifiOk){
      wifiOk=true; ip=WiFi.localIP().toString(); rssi=WiFi.RSSI();
      strncpy(ssid, WiFi.SSID().c_str(), sizeof(ssid)-1);
      configTime(TZ,0,"pool.ntp.org","ntp.aliyun.com");
      staFail=0; staTrying=false;
      Serial.printf("wifi ok %s\n", ip.c_str());
      logLine("wifi ok %s rssi=%d", ip.c_str(), rssi);
    }
    return;
  }
  if(wifiOk){ wifiOk=false; staTrying=false; }
  if(staTrying){
    if(millis()-staStart >= 15000){
      staTrying=false; staFail++;
      staNextTry=millis()+staBackoffMs(staFail);
      Serial.printf("wifi fail #%u, retry in %lu s\n",staFail,(unsigned long)(staBackoffMs(staFail)/1000));
      logLine("wifi fail #%u, retry %lus",staFail,(unsigned long)(staBackoffMs(staFail)/1000));
    }
    return;
  }
  if(staFail>0 && (int32_t)(millis()-staNextTry) < 0) return;
  String s0=prefs.getString("ssid",""); String p0=prefs.getString("pass","");
  if(s0.length()==0) return;
  Serial.printf("wifi try %s\n",s0.c_str());
  logLine("wifi try %s",s0.c_str());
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
void fetchWeather(){if(!wifiOk)return;WiFiClientSecure c;c.setInsecure();HTTPClient http;char url[400];snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset&timezone=auto",lat,lon);http.begin(c,url);http.setConnectTimeout(5000);http.setTimeout(8000);int code=http.GET();Serial.printf("w http %d\n",code);logLine("weather http %d",code);if(code==200){DynamicJsonDocument d(2048);if(!deserializeJson(d,http.getString())){JsonObject cu=d["current"];if(!cu.isNull()){tNow=cu["temperature_2m"]|NAN;hum=cu["relative_humidity_2m"]|NAN;tFeel=cu["apparent_temperature"]|NAN;wind=cu["wind_speed_10m"]|NAN;int wc=cu["weather_code"]|(-1);if(wc>=0)desc=wcName(wc);}JsonObject dy=d["daily"];if(!dy.isNull()){tMax=dy["temperature_2m_max"][0].as<float>();tMin=dy["temperature_2m_min"][0].as<float>();const char* sr=dy["sunrise"][0];const char* ss=dy["sunset"][0];if(sr&&ss){strncpy(sunrise,sr+11,5);sunrise[5]=0;strncpy(sunset,ss+11,5);sunset[5]=0;}}}}http.end();}
void fetchAir(){if(!wifiOk)return;WiFiClientSecure c;c.setInsecure();HTTPClient http;char url[200];snprintf(url,sizeof(url),"https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.2f&longitude=%.2f&current=pm2_5",lat,lon);http.begin(c,url);http.setConnectTimeout(5000);http.setTimeout(8000);int code=http.GET();Serial.printf("air http %d\n",code);logLine("air http %d",code);if(code==200){DynamicJsonDocument d(2048);if(!deserializeJson(d,http.getString())){JsonObject cu=d["current"];if(!cu.isNull())pm25=cu["pm2_5"].as<float>();}}http.end();}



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
  lastDrawStart=millis();
  uint32_t t0=millis();char b[40];
  canvas.fillScreen(GxEPD_WHITE);canvas.setTextColor(GxEPD_BLACK);canvas.setTextWrap(false);
  {

    // 顶栏：时间大字居中 + 在线状态
    clockStr(b,0); if(!colonOn) b[2]=' '; drawBig(b,(400-bigWidth(b))/2,2);
    drawCN(wifiOk?"在线":"离线",340,10);
    if (apOn) {
      canvas.setFont(&FreeSansBold9pt7b);
      if (debugMode) {
        canvas.setCursor(340, 46); canvas.print("debug");
      } else {
        int left = (int)((AP_MS - (millis() - apLastActivity)) / 60000) + 1; if(left<1) left=1;
        char ab[16]; snprintf(ab, sizeof(ab), "AP %dm", left);
        canvas.setCursor(330, 46); canvas.print(ab);
      }
    }

    // 日期行
    time_t now=nowEpoch(); struct tm t;
    if(timeOk()) localtime_r(&now,&t); else { t.tm_mon=0; t.tm_mday=1; t.tm_wday=0; }
    canvas.setFont(&FreeSansBold9pt7b);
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

    // 天气区：左温度大字 + 中描述 + 右三项（旧排版）
    if(!isnan(tNow)){
      char tb[8]; snprintf(tb,8,"%.0f",tNow);
      drawBig(tb,16,78);
      drawCN("℃",16+bigWidth(tb)+4,94);
      if(desc[0]) drawCN(desc,110,84);
      canvas.setFont(&FreeSansBold9pt7b);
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
    canvas.setFont(&FreeSansBold9pt7b);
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
    { const char* d = dailyQuote(); canvas.setFont(&FreeSansBold9pt7b); int16_t qx1,qy1; uint16_t qw,qh; canvas.getTextBounds(d,0,0,&qx1,&qy1,&qw,&qh); canvas.setCursor((400-qw)/2-qx1, 246); canvas.print(d); }

    canvas.drawFastHLine(14,256,372,GxEPD_BLACK);

    // 倒计时
    canvas.setFont(&FreeSansBold9pt7b);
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
  // 刷新：首次 OTP 全刷，之后 237ms 快速，每 30 分钟清一次残影（省电）
  static bool firstRef = true;
  static uint32_t lastClear = 0;
  if (firstRef) { firstRef=false; lastClear=millis(); epd.loadLUT(EPD_FAST_LUT); epdWriteInv(); epd.refreshCustom(); }
  else {
    bool clr = (millis() - lastClear >= 1800000);
    if (clr) lastClear = millis();
    epd.loadLUT(clr ? EPD_CLEAR_LUT : EPD_FAST_LUT);
    epdWriteInv();
    epd.refreshCustom();
    if (clr) epd.loadLUT(EPD_FAST_LUT);
  }
  refreshMs=millis()-t0;
  monitorRefreshCnt++; monitorRefreshMsSum+=refreshMs;
  Serial.printf("screen %lu ms\n",(unsigned long)refreshMs);
}

void setup(){
  Serial.begin(115200);delay(500);Serial.println("=== EPD CN full ===");
  epd.begin();
  WiFi.setSleep(true);   // 开 modem sleep，省电大头
  prefs.begin("epd",false);
  loadState();
  debugMode = prefs.getBool("debug", false);
  lat = prefs.getFloat("lat", LAT_DEF);
  lon = prefs.getFloat("lon", LON_DEF);
  monitorLastMs = monitorBeatMs = millis();
  logLine("boot %s reason=%s heap=%lu", FW_VERSION, resetReasonStr(), (unsigned long)ESP.getFreeHeap());
  startAP();
  drawScreen();
  server.on("/", HTTP_GET, [](){
    apLastActivity = millis();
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
      "<p><a href='/wifi'>WiFi 设置</a></p><p><a href='/about'>关于本机</a></p><p><a href='/monitor'>监控 / Debug</a></p>");
  });
  server.on("/update", HTTP_POST, [](){
    apLastActivity = millis();
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
    otaBusy = false;
    delay(1000);
    ESP.restart();
  }, [](){
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      otaBusy = true;
      logLine("ota start");
      Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      Update.write(upload.buf, upload.currentSize);
    } else if (upload.status == UPLOAD_FILE_END) {
      logLine("ota end");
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
    apLastActivity = millis();
    String h = wcss;
    h += "<h3>WiFi 设置</h3><p><a href='/wifiscan?start=1'>扫描附近网络</a></p>";
    h += "<form method='POST' action='/wifisave'><label>SSID</label><input name='ssid2' placeholder='Wi-Fi 名称'>";
    h += "<label>密码</label><input name='pass' type='password' placeholder='密码'>";
    h += "<input type='submit' value='保存并重启'></form><p><a href='/'>返回</a></p>";
    server.send(200,"text/html",h);
  });
  server.on("/wifiscan", HTTP_GET, [](){
    apLastActivity = millis();
    // 同步扫描：先把 STA 从连接/重试状态里摘出来，避免 esp_wifi_scan_start 报错(-2)
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect(false, false);
      staTrying = false; staFail = 0; staNextTry = 0;
      delay(200);
    }
    WiFi.scanDelete();
    delay(50);
    int r = WiFi.scanNetworks(false, false, false, 400);
    if (r < 0) { delay(300); WiFi.disconnect(false, false); delay(200); r = WiFi.scanNetworks(false, false, false, 400); }
    String h = wcss;
    h += "<h3>WiFi 扫描</h3>";
    if (r > 0) {
      h += "<p>扫描到 " + String(r) + " 个网络 <a href='/wifiscan'>重新扫描</a></p>";
      h += "<form method='POST' action='/wifisave'><label>选择网络</label><select name='ssid'>";
      for (int i=0;i<r;i++){ String s2=WiFi.SSID(i); if(s2.length()) h += "<option>" + s2 + "</option>"; }
      h += "</select><label>手动输入 SSID（可选）</label><input name='ssid2' placeholder='搜不到就填这里'>";
      h += "<label>密码</label><input name='pass' type='password' placeholder='密码'>";
      h += "<input type='submit' value='保存并重启'></form>";
    } else if (r == 0) {
      h += "<p>没扫到网络 <a href='/wifiscan'>再试一次</a>（靠近路由器试试）</p>";
    } else {
      h += "<p>扫描失败（" + String(r) + "）<a href='/wifiscan'>再试一次</a></p>";
    }
    h += "<p><a href='/wifi'>返回</a></p>";
    WiFi.scanDelete();
    server.send(200,"text/html",h);
  });
  server.on("/about", HTTP_GET, [](){
    apLastActivity = millis();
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
    h += "<tr><td>Debug</td><td>" + String(debugMode ? "开启（热点常开 + 日志）" : "关闭") + "</td></tr>";
    h += "<tr><td>复位原因</td><td>" + String(resetReasonStr()) + "</td></tr>";
    h += "</table><p><a href='/monitor'>监控 / Debug</a></p><p><a href='/'>返回</a></p>";
    server.send(200,"text/html",h);
  });
  server.on("/monitor", HTTP_GET, [](){
    apLastActivity = millis();
    static const char* page = R"HTML(<!doctype html><meta charset=utf-8><meta name='viewport' content='width=device-width,initial-scale=1'><title>监控 / Debug</title>
<style>
body{font-family:system-ui,-apple-system,sans-serif;max-width:460px;margin:16px auto;padding:0 12px;color:#222;background:#f5f5f5}
h3{margin:6px 0 10px}h4{margin:16px 0 6px;color:#555;font-size:13px}
.card{background:#fff;border-radius:12px;padding:12px 14px;box-shadow:0 1px 4px rgba(0,0,0,.08);margin-bottom:10px}
.big{font-size:30px;font-weight:700}.unit{font-size:13px;color:#888;margin-left:4px}
.row{display:flex;justify-content:space-between;font-size:14px;padding:4px 0;border-bottom:1px solid #f0f0f0}.row:last-child{border:0}.row b{font-weight:600}
a.btn{display:inline-block;margin:6px 6px 0 0;padding:8px 14px;border-radius:8px;background:#222;color:#fff;text-decoration:none;font-size:14px}
a.btn.g{background:#0a66cc}a.btn.r{background:#b3261e}
pre{background:#111;color:#9f9;border-radius:8px;padding:10px;font-size:11px;line-height:1.35;max-height:280px;overflow:auto;white-space:pre-wrap;word-break:break-all}
.note{font-size:12px;color:#888;line-height:1.5}
input{width:100%;box-sizing:border-box;padding:9px;margin:6px 0;font-size:15px;border:1px solid #ccc;border-radius:8px;background:#fff}
input[type=submit]{background:#222;color:#fff;border:0;font-weight:600}
label{font-size:14px;color:#555}
</style>
<h3>监控 / Debug</h3>
<div class=card>
<div><span class=big id=ma>--</span><span class=unit>mA（估算）</span></div>
<div class=row><span>本次耗电</span><b><span id=mah>--</span> mAh</b></div>
<div class=row><span>平均电流</span><b><span id=avg>--</span> mA</b></div>
<div class=row><span>按 4000mAh 估算续航</span><b id=batt>--</b></div>
<div class=row><span>运行时间</span><b id=up>--</b></div>
<div class=row><span>WiFi</span><b id=wifi>--</b></div>
<div class=row><span>热点 / 客户端</span><b id=ap>--</b></div>
<div class=row><span>屏幕刷新</span><b id=scr>--</b></div>
<div class=row><span>空闲内存 / 最低</span><b id=heap>--</b></div>
<div class=row><span>复位原因</span><b id=rst>--</b></div>
</div>
<p id=dbg></p>
<a class=btn href='/debug?set=1'>开启 Debug</a>
<a class=btn href='/debug?set=0'>关闭 Debug</a>
<a class=btn href='/'>返回</a>
<h4>天气坐标</h4>
<form class=card method='POST' action='/weatherloc'>
<label>纬度（-90 ~ 90）</label><input name='lat' value='{{LAT}}' inputmode='decimal'>
<label>经度（-180 ~ 180）</label><input name='lon' value='{{LON}}' inputmode='decimal'>
<input type='submit' value='保存并刷新天气'>
</form>
<p class=note style="margin-top:-4px">默认 23.07, 109.58（广东）。保存进 NVS，立即重新拉天气并重画屏幕。</p>
<h4>日志 <span id=logmeta></span></h4>
<pre id=log>（暂无日志）</pre>
<a class=btn g href='/logs.txt'>下载日志</a>
<a class=btn r href='/logs/clear'>清空日志</a>
<p class=note>电流为按模块状态软件估算（板子没接电流计）。打开 Debug 后热点常开、屏幕 AP 位显示 debug，日志自动记录：环形缓冲 8KB，满了自动覆盖最旧的行。</p>
<script>
function fmt(ms){var s=Math.floor(ms/1000);var h=Math.floor(s/3600),m=Math.floor(s/60)%60,c=s%60;return [h,m,c].map(function(x){return String(x).padStart(2,'0')}).join(':')}
function set(id,v){document.getElementById(id).textContent=v}
async function tick(){
  try{
    var s=await (await fetch('/api/status?t='+Date.now())).json();
    set('ma',s.ma.toFixed(1)); set('mah',s.mah.toFixed(3)); set('avg',s.avg.toFixed(1));
    set('batt', s.avg>0 ? (4000/s.avg).toFixed(1)+' 小时' : '--');
    set('up',fmt(s.up));
    set('wifi', s.wifi ? ('已连接 '+s.ip+' '+s.rssi+'dBm') : '未连接');
    set('ap', (s.ap?'开':'关')+' / '+s.cli);
    set('scr', s.scr+' 次，平均 '+s.sms+' ms');
    set('heap', s.heap+' / '+s.minheap);
    set('rst', s.rst);
    document.getElementById('dbg').innerHTML = s.dbg ? '<span style="color:#b3261e;font-weight:600">Debug 已开启：热点不自动关闭 + 日志记录中</span>' : 'Debug 已关闭';
    var l=await (await fetch('/api/log?t='+Date.now())).text();
    document.getElementById('log').textContent=l||'（暂无日志，打开 Debug 后开始记录）';
    document.getElementById('logmeta').textContent='（'+s.lines+' 行 / '+s.logb+' / 8192 字节）';
  }catch(e){}
}
tick();setInterval(tick,2000);
</script>)HTML";
    String p = page;
    p.replace("{{LAT}}", String(lat, 4));
    p.replace("{{LON}}", String(lon, 4));
    server.send(200, "text/html", p);
  });
  server.on("/api/status", HTTP_GET, [](){
    apLastActivity = millis();
    uint32_t up = millis();
    float avg = up ? (float)(monitorChargeMas * 1000.0 / (double)up) : 0.0f;
    char b[512];
    snprintf(b, sizeof(b),
      "{\"ma\":%.1f,\"mah\":%.3f,\"avg\":%.1f,\"up\":%lu,\"wifi\":%d,\"ip\":\"%s\",\"rssi\":%d,"
      "\"ap\":%d,\"cli\":%u,\"dbg\":%d,\"scr\":%lu,\"sms\":%lu,\"heap\":%lu,\"minheap\":%lu,"
      "\"lines\":%u,\"logb\":%u,\"rst\":\"%s\"}",
      monitorCurMa, monitorChargeMas / 3600.0, avg, (unsigned long)up,
      wifiOk ? 1 : 0, ip.c_str(), rssi,
      apOn ? 1 : 0, (unsigned)monitorApCli, debugMode ? 1 : 0,
      (unsigned long)monitorRefreshCnt,
      monitorRefreshCnt ? (unsigned long)(monitorRefreshMsSum / monitorRefreshCnt) : 0UL,
      (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(),
      (unsigned)logLines, (unsigned)logLen, resetReasonStr());
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", b);
  });
  server.on("/api/log", HTTP_GET, [](){
    apLastActivity = millis();
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/plain; charset=utf-8", logText());
  });
  server.on("/logs.txt", HTTP_GET, [](){
    apLastActivity = millis();
    server.sendHeader("Content-Disposition", "attachment; filename=\"epd-log.txt\"");
    server.send(200, "text/plain; charset=utf-8", logText());
  });
  server.on("/logs/clear", HTTP_GET, [](){
    apLastActivity = millis();
    logClear();
    if (debugMode) logLine("logs cleared");
    server.sendHeader("Location", "/monitor");
    server.send(302, "text/plain", "");
  });
  server.on("/debug", HTTP_GET, [](){
    bool on = server.arg("set") == "1";
    if (on && !debugMode) {
      debugMode = true;
      prefs.putBool("debug", true);
      logClear();
      logLine("debug on, fw=%s", FW_VERSION);
      if (!apOn) startAP();
      apLastActivity = millis();
      drawScreen();
    } else if (!on && debugMode) {
      logLine("debug off");
      debugMode = false;
      prefs.putBool("debug", false);
      apLastActivity = millis();
      drawScreen();
    }
    server.sendHeader("Location", "/monitor");
    server.send(302, "text/plain", "");
  });
  server.on("/weatherloc", HTTP_POST, [](){
    apLastActivity = millis();
    String slat = server.arg("lat");
    String slon = server.arg("lon");
    float nlat = slat.toFloat();
    float nlon = slon.toFloat();
    if (!slat.length() || !slon.length() || !(nlat > -90.0f && nlat < 90.0f && nlon > -180.0f && nlon < 180.0f)) {
      server.send(200, "text/html; charset=utf-8", "<meta charset='utf-8'>坐标不合法（纬度 -90~90，经度 -180~180）<p><a href='/monitor'>返回</a></p>");
      return;
    }
    lat = nlat; lon = nlon;
    prefs.putFloat("lat", lat);
    prefs.putFloat("lon", lon);
    logLine("weather loc %.4f,%.4f", lat, lon);
    if (wifiOk) { fetchWeather(); fetchAir(); saveState(); }
    drawScreen();
    server.sendHeader("Location", "/monitor");
    server.send(302, "text/plain", "");
  });
  server.on("/wifisave", HTTP_POST, [](){
    apLastActivity = millis();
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
  monitorTick();
  if (wifiOk || apOn) server.handleClient();
  wifiTick();
  static bool wifiWasOk=false;
  if (wifiOk && !wifiWasOk){ wifiWasOk=true; fetchWeather(); fetchAir(); saveState(); drawScreen(); }
  if (!wifiOk) wifiWasOk=false;
  static uint32_t lastNtp=0;
  if(wifiOk&&millis()-lastNtp>=600000){lastNtp=millis();configTime(TZ,0,"pool.ntp.org","ntp.aliyun.com");}
  // 校时/系统时间跳变后立刻重绘，避免联网后最长等一分钟才显示正确时间
  if(sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED){
    if(!ntpDone){
      ntpDone=true;
      bool noBase=(clkBaseEpoch<=1700000000);
      long jump=(long)(time(nullptr)-nowEpoch());
      syncClockBase();
      Serial.println("ntp synced");logLine("ntp synced");
      if(noBase||jump>2||jump<-2){ time_t now=nowEpoch();struct tm t;localtime_r(&now,&t); lastRefreshMin=t.tm_hour*60+t.tm_min;colonOn=(t.tm_min%2==0);lastScreen=millis();drawScreen(); }
    }
  } else { ntpDone=false; }
  { time_t sys=time(nullptr); long d=(long)(sys - nowEpoch()); if(d>2||d<-2){ syncClockBase(); if(!otaBusy){ time_t now=nowEpoch();struct tm t;localtime_r(&now,&t); lastRefreshMin=t.tm_hour*60+t.tm_min;colonOn=(t.tm_min%2==0);lastScreen=millis();drawScreen(); } } }
  if (!otaBusy && timeOk()) {
    time_t now = nowEpoch(); struct tm t; localtime_r(&now, &t);
    int bucket = t.tm_hour * 60 + t.tm_min;   // 每分钟只刷一次屏（原来每5秒刷一次，很费电）
    if (bucket != lastRefreshMin) { lastRefreshMin = bucket; colonOn = (t.tm_min % 2 == 0); lastScreen = millis(); drawScreen(); }
  } else if (!otaBusy && millis() - lastScreen >= 60000) { lastScreen = millis(); drawScreen(); }
  if(!otaBusy && wifiOk && millis()-lastWeather>=900000){lastWeather=millis();fetchWeather();fetchAir();saveState();drawScreen();}
  delay(otaBusy ? 1 : 50);
}
