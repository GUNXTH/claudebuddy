// ClaudeBuddy - จอกลม 1.28" (GC9A01 + ทัช CST816D) บน ESP32-C3
// แสดงสถานะการทำงานของ Claude + สถานะเครื่อง + สภาพอากาศ พร้อมน้องมาสคอตที่เล่นด้วยได้
// รับข้อมูลจาก pc_monitor.py / ClaudeBuddy.exe ผ่าน USB Serial (115200)
//
// ข้อความ: S|state|cpu|ram|HH:MM|tokens|label|msgs|sessions|disk|netDown|netUp|uptime\n
//          W|cat|desc|temp|feels|hum|wind|rain%|max|min|pm25|isDay|city\n
//
// หน้า: 0 หลัก, 1 เครื่อง, 2 Claude, 3 อากาศ, 4 เล่นกับน้อง (ปัดขวาจากหน้าหลัก)
//
// เล่นกับน้อง (หน้าหลัก และหน้า PLAY):
//   แตะตัว             -> ดีใจ / ตกใจ / หัวเราะ / โบกมือ (สุ่ม)
//   จิ้มรัวๆ 5 ครั้ง     -> มึนหัว
//   ลูบไปมาบนตัว       -> เขิน แก้มแดง มีหัวใจ
//   กดค้างบนตัว        -> กอด
//   กดค้างแล้วลาก      -> หิ้วน้องไปไหนก็ได้ ปล่อยแล้วน้องตกลงพื้น (สูงๆ จะมึน)
//   แตะที่อื่นค้างไว้   -> น้องมองตามนิ้ว
//   หน้า PLAY: ปุ่มคุกกี้ = ให้ขนม, ปุ่มบอล = เล่นบอล (แตะลูกบอลเพื่อเตะ)
//   ไม่ได้เล่นด้วยนาน ค่าความรักจะลดลง และน้องจะเหงา
// อื่นๆ: ปัดซ้าย/ขวา = เปลี่ยนหน้า, กดค้างที่ว่าง = ปรับความสว่าง

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Preferences.h>
#include "pose.h"

#define TFT_SCLK 6
#define TFT_MOSI 7
#define TFT_CS   10
#define TFT_DC   2
#define TFT_RST  -1
#define TFT_BL   3

#define TP_SDA   4
#define TP_SCL   5
#define TP_INT   0
#define TP_RST   1
#define TP_ADDR  0x15

Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *panel = new Arduino_GC9A01(bus, TFT_RST, 0, true);
Arduino_Canvas *gfx = new Arduino_Canvas(240, 240, panel);   // วาดลงบัฟเฟอร์ก่อน แล้วค่อยส่งทั้งเฟรม (ไม่กระพริบ)
Preferences prefs;

// ---------- สี (RGB565) ----------
#define C_BG      0x18C3  // #1A1A1A
#define C_CLAY    0xD40B  // #D4825F  ตัวมาสคอต
#define C_CLAYLN  0xAB07  // เส้นแบ่งช่องบนตัว
#define C_CLAYDIM 0x8AA8  // ตอนหลับ
#define C_GREY    0x6B4D
#define C_GREYLN  0x4A69
#define C_EYE     0x0000
#define C_WHITE   0xFFFF
#define C_TXT2    0x9CD3  // ข้อความรอง
#define C_TRACK   0x2945
#define C_GREEN   0x3E4B
#define C_YELLOW  0xFE60
#define C_RED     0xF2A8
#define C_BLUE    0x5D1F
#define C_ORANGE  0xFD20
#define C_PINK    0xF2F4
#define C_BLUSH   0xF3D3
#define C_TONGUE  0xE18A
#define C_COOKIE  0xCCA9
#define C_CHIP    0x59C2

const int CX = 120, CY = 120;

// ---------- ข้อมูลจาก PC ----------
State state = ST_OFFLINE;
int cpu = 0, ram = 0, disk = 0, msgs = 0, sessions = 0;
char clockStr[8] = "--:--";
char tokStr[16] = "-";
char label[32] = "run pc_monitor.py";
char netDn[12] = "-", netUp[12] = "-", uptimeStr[12] = "-";
bool haveExtra = false;
unsigned long lastMsg = 0;
unsigned long stateSince = 0;

// สภาพอากาศ
bool wxValid = false;
WCat wxCat = WC_CLEAR;
char wxDesc[24] = "";
char wxCity[20] = "";
int wxTemp = 0, wxFeels = 0, wxHum = 0, wxWind = 0, wxRain = 0, wxMax = 0, wxMin = 0, wxPm = -1;
bool wxDay = true;

// วันที่จาก PC:  D|YYYY|MM|DD  (ใช้เลือกฤดูกาลของพื้นหลัง)
int dMonth = 0, dDay = 0;
bool useSeason = false;          // หน้านี้ใช้พื้นหลังตามฤดูกาลหรือไม่
const int SEASON_NONE = -1, SEASON_HOT = 0, SEASON_RAIN = 1, SEASON_COOL = 2;

// โทเค็นย้อนหลัง 7 วัน:  H|Su,123|Mo,456|...  (เก่าสุด -> วันนี้)
long histVal[7] = {0};
char histDay[7][3] = {""};
bool histValid = false;
bool claudeGraph = false;        // หน้า CLAUDE กำลังแสดงกราฟอยู่
int histSel = 6;                 // แท่งที่เลือก (6 = วันนี้)
unsigned long graphOpenT = 0;
const int GRAPH_X0 = 42, GRAPH_STEP = 23, GRAPH_BW = 16, GRAPH_BASE = 160, GRAPH_H = 84;

bool shotPending = false;        // ส่งภาพหน้าจอทาง Serial หลังวาดเฟรมถัดไป

char rxBuf[200];
int rxLen = 0;

// ---------- หน้าจอ ----------
const int NUM_PAGES = 5;
const int PAGE_MAIN = 0, PAGE_SYS = 1, PAGE_CLAUDE = 2, PAGE_WX = 3, PAGE_PLAY = 4;
int page = 0;
unsigned long lastTouch = 0;

const uint8_t BRIGHT[] = {255, 100, 25};
const char *BRIGHT_TXT[] = {"BRIGHT 100%", "BRIGHT 40%", "BRIGHT 10%"};
int brightIdx = 0;

char toast[24] = "";
unsigned long toastUntil = 0;

// ---------- น้องมาสคอต ----------
const int S = 8;                 // ขนาดช่อง (px)
const int MX = CX - 8 * S;       // มุมซ้ายบนของกริด
const int MY = 72;               // หน้าหลัก
const int PLAY_Y = 84;           // หน้า PLAY
const int GROUND = 165;          // พื้นหน้า PLAY

Act act = ACT_NONE;
unsigned long actStart = 0, actEnd = 0;

float mOffX = 0, mOffY = 0, mVY = 0;   // ตำแหน่งน้องที่ถูกหิ้ว/ตก
bool dragging = false, falling = false, walking = false;

// ค่าความรัก (เก็บใน flash)
int aff = 50;
bool affDirty = false;
unsigned long lastAffSave = 0, lastDecay = 0, lastTapAff = 0, lastPetAff = 0;

unsigned long tapT[5] = {0};
int tapI = 0;
unsigned long nextIdle = 0;

// ขนม / บอล
bool cookieActive = false;
float cky = 0;
unsigned long feedT[4] = {0};
int feedI = 0;

bool ballActive = false;
float bx = 0, by = 0, bvx = 0, bvy = 0, bAng = 0;
unsigned long ballUntil = 0, lastKick = 0;
const int BR = 8;

// ---------- ทัช ----------
struct {
  bool down = false;
  int x0, y0, x, y, px, py;
  unsigned long t0;
  bool onM = false;
  TMode mode = TM_NONE;
  int path = 0, rev = 0, lastSign = 0;
  bool longFired = false;
} tp;

// ====================================================================
//  รับข้อมูล
// ====================================================================
State parseState(const char *s) {
  if (!strcmp(s, "idle"))  return ST_IDLE;
  if (!strcmp(s, "sleep")) return ST_SLEEP;
  if (!strcmp(s, "think")) return ST_THINK;
  if (!strcmp(s, "tool"))  return ST_TOOL;
  if (!strcmp(s, "wait"))  return ST_WAIT;
  if (!strcmp(s, "done"))  return ST_DONE;
  return ST_IDLE;
}

void handleWeather(char **f, int n) {
  if (n < 13) return;
  const char *c = f[1];
  wxCat = !strcmp(c, "partly") ? WC_PARTLY :
          !strcmp(c, "cloudy") ? WC_CLOUDY :
          !strcmp(c, "fog")    ? WC_FOG :
          !strcmp(c, "rain")   ? WC_RAIN :
          !strcmp(c, "storm")  ? WC_STORM : WC_CLEAR;
  strlcpy(wxDesc, f[2], sizeof(wxDesc));
  wxTemp = atoi(f[3]);  wxFeels = atoi(f[4]); wxHum = atoi(f[5]);
  wxWind = atoi(f[6]);  wxRain = atoi(f[7]);  wxMax = atoi(f[8]);
  wxMin = atoi(f[9]);   wxPm = atoi(f[10]);   wxDay = atoi(f[11]) != 0;
  strlcpy(wxCity, f[12], sizeof(wxCity));
  wxValid = true;
}

void handleLine(char *line) {
  char *f[16];
  int n = 0;
  char *p = line;
  f[n++] = p;
  while (*p && n < 16) {
    if (*p == '|') { *p = 0; f[n++] = p + 1; }
    p++;
  }
  if (!strcmp(f[0], "W")) { handleWeather(f, n); return; }
  // คำสั่งสำหรับถ่ายภาพหน้าจอ/สาธิต (ใช้กับ tools/screenshot.py)
  if (!strcmp(f[0], "P"))    { if (n >= 2) { page = constrain(atoi(f[1]), 0, NUM_PAGES - 1); lastTouch = millis(); claudeGraph = false; } return; }
  if (!strcmp(f[0], "G"))    { if (n >= 2) { claudeGraph = atoi(f[1]) != 0; graphOpenT = millis() - 1000; histSel = 6; lastTouch = millis(); } return; }
  if (!strcmp(f[0], "ACT"))  { if (n >= 2) startAct((Act)atoi(f[1]), n >= 3 ? atol(f[2]) : 2000); return; }
  if (!strcmp(f[0], "BALL")) { if (!ballActive) toggleBall(); return; }
  if (!strcmp(f[0], "SHOT")) { shotPending = true; return; }
  if (!strcmp(f[0], "D")) {
    if (n >= 4) { dMonth = atoi(f[2]); dDay = atoi(f[3]); }
    return;
  }
  if (!strcmp(f[0], "H")) {
    if (n < 8) return;
    for (int i = 0; i < 7; i++) {
      char *c = strchr(f[i + 1], ',');
      if (!c) return;
      *c = 0;
      strlcpy(histDay[i], f[i + 1], sizeof(histDay[i]));
      histVal[i] = atol(c + 1);
    }
    histValid = true;
    return;
  }
  if (n < 7 || strcmp(f[0], "S") != 0) return;
  State ns = parseState(f[1]);
  if (ns != state) { state = ns; stateSince = millis(); }
  cpu = constrain(atoi(f[2]), 0, 100);
  ram = constrain(atoi(f[3]), 0, 100);
  strlcpy(clockStr, f[4], sizeof(clockStr));
  strlcpy(tokStr, f[5], sizeof(tokStr));
  strlcpy(label, f[6], sizeof(label));
  if (n >= 13) {
    msgs = atoi(f[7]);
    sessions = atoi(f[8]);
    disk = constrain(atoi(f[9]), 0, 100);
    strlcpy(netDn, f[10], sizeof(netDn));
    strlcpy(netUp, f[11], sizeof(netUp));
    strlcpy(uptimeStr, f[12], sizeof(uptimeStr));
    haveExtra = true;
  }
  lastMsg = millis();
}

void pollSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (rxLen > 0) { rxBuf[rxLen] = 0; handleLine(rxBuf); rxLen = 0; }
    } else if (rxLen < (int)sizeof(rxBuf) - 1) {
      rxBuf[rxLen++] = c;
    }
  }
  if (state != ST_OFFLINE && millis() - lastMsg > 6000) {
    state = ST_OFFLINE;
    stateSince = millis();
    strlcpy(label, "run pc_monitor.py", sizeof(label));
  }
}

// ====================================================================
//  ค่าความรัก / ปฏิกิริยา
// ====================================================================
void addAff(int v) {
  int na = constrain(aff + v, 0, 100);
  if (na != aff) { aff = na; affDirty = true; }
}

void startAct(Act a, unsigned long dur) {
  act = a;
  actStart = millis();
  actEnd = actStart + dur;
}

bool actOn() { return act != ACT_NONE && millis() < actEnd; }

bool petting() { return tp.down && tp.mode == TM_STROKE && tp.rev >= 1; }
bool hugging() { return tp.down && tp.mode == TM_HUG; }
bool busy()    { return dragging || falling || petting() || hugging() || actOn() || cookieActive; }

void showToast(const char *s) {
  strlcpy(toast, s, sizeof(toast));
  toastUntil = millis() + 1200;
}

void setBrightness(int idx) {
  brightIdx = idx;
  ledcWrite(TFT_BL, BRIGHT[brightIdx]);
}

// ====================================================================
//  ตำแหน่งน้อง
// ====================================================================
bool mascotPage() { return page == PAGE_MAIN || page == PAGE_PLAY; }
int baseY() { return page == PAGE_PLAY ? PLAY_Y : MY; }
int mascotX() { return MX + (int)mOffX; }
int mascotY() { return baseY() + (int)mOffY; }

bool hitMascot(int x, int y) {
  int mx = mascotX(), my = mascotY();
  return x >= mx - 6 && x <= mx + 16 * S + 6 && y >= my - 10 && y <= my + 10 * S + 4;
}

// ====================================================================
//  การแตะ
// ====================================================================
void tapMascot() {
  unsigned long now = millis();
  tapT[tapI] = now;
  tapI = (tapI + 1) % 5;
  bool rapid = true;
  for (int i = 0; i < 5; i++) if (now - tapT[i] > 1500 || tapT[i] == 0) rapid = false;
  if (rapid) {
    memset(tapT, 0, sizeof(tapT));
    startAct(ACT_DIZZY, 2500);
    Serial.println("EV dizzy");
    return;
  }
  if (page == PAGE_MAIN && state == ST_SLEEP && !actOn()) {
    startAct(ACT_WAKE, 2600);
    Serial.println("EV wake");
    return;
  }
  const Act pool[4] = {ACT_HEART, ACT_SURPRISE, ACT_GIGGLE, ACT_WAVE};
  const int dur[4] = {1500, 1100, 1300, 1600};
  int k = random(4);
  startAct(pool[k], dur[k]);
  if (now - lastTapAff > 3000) { addAff(1); lastTapAff = now; }
  Serial.println("EV tap-mascot");
}

void feedCookie() {
  if (cookieActive || act == ACT_EAT && actOn()) return;
  unsigned long now = millis();
  int recent = 0;
  for (int i = 0; i < 4; i++) if (feedT[i] && now - feedT[i] < 60000) recent++;
  if (recent >= 4) {
    startAct(ACT_FULL, 1600);
    Serial.println("EV full");
    return;
  }
  cookieActive = true;
  cky = 36;
  Serial.println("EV cookie");
}

void toggleBall() {
  if (ballActive) { ballActive = false; return; }
  ballActive = true;
  // ปล่อยจากพื้นด้านซ้ายหรือขวา เด้งโค้งขึ้นข้ามหัวน้อง
  bool fromLeft = random(2) == 0;
  bx = fromLeft ? 40 : 200;
  by = GROUND - BR;
  bvx = (fromLeft ? 1 : -1) * random(18, 32) / 10.0;
  bvy = -random(90, 112) / 10.0;
  ballUntil = millis() + 30000;
  Serial.println("EV ball");
}

void onTap(int x, int y, bool onM) {
  if (onM) { tapMascot(); return; }
  if (page == PAGE_WX) { tapMascot(); return; }
  if (page == PAGE_CLAUDE) {
    if (claudeGraph) {
      // แตะแท่งกราฟ = เลือกวัน, แตะที่อื่น = ปิดกราฟ
      if (y >= 56 && y <= 176 && x >= GRAPH_X0 - 4 && x < GRAPH_X0 + 7 * GRAPH_STEP) {
        histSel = constrain((x - GRAPH_X0 + 4) / GRAPH_STEP, 0, 6);
      } else {
        claudeGraph = false;
      }
    } else if (y >= 92 && y <= 142 && x >= 40 && x <= 200) {
      claudeGraph = true;
      histSel = 6;
      graphOpenT = millis();
    }
    return;
  }
  if (page == PAGE_PLAY) {
    if (ballActive && (x - bx) * (x - bx) + (y - by) * (y - by) < 24 * 24) {
      bvy = -8 - random(0, 30) / 10.0;
      bvx = (bx - x) * 0.3 + random(-20, 21) / 10.0;
      ballUntil = millis() + 30000;
      if (millis() - lastTapAff > 3000) { addAff(1); lastTapAff = millis(); }
      return;
    }
    if ((x - 88) * (x - 88) + (y - 194) * (y - 194) < 22 * 22) { feedCookie(); return; }
    if ((x - 152) * (x - 152) + (y - 194) * (y - 194) < 22 * 22) { toggleBall(); return; }
  }
}

void onSwipe(int dir) {          // -1 = ปัดไปซ้าย (หน้าถัดไป), +1 = ปัดไปขวา (หน้าก่อน)
  page = (page - dir + NUM_PAGES) % NUM_PAGES;
  mOffX = 0; mOffY = 0; mVY = 0; falling = false;
  claudeGraph = false;
  Serial.printf("EV swipe %s page=%d\n", dir < 0 ? "left" : "right", page);
}

void onLongPress() {
  setBrightness((brightIdx + 1) % 3);
  showToast(BRIGHT_TXT[brightIdx]);
  Serial.printf("EV long brightness=%d\n", BRIGHT[brightIdx]);
}

// ---------- ทัช CST816D ----------
bool tpRead(uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(TP_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TP_ADDR, len) != len) return false;
  for (int i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

void tpWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(TP_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

void dragTo(int x, int y) {
  mOffX = x - (MX + 8 * S);
  mOffY = y - (baseY() + S);           // หิ้วจากหัว
  // ไม่ให้หลุดขอบจอกลม
  float cx = MX + 8 * S + mOffX - CX, cy = baseY() + 5 * S + mOffY - CY;
  float d = sqrt(cx * cx + cy * cy);
  if (d > 70) { mOffX -= cx * (1 - 70 / d); mOffY -= cy * (1 - 70 / d); }
  if (mOffY > 0) mOffY = 0;
}

void touchUp() {
  unsigned long now = millis();
  int dx = tp.x - tp.x0, dy = tp.y - tp.y0;
  int moved = abs(dx) + abs(dy);
  switch (tp.mode) {
    case TM_DRAG:
      dragging = false;
      falling = true;
      mVY = 0;
      Serial.println("EV drop");
      return;
    case TM_HUG:
      startAct(ACT_HUGBURST, 1600);
      addAff(2);
      Serial.println("EV hug");
      return;
    case TM_STROKE:
      if (tp.rev >= 1) { startAct(ACT_LOVE, 1300); Serial.println("EV pet"); return; }
      break;
    case TM_HOLD:
      onTap(tp.x0, tp.y0, true);
      return;
    default:
      break;
  }
  if (tp.longFired) return;
  if (abs(dx) > 40 && abs(dx) > abs(dy)) onSwipe(dx < 0 ? -1 : 1);
  else if (moved < 25) onTap(tp.x0, tp.y0, tp.onM);
  (void)now;
}

void pollTouch() {
  uint8_t d[6];
  if (!tpRead(0x01, d, 6)) return;
  uint8_t fingers = d[1];
  int x = ((d[2] & 0x0F) << 8) | d[3];
  int y = ((d[4] & 0x0F) << 8) | d[5];
  unsigned long now = millis();

  if (fingers > 0 && x < 240 && y < 240) {
    lastTouch = now;
    if (!tp.down) {
      tp.down = true;
      tp.x0 = tp.x = tp.px = x;
      tp.y0 = tp.y = tp.py = y;
      tp.t0 = now;
      tp.mode = TM_NONE;
      tp.path = tp.rev = tp.lastSign = 0;
      tp.longFired = false;
      tp.onM = mascotPage() && !falling && hitMascot(x, y);
      return;
    }
    int ddx = x - tp.x, ddy = y - tp.y;
    tp.px = tp.x; tp.py = tp.y;
    tp.x = x; tp.y = y;
    tp.path += abs(ddx) + abs(ddy);
    if (abs(ddx) >= 3) {
      int sg = ddx > 0 ? 1 : -1;
      if (tp.lastSign && sg != tp.lastSign) tp.rev++;
      tp.lastSign = sg;
    }
    int moved = abs(x - tp.x0) + abs(y - tp.y0);
    unsigned long held = now - tp.t0;

    if (tp.onM) {
      if (tp.mode == TM_NONE) {
        if (moved >= 12 && held < 350) tp.mode = TM_STROKE;
        else if (moved < 12 && held >= 350) tp.mode = TM_HOLD;
      }
      if (tp.mode == TM_HOLD) {
        if (moved >= 12) { tp.mode = TM_DRAG; dragging = true; act = ACT_NONE; Serial.println("EV pickup"); }
        else if (held >= 900) tp.mode = TM_HUG;
      }
      if (tp.mode == TM_DRAG) dragTo(x, y);
      if (petting() && now - lastPetAff > 600) { addAff(1); lastPetAff = now; }
      if (hugging() && now - lastPetAff > 1000) { addAff(1); lastPetAff = now; }
    } else if (!tp.longFired && moved < 20 && held > 700) {
      tp.longFired = true;
      onLongPress();
    }
  } else if (tp.down) {
    tp.down = false;
    touchUp();
    tp.mode = TM_NONE;
  }
}

// ====================================================================
//  ฟิสิกส์ / ทำท่าเองตอนว่าง
// ====================================================================
void updatePhysics() {
  if (dragging) { walking = false; return; }
  if (falling || mOffY < 0) {
    mVY += 1.3;
    mOffY += mVY;
    walking = false;
    if (mOffY >= 0) {
      float imp = mVY;
      mOffY = 0; mVY = 0; falling = false;
      if (imp > 13) startAct(ACT_DIZZY, 2300);
      else if (imp > 4) startAct(ACT_LAND, 380);
    }
    return;
  }
  // เดินกลับที่ หรือเดินไปหาลูกบอล
  float target = 0;
  bool chase = page == PAGE_PLAY && ballActive && by > GROUND - BR - 4 && fabs(bvx) < 2.5;
  if (chase) target = constrain(bx - (MX + 8 * S), -45.0f, 45.0f);
  float d = target - mOffX;
  walking = fabs(d) > 1.5 && !(actOn() && (act == ACT_EAT || act == ACT_DIZZY || act == ACT_FULL));
  if (walking) mOffX += d > 0 ? 1.6 : -1.6;
}

void updateCookie() {
  if (!cookieActive) return;
  cky += 3.5;
  if (cky >= mascotY() + 5 * S - 2) {
    cookieActive = false;
    startAct(ACT_EAT, 1600);
    addAff(5);
    feedT[feedI] = millis();
    feedI = (feedI + 1) % 4;
  }
}

void updateBall() {
  if (!ballActive) return;
  if (millis() > ballUntil || page != PAGE_PLAY) { ballActive = false; return; }
  bvy += 0.45;
  bx += bvx; by += bvy;
  bAng += bvx * 0.12;
  if (by + BR > GROUND) {                         // พื้น
    by = GROUND - BR;
    if (bvy > 0) bvy = -bvy * 0.65;
    if (fabs(bvy) < 1.2) bvy = 0;
    bvx *= 0.96;
  }
  float dx = bx - CX, dy = by - CY, d = sqrt(dx * dx + dy * dy);
  if (d > 100 - BR) {                             // ขอบจอกลม
    float nx = dx / d, ny = dy / d;
    bx = CX + nx * (100 - BR); by = CY + ny * (100 - BR);
    float dot = bvx * nx + bvy * ny;
    if (dot > 0) { bvx = (bvx - 2 * dot * nx) * 0.85; bvy = (bvy - 2 * dot * ny) * 0.85; }
  }
  if (dragging) return;
  int mx = mascotX(), my = mascotY();
  int x1 = mx + 2 * S, x2 = mx + 14 * S, y1 = my, y2 = my + 10 * S;
  if (bx > x1 - BR && bx < x2 + BR && by > y1 - BR && by < y2) {
    if (by < y1 + 6 && bvy > 0) {                 // ตกใส่หัว
      by = y1 - BR;
      bvy = -fabs(bvy) * 0.8 - 2.5;
      bvx += (bx - (mx + 8 * S)) * 0.06;
      if (!actOn()) startAct(ACT_BUMP, 650);
    } else if (bx < mx + 8 * S) { bx = x1 - BR; bvx = -fabs(bvx) - 0.5; }
    else                        { bx = x2 + BR; bvx =  fabs(bvx) + 0.5; }
  }
  // น้องเตะบอลตอนบอลกลิ้งมาถึงเท้า
  if (by > GROUND - BR - 3 && millis() - lastKick > 1200 && !falling) {
    float rel = bx - (mx + 8 * S);
    if (fabs(rel) < 6 * S + BR + 3) {
      bvx = rel > 0 ? 4.5 : -4.5;
      bvy = -7.5;
      lastKick = millis();
      startAct(ACT_GIGGLE, 700);
    }
  }
}

void maybeIdleAct() {
  unsigned long now = millis();
  if (!mascotPage() || busy() || tp.down || walking) return;
  if (page == PAGE_MAIN && state != ST_IDLE) return;
  if (now - lastTouch < 12000) return;
  if (now < nextIdle) return;
  nextIdle = now + random(7000, 14000);

  if (aff < 25 && random(2) == 0) { startAct(ACT_LONELY, 3200); return; }
  if (aff >= 80 && random(3) == 0) { startAct(ACT_LOVE, 1500); return; }
  const Act pool[5] = {ACT_WAVE, ACT_DANCE, ACT_YAWN, ACT_LOOK, ACT_STRETCH};
  const int dur[5] = {1600, 2600, 2000, 2400, 1400};
  int k = random(5);
  startAct(pool[k], dur[k]);
}

// ====================================================================
//  ตัวช่วยวาด
// ====================================================================
// ตัวหนังสือมีเงา อ่านง่ายบนพื้นหลังสี
void textAt(const char *s, int x, int y, int size, uint16_t color) {
  gfx->setTextSize(size);
  gfx->setTextColor(0x0000);
  gfx->setCursor(x + 1, y + 1);
  gfx->print(s);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(s);
}

void textCenter(const char *s, int y, int size, uint16_t color) {
  int w = strlen(s) * 6 * size;
  textAt(s, CX - w / 2, y, size, color);
}

// วาดส่วนโค้ง (องศา: 0 = ขวา, เพิ่มตามเข็มนาฬิกา)
void arcSeg(int r1, int r2, float a0, float a1, uint16_t color) {
  if (a1 < a0) { float t = a0; a0 = a1; a1 = t; }
  const float step = 3.0;
  for (float a = a0; a < a1; a += step) {
    float b = min(a + step, a1);
    float ra = a * DEG_TO_RAD, rb = b * DEG_TO_RAD;
    int x1 = CX + cos(ra) * r1, y1 = CY + sin(ra) * r1;
    int x2 = CX + cos(ra) * r2, y2 = CY + sin(ra) * r2;
    int x3 = CX + cos(rb) * r1, y3 = CY + sin(rb) * r1;
    int x4 = CX + cos(rb) * r2, y4 = CY + sin(rb) * r2;
    gfx->fillTriangle(x1, y1, x2, y2, x3, y3, color);
    gfx->fillTriangle(x2, y2, x4, y4, x3, y3, color);
  }
}

uint16_t loadColor(int v) {
  if (v < 60) return C_GREEN;
  if (v < 85) return C_YELLOW;
  return C_RED;
}

void drawHeart(int x, int y, int px, uint16_t c) {
  static const char *H[] = {".XX.XX.", "XXXXXXX", "XXXXXXX", ".XXXXX.", "..XXX..", "...X..."};
  for (int r = 0; r < 6; r++)
    for (int k = 0; k < 7; k++)
      if (H[r][k] == 'X') gfx->fillRect(x + k * px, y + r * px, px, px, c);
}

void drawStar(int x, int y, uint16_t c) {
  gfx->drawFastHLine(x - 3, y, 7, c);
  gfx->drawFastVLine(x, y - 3, 7, c);
  gfx->drawPixel(x - 1, y - 1, c); gfx->drawPixel(x + 1, y + 1, c);
  gfx->drawPixel(x + 1, y - 1, c); gfx->drawPixel(x - 1, y + 1, c);
}

void drawNote(int x, int y, uint16_t c) {
  gfx->fillCircle(x, y, 3, c);
  gfx->drawFastVLine(x + 2, y - 10, 10, c);
  gfx->drawFastVLine(x + 3, y - 10, 10, c);
  gfx->drawLine(x + 3, y - 10, x + 7, y - 6, c);
}

void drawCookie(int x, int y, int r) {
  gfx->fillCircle(x, y, r, C_COOKIE);
  int k = r / 3;
  gfx->fillRect(x - k - 1, y - k - 1, 2, 2, C_CHIP);
  gfx->fillRect(x + k, y - 1, 2, 2, C_CHIP);
  gfx->fillRect(x - 1, y + k, 2, 2, C_CHIP);
  gfx->fillRect(x + k - 1, y + k + 1, 2, 2, C_CHIP);
}

void drawBall(int x, int y, float ang) {
  gfx->fillCircle(x, y, BR, C_WHITE);
  gfx->fillCircle(x, y, 3, C_EYE);
  for (int i = 0; i < 4; i++) {
    float a = ang + i * PI / 2;
    gfx->fillCircle(x + cos(a) * 6, y + sin(a) * 6, 1, C_EYE);
  }
}

// ====================================================================
//  พื้นหลัง: ท้องฟ้าไล่สี + ดาว + เมฆ + เนินเขา
// ====================================================================
struct Sky { uint8_t t[3], b[3], h1[3], h2[3]; bool stars, clouds; };
const int SKY_DAY = 0, SKY_DAWN = 1, SKY_DUSK = 2, SKY_NIGHT = 3, SKY_CLOUDY = 4,
          SKY_RAIN = 5, SKY_STORM = 6, SKY_FOG = 7, SKY_SPACE = 8;
const Sky SKIES[] = {
  //  บน              ล่าง              เนินหลัง          เนินหน้า
  // โทนเข้มและหม่น เพื่อให้น้อง (สีส้มดินเผา) เด่นกว่าพื้นหลัง
  {{ 22,  45,  80}, { 50,  85, 115}, { 35,  70,  50}, { 25,  52,  38}, false, true },  // กลางวัน
  {{ 24,  26,  55}, { 85,  55,  70}, { 45,  42,  60}, { 30,  30,  45}, false, true },  // เช้ามืด
  {{ 30,  22,  52}, { 95,  52,  50}, { 42,  35,  55}, { 28,  25,  40}, false, true },  // เย็น
  {{  6,   8,  22}, { 22,  20,  48}, { 16,  22,  36}, { 10,  14,  26}, true,  false},  // กลางคืน
  {{ 38,  45,  58}, { 65,  72,  82}, { 36,  55,  44}, { 27,  42,  34}, false, true },  // เมฆมาก
  {{ 24,  30,  42}, { 45,  54,  66}, { 26,  44,  35}, { 20,  34,  28}, false, false},  // ฝน
  {{ 14,  16,  26}, { 32,  35,  48}, { 18,  28,  25}, { 13,  21,  19}, false, false},  // พายุ
  {{ 48,  51,  58}, { 72,  75,  82}, { 42,  52,  48}, { 32,  42,  38}, false, false},  // หมอก
  {{ 10,  11,  26}, { 24,  17,  40}, {  0,   0,   0}, {  0,   0,   0}, true,  false},  // อวกาศ
};

uint16_t skyCache[240];
int skyKey = -1, curSky = SKY_DAY;
int starX[26], starY[26];

uint16_t rgb565(int r, int g, int b) {
  r = constrain(r, 0, 255); g = constrain(g, 0, 255); b = constrain(b, 0, 255);
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

uint16_t darken(uint16_t c, float k) {
  int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  return ((int)(r * k) << 11) | ((int)(g * k) << 5) | (int)(b * k);
}

uint16_t towardWhite(uint16_t c, float k) {
  int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  r += (31 - r) * k; g += (63 - g) * k; b += (31 - b) * k;
  return (r << 11) | (g << 5) | b;
}

// ฤดูของไทยจากวันที่จริง
int curSeason() {
  if (dMonth < 1) return SEASON_NONE;
  int md = dMonth * 100 + dDay;
  if (md >= 215 && md < 515)  return SEASON_HOT;    // ร้อน 15 ก.พ. - 14 พ.ค.
  if (md >= 515 && md < 1015) return SEASON_RAIN;   // ฝน 15 พ.ค. - 14 ต.ค.
  return SEASON_COOL;                                // หนาว 15 ต.ค. - 14 ก.พ.
}

// ความสว่างตามเวลา (ใช้กับเนินเขา/ต้นไม้ของฤดูกาล)
float timeLight() {
  if (curSky == SKY_NIGHT) return 0.45;
  if (curSky == SKY_DAWN || curSky == SKY_DUSK) return 0.75;
  return 1.0;
}

void setSky(int id, bool flash) {
  int season = useSeason ? curSeason() : SEASON_NONE;
  int key = id * 2 + (flash ? 1 : 0) + (season + 1) * 100;
  curSky = id;
  if (key == skyKey) return;
  skyKey = key;
  const Sky &s = SKIES[id];
  // สีท้องฟ้าอมตามฤดู: ร้อนอมส้ม, ฝนอมเขียวเทา, หนาวอมฟ้า
  int tr = 0, tg = 0, tb = 0;
  if (season == SEASON_HOT)  { tr = 14; tg = 5;  tb = -8; }
  if (season == SEASON_RAIN) { tr = -3; tg = 5;  tb = 0; }
  if (season == SEASON_COOL) { tr = -5; tg = 0;  tb = 10; }
  for (int y = 0; y < 240; y++) {
    float f = y / 239.0;
    int r = s.t[0] + (s.b[0] - s.t[0]) * f + tr * f;
    int g = s.t[1] + (s.b[1] - s.t[1]) * f + tg * f;
    int b = s.t[2] + (s.b[2] - s.t[2]) * f + tb * f;
    if (flash) { r += 70; g += 70; b += 90; }
    skyCache[y] = rgb565(r, g, b);
  }
}

// สีเนินเขา (หลัง, หน้า) ตามฤดูกาล หรือตามธีมท้องฟ้า
void hillColors(uint16_t *back, uint16_t *front) {
  int season = useSeason ? curSeason() : SEASON_NONE;
  if (season == SEASON_NONE) {
    const Sky &s = SKIES[curSky];
    *back = rgb565(s.h1[0], s.h1[1], s.h1[2]);
    *front = rgb565(s.h2[0], s.h2[1], s.h2[2]);
    return;
  }
  static const uint8_t P[3][6] = {
    { 92, 82, 42,  72, 62, 34 },   // ร้อน: ทุ่งหญ้าสีทองแห้ง
    { 34, 84, 48,  24, 64, 36 },   // ฝน: เขียวชอุ่ม
    { 58, 70, 64,  44, 52, 50 },   // หนาว: เขียวหม่นอมเทา
  };
  float k = timeLight();
  const uint8_t *c = P[season];
  *back = rgb565(c[0] * k, c[1] * k, c[2] * k);
  *front = rgb565(c[3] * k, c[4] * k, c[5] * k);
}

int hillBackY(int x) { return 194 + sin(x * 0.035 + 1.0) * 6; }

// ต้นไม้ประจำฤดู (ด้านซ้ายของเนิน)
void drawSeasonTree(int x, int season, unsigned long t) {
  float k = timeLight();
  int base = hillBackY(x) + 2;
  uint16_t trunk = darken(0x59C5, k);
  gfx->fillRect(x - 2, base - 22, 4, 22, trunk);
  gfx->drawLine(x, base - 14, x - 6, base - 22, trunk);
  gfx->drawLine(x, base - 16, x + 6, base - 24, trunk);

  if (season == SEASON_HOT) {          // ราชพฤกษ์: ใบเขียวหม่น + ช่อดอกเหลืองห้อย
    uint16_t leaf = darken(rgb565(70, 95, 45), k);
    uint16_t flower = darken(rgb565(220, 190, 60), k);
    gfx->fillCircle(x - 6, base - 26, 7, leaf);
    gfx->fillCircle(x + 6, base - 27, 7, leaf);
    gfx->fillCircle(x, base - 33, 8, leaf);
    for (int i = 0; i < 5; i++) {
      int cx = x - 9 + i * 4 + (int)(sin(t * 0.002 + i) * 1.5);
      int len = 5 + (i * 3) % 5;
      for (int j = 0; j < len; j += 2) gfx->fillRect(cx, base - 26 + j, 2, 2, flower);
    }
  } else if (season == SEASON_RAIN) {  // เขียวชอุ่ม
    uint16_t leaf = darken(rgb565(40, 105, 55), k);
    uint16_t leaf2 = darken(rgb565(55, 125, 65), k);
    gfx->fillCircle(x - 7, base - 26, 8, leaf);
    gfx->fillCircle(x + 7, base - 27, 8, leaf);
    gfx->fillCircle(x, base - 35, 9, leaf2);
  } else {                              // หนาว: ใบส้มน้ำตาล ใบบาง
    uint16_t leaf = darken(rgb565(170, 105, 50), k);
    uint16_t leaf2 = darken(rgb565(135, 80, 45), k);
    gfx->fillCircle(x - 5, base - 26, 6, leaf2);
    gfx->fillCircle(x + 5, base - 28, 6, leaf);
    gfx->fillCircle(x, base - 33, 6, leaf);
  }
}

// ของตกแต่งตามฤดูกาล (หน้าหลัก) วาดหลังท้องฟ้า ก่อนตัวน้อง
void drawSeasonScene(unsigned long t) {
  int season = curSeason();
  if (season == SEASON_NONE) return;
  float k = timeLight();
  int hour = isdigit((unsigned char)clockStr[0]) ? atoi(clockStr) : 12;
  drawSeasonTree(30, season, t);

  if (season == SEASON_HOT) {
    // กลีบดอกราชพฤกษ์ปลิว
    uint16_t petal = darken(rgb565(220, 190, 60), k);
    for (int i = 0; i < 5; i++) {
      int ph = (t / 45 + i * 37) % 140;
      int x = 26 + ph + (int)(sin(t * 0.003 + i * 2) * 4);
      int y = 166 + ph / 5 + (int)(sin(t * 0.004 + i) * 3);
      gfx->fillRect(x, y, 2, 2, petal);
    }
  } else if (season == SEASON_RAIN) {
    // บ่อน้ำ ใบบัว และกบจิ๋ว
    int px = 176, py = 214;
    gfx->fillEllipse(px, py, 16, 4, darken(rgb565(45, 80, 115), k));
    gfx->fillEllipse(px - 7, py, 5, 2, darken(rgb565(60, 130, 70), k));
    uint16_t frog = darken(rgb565(90, 160, 70), k);
    int fx = px + 5, fy = py - 4;
    gfx->fillRoundRect(fx - 4, fy - 2, 9, 5, 2, frog);
    gfx->fillCircle(fx - 2, fy - 3, 2, frog);
    gfx->fillCircle(fx + 3, fy - 3, 2, frog);
    bool blink = (t % 3000) < 150;
    gfx->drawPixel(fx - 2, fy - 3, blink ? frog : 0x0000);
    gfx->drawPixel(fx + 3, fy - 3, blink ? frog : 0x0000);
    // หิ่งห้อยตอนกลางคืน
    if (curSky == SKY_NIGHT || curSky == SKY_DUSK) {
      for (int i = 0; i < 6; i++) {
        int x = 45 + i * 28 + (int)(sin(t * 0.0011 * (i + 1)) * 10);
        int y = 150 + (int)(cos(t * 0.0013 * (i + 2)) * 14);
        bool on = ((t / 180) + i * 3) % 10 < 6;
        gfx->fillRect(x, y, 2, 2, on ? rgb565(200, 240, 90) : rgb565(70, 80, 40));
      }
    }
  } else {
    // ใบไม้ร่วงปลิว
    uint16_t c1 = darken(rgb565(180, 115, 50), k);
    uint16_t c2 = darken(rgb565(140, 85, 45), k);
    for (int i = 0; i < 6; i++) {
      int y = 40 + ((t / 28 + i * 37) % 170);
      int x = 25 + (i * 53 + (int)(t / 60)) % 190 + (int)(sin(t * 0.003 + i) * 8);
      uint16_t c = (i % 2) ? c1 : c2;
      if ((t / 250 + i) % 2) { gfx->fillRect(x, y, 3, 2, c); gfx->drawPixel(x + 3, y + 1, c); }
      else                   { gfx->fillRect(x, y, 2, 3, c); gfx->drawPixel(x + 1, y + 3, c); }
    }
    // หมอกยามเช้า 5:00-9:00
    if (hour >= 5 && hour < 9) {
      for (int i = 0; i < 2; i++) {
        int yy = 184 + i * 10;
        uint16_t mist = towardWhite(bgAt(yy), 0.15);
        int off = (t / (70 + i * 30)) % 60;
        for (int x = 10 - off; x < 230; x += 60) gfx->drawFastHLine(x, yy, 38, mist);
      }
    }
  }
}

uint16_t bgAt(int y) { return skyCache[constrain(y, 0, 239)]; }

// ท้องฟ้าตามเวลาจริงจากคอม
int timeSky() {
  int h = isdigit((unsigned char)clockStr[0]) ? atoi(clockStr) : -1;
  if (h < 0) return (wxValid && !wxDay) ? SKY_NIGHT : SKY_DAY;
  if (h >= 5 && h < 7)   return SKY_DAWN;
  if (h >= 7 && h < 17)  return SKY_DAY;
  if (h >= 17 && h < 19) return SKY_DUSK;
  return SKY_NIGHT;
}

void initStars() {
  uint32_t seed = 12345;
  for (int i = 0; i < 26; i++) {
    do {
      seed = seed * 1103515245 + 12345; starX[i] = 20 + (seed >> 16) % 200;
      seed = seed * 1103515245 + 12345; starY[i] = 18 + (seed >> 16) % 160;
    } while ((starX[i] - CX) * (starX[i] - CX) + (starY[i] - CY) * (starY[i] - CY) > 105 * 105);
  }
}

void drawSky(unsigned long t, bool hills, bool clouds) {
  for (int y = 0; y < 240; y++) gfx->drawFastHLine(0, y, 240, skyCache[y]);
  const Sky &s = SKIES[curSky];

  if (s.stars) {
    for (int i = 0; i < 26; i++) {
      int ph = ((t / 250) + i * 7) % 13;
      if (ph == 0) continue;                         // กระพริบ
      uint16_t c = (ph < 3) ? 0x4A69 : (i % 4 == 0 ? 0xBDF7 : 0x8C71);   // ดาวหรี่ลง
      gfx->drawPixel(starX[i], starY[i], c);
      if (i % 4 == 0 && ph > 6) {                    // ดาวดวงใหญ่
        gfx->drawPixel(starX[i] + 1, starY[i], c); gfx->drawPixel(starX[i] - 1, starY[i], c);
        gfx->drawPixel(starX[i], starY[i] + 1, c); gfx->drawPixel(starX[i], starY[i] - 1, c);
      }
    }
  }

  if (s.clouds && clouds) {
    float k = curSky == SKY_CLOUDY ? 0.12 : 0.18;     // เมฆจางๆ ไม่แย่งความสนใจ
    for (int i = 0; i < 3; i++) {
      int x = (int)((t / (90 + i * 40) + i * 110) % 330) - 60;
      int y = 50 + i * 22;
      drawCloud(x, y, 7 + i * 2, towardWhite(bgAt(y), k));
    }
  }

  if (hills && (s.h1[0] | s.h1[1] | s.h1[2])) {
    uint16_t back, front;
    hillColors(&back, &front);
    for (int x = 0; x < 240; x++) {
      int yb = hillBackY(x);
      gfx->drawFastVLine(x, yb, 240 - yb, back);
      int yf = 208 + sin(x * 0.05 + 3.0) * 5;
      gfx->drawFastVLine(x, yf, 240 - yf, front);
    }
  }
}

// เงาใต้ตัวน้อง (ยิ่งถูกหิ้วสูง เงายิ่งเล็ก)
void drawShadow(int cx, int groundY, float height) {
  float k = 1.0 - min(1.0f, height / 120.0f);
  int rx = 6 * S * k + 6;
  gfx->fillEllipse(cx, groundY, rx, 3, darken(bgAt(groundY), 0.6));
}

// ====================================================================
//  วาดน้อง
// ====================================================================
// กริด 16x10 ช่อง: หัว/ตัว คอลัมน์ 2-13 แถว 0-7, แขน คอลัมน์ 0-1 / 14-15 แถว 4-5,
// ขา คอลัมน์ 3,5,10,12 แถว 8-9, ตา คอลัมน์ 4 และ 11 แถว 2-3
void drawMascot(const Pose &p, int ox, int oy, int s) {
  ox += p.dx * s / S;
  oy += p.dy * s / S + (p.sit ? s : 0);
  int sq = p.sq * s / S;
  int top = oy + sq;
  int bodyH = 8 * s - sq;

  int ayL = oy + sq / 2 + (4 - p.armL) * s;
  int ayR = oy + sq / 2 + (4 - p.armR) * s;
  const int legCols[4] = {3, 5, 10, 12};

  // ขอบสีเข้มรอบตัว ให้น้องเด่นจากพื้นหลัง
  {
    const uint16_t OL = 0x0841;
    const int b = s >= 6 ? 2 : 1;
    gfx->fillRect(ox + 2 * s - b, top - b, 12 * s + 2 * b, bodyH + 2 * b, OL);
    gfx->fillRect(ox - b, ayL - b, 2 * s + 2 * b, 2 * s + 2 * b, OL);
    gfx->fillRect(ox + 14 * s - b, ayR - b, 2 * s + 2 * b, 2 * s + 2 * b, OL);
    for (int i = 0; i < 4; i++) {
      int h = (i == 0 || i == 2) ? p.legA : p.legB;
      if (p.sit) h = 1;
      gfx->fillRect(ox + legCols[i] * s - b, oy + 8 * s, s + 2 * b, h * s + b, OL);
    }
  }

  gfx->fillRect(ox + 2 * s, top, 12 * s, bodyH, p.body);
  gfx->fillRect(ox, ayL, 2 * s, 2 * s, p.body);
  gfx->fillRect(ox + 14 * s, ayR, 2 * s, 2 * s, p.body);
  for (int i = 0; i < 4; i++) {
    int h = (i == 0 || i == 2) ? p.legA : p.legB;
    if (p.sit) h = 1;
    gfx->fillRect(ox + legCols[i] * s, oy + 8 * s, s, h * s, p.body);
  }

  // แก้มแดง
  if (p.blush) {
    int byy = top + 4 * s + s / 4;
    gfx->fillRoundRect(ox + 2 * s + s / 4, byy, s + s / 2, max(2, s / 2), 2, C_BLUSH);
    gfx->fillRoundRect(ox + 12 * s + s / 4, byy, s + s / 2, max(2, s / 2), 2, C_BLUSH);
  }

  int th = s >= 6 ? 2 : 1;
  int eox = p.eyeOX * s / S, eoy = p.eyeOY * s / S;
  unsigned long t = millis();
  for (int e = 0; e < 2; e++) {
    int ex = ox + ((e == 0 ? 4 : 11) + p.eyeDX) * s + eox;
    int ey = top + 2 * s + eoy;
    switch (p.eyes) {
      case EYE_OPEN:
        gfx->fillRect(ex, ey, s, 2 * s, C_EYE);
        break;
      case EYE_CLOSED:
        gfx->fillRect(ex - 1, ey + s + s / 2, s + 2, th, C_EYE);
        break;
      case EYE_HAPPY:
        for (int k = 0; k < th; k++) {
          gfx->drawLine(ex - s / 4, ey + s + s / 2 + k, ex + s / 2, ey + s / 2 + k, C_EYE);
          gfx->drawLine(ex + s / 2, ey + s / 2 + k, ex + s + s / 4, ey + s + s / 2 + k, C_EYE);
        }
        break;
      case EYE_X:
        for (int k = 0; k < th; k++) {
          gfx->drawLine(ex - 1 + k, ey + s / 4, ex + s - 1 + k, ey + s + s / 2, C_EYE);
          gfx->drawLine(ex + s - 1 + k, ey + s / 4, ex - 1 + k, ey + s + s / 2, C_EYE);
        }
        break;
      case EYE_WIDE:
        gfx->fillRect(ex - s / 4, ey - s / 4, s + s / 2, 2 * s + s / 2, C_EYE);
        gfx->fillRect(ex, ey + s / 4, s / 3 + 1, s / 3 + 1, C_WHITE);
        break;
      case EYE_SPIRAL: {
        int cx = ex + s / 2, cy = ey + s;
        gfx->drawCircle(cx, cy, s * 3 / 4, C_EYE);
        gfx->drawCircle(cx, cy, s * 3 / 4 - 1, C_EYE);
        float a = t * 0.012 + e * PI;
        gfx->fillCircle(cx + cos(a) * s / 3, cy + sin(a) * s / 3, max(1, s / 5), C_EYE);
        break;
      }
      case EYE_SAD: {
        gfx->fillRect(ex, ey + s, s, s, C_EYE);
        int in = e == 0 ? 1 : -1;     // ปลายคิ้วด้านในยกขึ้น
        for (int k = 0; k < th; k++)
          gfx->drawLine(ex - 1, ey + s / 2 + (in > 0 ? 2 : -1) + k, ex + s + 1, ey + s / 2 + (in > 0 ? -1 : 2) + k, C_EYE);
        break;
      }
      case EYE_SQUEEZE:   // >_<
        for (int k = 0; k < th; k++) {
          int dir = e == 0 ? 1 : -1;
          int x0 = e == 0 ? ex - 1 : ex + s + 1;
          gfx->drawLine(x0, ey + s / 4 + k, x0 + dir * (s + 1), ey + s + k, C_EYE);
          gfx->drawLine(x0 + dir * (s + 1), ey + s + k, x0, ey + s + s * 3 / 4 + k, C_EYE);
        }
        break;
    }
  }

  // ปาก
  int mx = ox + 8 * s, my = top + 5 * s;
  switch (p.mouth) {
    case MOUTH_O:
      gfx->fillRoundRect(mx - s / 2, my, s, s * 3 / 4 + 1, 2, C_EYE);
      break;
    case MOUTH_OPEN:
      gfx->fillRoundRect(mx - s * 3 / 4, my - s / 4, s * 3 / 2, s + s / 4, 3, C_EYE);
      gfx->fillRect(mx - s / 3, my + s / 2, s * 2 / 3, s / 3 + 1, C_TONGUE);
      break;
    case MOUTH_SMILE:
      for (int k = 0; k < th; k++) {
        gfx->drawLine(mx - s, my + k, mx - s / 2, my + s / 2 + k, C_EYE);
        gfx->drawLine(mx - s / 2, my + s / 2 + k, mx + s / 2, my + s / 2 + k, C_EYE);
        gfx->drawLine(mx + s / 2, my + s / 2 + k, mx + s, my + k, C_EYE);
      }
      break;
    default:
      break;
  }
}

// มองตามจุด (นิ้ว ลูกบอล ขนม)
void lookAt(Pose &p, int ox, int oy, int tx, int ty) {
  int dx = tx - (ox + 8 * S), dy = ty - (oy + 3 * S);
  p.eyeDX = 0;
  p.eyeOX = constrain(dx / 10, -4, 4);
  p.eyeOY = constrain(dy / 14, -3, 3);
}

// ปรับท่าทางตามการเล่น / ปฏิกิริยา
void applyInteraction(Pose &p, unsigned long t, bool full) {
  bool any = false;
  if (full && dragging) {
    p.eyes = EYE_WIDE; p.mouth = MOUTH_O;
    p.legA = ((t / 90) % 2) ? 1 : 2; p.legB = 3 - p.legA;     // ดิ้นขา
    p.armL = p.armR = 2; p.dy = 0; p.dx = 0; p.sit = false;
    any = true;
  } else if (full && falling) {
    p.eyes = EYE_WIDE; p.mouth = MOUTH_O; p.armL = p.armR = 2; p.dy = 0; p.sit = false;
    any = true;
  } else if (full && hugging()) {
    p.eyes = EYE_HAPPY; p.blush = true; p.mouth = MOUTH_SMILE;
    p.sq = 4 + ((t / 300) % 2) * 2; p.armL = p.armR = 1; p.dy = 0; p.sit = false;
    any = true;
  } else if (full && petting()) {
    p.eyes = EYE_HAPPY; p.blush = true; p.mouth = MOUTH_SMILE;
    p.dx = ((t / 120) % 2) ? 1 : -1; p.dy = 0; p.sit = false;
    any = true;
  } else if (actOn()) {
    unsigned long at = t - actStart;
    any = true;
    p.sit = false;
    switch (act) {
      case ACT_HEART:
        p.eyes = EYE_HAPPY; p.armL = p.armR = 1; p.blush = true; p.mouth = MOUTH_SMILE;
        p.dy = -(int)(fabs(sin(at * 0.012)) * 8);
        break;
      case ACT_SURPRISE:
        p.eyes = EYE_WIDE; p.armL = p.armR = 2; p.mouth = MOUTH_O; p.eyeDX = 0; p.eyeOX = 0;
        p.dy = at < 200 ? -6 : 0;
        break;
      case ACT_GIGGLE:
        p.eyes = EYE_HAPPY; p.mouth = MOUTH_SMILE; p.blush = true;
        p.dx = ((t / 60) % 2) ? 2 : -2;
        break;
      case ACT_WAVE:
        p.armR = ((t / 200) % 2) ? 2 : 1; p.mouth = MOUTH_SMILE;
        break;
      case ACT_DIZZY:
        p.eyes = EYE_SPIRAL; p.mouth = MOUTH_O; p.armL = p.armR = 0;
        p.dx = (int)(sin(at * 0.01) * 3); p.dy = 0;
        break;
      case ACT_HUGBURST: case ACT_LOVE:
        p.eyes = EYE_HAPPY; p.blush = true; p.mouth = MOUTH_SMILE; p.armL = p.armR = 1;
        break;
      case ACT_EAT:
        p.eyes = EYE_HAPPY; p.blush = at > 600;
        p.mouth = at < 1100 ? (((at / 170) % 2) ? MOUTH_OPEN : MOUTH_NONE) : MOUTH_SMILE;
        p.dy = ((at / 170) % 2) ? -1 : 0;
        break;
      case ACT_FULL:
        p.eyes = EYE_CLOSED; p.mouth = MOUTH_NONE;
        p.dx = ((t / 80) % 2) ? 2 : -2;
        break;
      case ACT_LAND:
        p.eyes = EYE_SQUEEZE; p.dy = 0;
        p.sq = (int)(10 * (1.0 - at / 380.0));
        break;
      case ACT_YAWN:
        if (at < 1500) { p.eyes = EYE_CLOSED; p.mouth = MOUTH_OPEN; p.armL = p.armR = 2; p.dy = -2; }
        break;
      case ACT_DANCE: {
        int ph = (t / 220) % 2;
        p.legA = ph ? 1 : 2; p.legB = ph ? 2 : 1;
        p.armL = ph ? 2 : 0; p.armR = ph ? 0 : 2;
        p.dy = ph ? -3 : 0; p.eyes = EYE_HAPPY; p.mouth = MOUTH_SMILE;
        break;
      }
      case ACT_LOOK:
        p.eyeDX = 0; p.eyeOX = (int)(sin(at * 0.004) * 4);
        break;
      case ACT_STRETCH:
        p.armL = p.armR = 2; p.dy = -3; p.eyes = EYE_CLOSED;
        break;
      case ACT_LONELY:
        p.eyes = EYE_SAD; p.dy = 1; p.sit = true;
        break;
      case ACT_BUMP:
        p.eyes = EYE_SQUEEZE; p.sq = at < 200 ? 6 : 0; p.mouth = MOUTH_O;
        break;
      case ACT_WAKE:
        if (at < 700) { p.eyes = EYE_WIDE; p.dy = -4; p.mouth = MOUTH_O; }
        else if (at < 2000) { p.eyes = EYE_CLOSED; p.mouth = MOUTH_OPEN; p.armL = p.armR = 2; }
        break;
      default:
        break;
    }
  }
  if (any && p.body == C_CLAYDIM) p.body = C_CLAY;
  if (full && walking && !dragging && !falling) {
    int ph = (t / 150) % 2;
    p.legA = ph ? 1 : 2; p.legB = ph ? 2 : 1;
    p.sit = false;
  }
}

// ของประกอบรอบตัวตามปฏิกิริยา (oy = ด้านบนของหัว)
void drawActOverlay(int ox, int oy, int s, unsigned long t, bool full) {
  int hx = ox + 8 * s;                    // กึ่งกลางหัว
  if (full && (hugging() || petting())) {
    for (int i = 0; i < 3; i++) {
      int ph = ((t / 30) + i * 33) % 100;
      int x = hx - 6 * s + i * 6 * s + (int)(sin((t + i * 300) * 0.006) * 4);
      drawHeart(x, oy - 4 - ph / 3, 2, ph < 85 ? C_PINK : C_TRACK);
    }
    return;
  }
  if (full && (dragging || falling)) {
    if (dragging) textAt("!", ox + 14 * s, oy - 18, 2, C_YELLOW);
    return;
  }
  if (!actOn()) return;
  unsigned long at = t - actStart;
  switch (act) {
    case ACT_HEART:
      drawHeart(ox + 13 * s, oy - 10 - at / 40, 3, C_PINK);
      if (at > 300) drawHeart(ox - 2, oy - 2 - (at - 300) / 50, 2, C_PINK);
      break;
    case ACT_SURPRISE:
      textAt("!", ox + 14 * s, oy - 22, 3, C_YELLOW);
      break;
    case ACT_GIGGLE:
      textAt("hehe", ox + 12 * s, oy - 12 - (at / 120) % 4, 1, C_YELLOW);
      break;
    case ACT_WAVE:
      textAt("hi!", ox + 13 * s, oy - 14, 2, C_WHITE);
      break;
    case ACT_DIZZY:
      for (int i = 0; i < 3; i++) {
        float a = at * 0.008 + i * 2.094;
        drawStar(hx + cos(a) * 6 * s, oy - 4 + sin(a) * 2 * s, C_YELLOW);
      }
      break;
    case ACT_HUGBURST: case ACT_LOVE:
      for (int i = 0; i < 4; i++) {
        float a = -PI / 2 + (i - 1.5) * 0.6;
        int r = 10 + at / 25;
        drawHeart(hx + cos(a) * r * 1.6 - 7, oy + 10 + sin(a) * r - 6, 2, at < 1100 ? C_PINK : C_TRACK);
      }
      break;
    case ACT_EAT:
      if (at < 1100) {
        for (int i = 0; i < 4; i++) {
          int ph = (at / 3 + i * 25) % 60;
          gfx->fillRect(hx - 8 + i * 5, oy + 6 * s + ph / 2, 2, 2, C_COOKIE);
        }
      } else {
        textAt("yum!", ox + 12 * s, oy - 14, 2, C_YELLOW);
      }
      break;
    case ACT_FULL:
      textAt("full!", ox + 11 * s, oy - 14, 2, C_ORANGE);
      break;
    case ACT_YAWN:
      if (at < 1500) textAt("~", ox + 13 * s, oy - 6 - at / 150, 2, C_TXT2);
      break;
    case ACT_DANCE:
      drawNote(ox - 4, oy + 10 - (at / 30) % 30, C_YELLOW);
      drawNote(ox + 15 * s, oy + 4 - (at / 25 + 15) % 30, C_BLUE);
      break;
    case ACT_LONELY:
      textAt("...", hx - 9, oy - 12, 1, C_TXT2);
      if ((at / 600) % 2) {                // น้ำตา
        int tx = ox + 4 * s + s / 2, ty = oy + s + 4 * s + (at / 60) % 8;
        gfx->fillCircle(tx, ty, max(2, s / 3), C_BLUE);
      }
      break;
    case ACT_BUMP:
      drawStar(hx - 3 * s, oy - 4, C_YELLOW);
      drawStar(hx + 3 * s, oy - 7, C_YELLOW);
      break;
    case ACT_WAKE:
      if (at < 700) textAt("!", ox + 14 * s, oy - 22, 3, C_YELLOW);
      else if (at < 2000) textAt("~", ox + 13 * s, oy - 8, 2, C_TXT2);
      break;
    default:
      break;
  }
}

// ท่าทางตามสถานะ (+ ชื่อสถานะและสี)
Pose statePose(unsigned long t, const char **title, uint16_t *titleColor) {
  Pose p;
  unsigned long st = t - stateSince;
  *titleColor = C_WHITE;
  switch (state) {
    case ST_OFFLINE:
      p.body = C_GREY; p.line = C_GREYLN; p.eyes = EYE_X;
      *title = "NO SIGNAL"; *titleColor = C_GREY;
      break;
    case ST_SLEEP:
      p.body = C_CLAYDIM; p.eyes = EYE_CLOSED; p.sit = true;
      p.dy = ((t / 1500) % 2) ? 1 : 0;
      *title = "SLEEPING"; *titleColor = C_TXT2;
      break;
    case ST_IDLE:
      p.dy = ((t / 700) % 2) ? 1 : 0;
      if (t % 3500 < 160) p.eyes = EYE_CLOSED;
      *title = "READY"; *titleColor = C_GREEN;
      break;
    case ST_THINK: {
      p.dy = ((t / 260) % 2) ? -2 : 0;
      const int look[4] = {-1, 0, 1, 0};
      p.eyeDX = look[(t / 650) % 4];
      *title = "THINKING"; *titleColor = C_ORANGE;
      break;
    }
    case ST_TOOL: {
      int ph = (t / 180) % 2;
      p.legA = ph ? 1 : 2;  p.legB = ph ? 2 : 1;
      p.armL = ph;          p.armR = 1 - ph;
      p.dy = ph ? -1 : 0;
      *title = "WORKING"; *titleColor = C_BLUE;
      break;
    }
    case ST_WAIT:
      p.armR = ((t / 350) % 2) ? 2 : 1;
      p.eyeDX = 1;
      *title = "WAITING"; *titleColor = C_YELLOW;
      break;
    case ST_DONE: {
      float j = fabs(sin(st * 0.007));
      p.dy = -(int)(j * 10);
      p.eyes = EYE_HAPPY;
      p.armL = p.armR = 1;
      p.mouth = MOUTH_SMILE;
      *title = "DONE!"; *titleColor = C_GREEN;
      break;
    }
  }
  return p;
}

// ====================================================================
//  หน้า 0: หลัก
// ====================================================================
void drawMainPage(unsigned long t) {
  unsigned long st = t - stateSince;
  bool online = state != ST_OFFLINE;

  arcSeg(110, 118, 125, 235, C_TRACK);
  arcSeg(110, 118, -55, 55, C_TRACK);
  if (online) {
    if (cpu > 0) arcSeg(110, 118, 125, 125 + 110.0 * cpu / 100, loadColor(cpu));
    if (ram > 0) arcSeg(110, 118, 55 - 110.0 * ram / 100, 55, loadColor(ram));
  }

  const char *title;
  uint16_t titleColor;
  Pose p = statePose(t, &title, &titleColor);
  int ox = mascotX(), oy = mascotY();
  if (tp.down && !tp.onM) lookAt(p, ox, oy, tp.x, tp.y);
  applyInteraction(p, t, true);
  bool inter = busy() || walking;

  textCenter(title, 28, 2, titleColor);
  textCenter(label, 48, 1, C_WHITE);

  drawShadow(ox + 8 * S + p.dx, MY + 10 * S + 3, -mOffY);
  drawMascot(p, ox, oy, S);

  int headY = oy + p.dy;
  if (inter) {
    drawActOverlay(ox, headY, S, t, true);
  } else if (state == ST_SLEEP) {
    for (int i = 0; i < 3; i++) {
      int ph = ((t / 45) + i * 33) % 100;
      textAt("z", ox + 14 * S + ph / 4, headY + 6 - ph / 3, i == 1 ? 2 : 1, ph < 80 ? C_TXT2 : C_TRACK);
    }
  } else if (state == ST_THINK) {
    int a = (t / 300) % 3;
    for (int i = 0; i < 3; i++)
      gfx->fillCircle(ox + 8 * S - 12 + i * 12, headY - 8, 3, i == a ? C_ORANGE : C_TRACK);
  } else if (state == ST_WAIT) {
    int b = ((t / 400) % 2) ? -2 : 0;
    textAt("?", ox + 15 * S, headY - 14 + b, 2, C_YELLOW);
  } else if (state == ST_DONE) {
    for (int i = 0; i < 6; i++) {
      if (((t / 150) + i) % 3 == 0) continue;
      float a = i * 60 * DEG_TO_RAD + st * 0.002;
      int x = CX + cos(a) * 80, y = MY + 40 + p.dy + sin(a) * 52;
      uint16_t c = (i % 2) ? C_YELLOW : C_WHITE;
      gfx->drawFastHLine(x - 3, y, 7, c);
      gfx->drawFastVLine(x, y - 3, 7, c);
    }
  } else if (state == ST_TOOL) {
    int ph = (t / 120) % 4;
    gfx->fillRect(ox - 6 - ph * 2, oy + 4 * S + p.dy + 2, 3, 3, C_BLUE);
  }

  if (online && cpu >= 85 && state != ST_SLEEP && !inter) {
    int x = ox + 15 * S, y = oy + p.dy + 4 + (t / 120) % 10;
    gfx->fillTriangle(x, y - 6, x - 4, y + 2, x + 4, y + 2, C_BLUE);
    gfx->fillCircle(x, y + 3, 4, C_BLUE);
  }

  if (online) {
    char buf[32];
    // "20.16M tokens": ตัวเลขสีขาว + คำว่า tokens สีอ่อน
    int tw = (strlen(tokStr) + 7) * 12;
    int tx = CX - tw / 2;
    textAt(tokStr, tx, 160, 2, C_WHITE);
    textAt(" tokens", tx + strlen(tokStr) * 12, 160, 2, C_TXT2);

    // "CPU xxx%   RAM xxx%" = 19 ตัวอักษร
    int x0 = CX - 19 * 3;
    snprintf(buf, sizeof(buf), "CPU %3d%%", cpu);
    textAt(buf, x0, 180, 1, loadColor(cpu));
    snprintf(buf, sizeof(buf), "RAM %3d%%", ram);
    textAt(buf, x0 + 11 * 6, 180, 1, loadColor(ram));

    textCenter(clockStr, 194, 2, C_TXT2);
  } else {
    textCenter("connect USB", 170, 1, C_GREY);
  }
}

// ====================================================================
//  หน้า 1: เครื่อง
// ====================================================================
void drawBar(const char *name, int v, int y) {
  textAt(name, 38, y, 2, C_WHITE);
  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", v);
  textAt(buf, 202 - strlen(buf) * 12, y, 2, loadColor(v));
  gfx->fillRoundRect(38, y + 19, 164, 7, 3, C_TRACK);
  int w = 164 * v / 100;
  if (w > 0) gfx->fillRoundRect(38, y + 19, max(w, 6), 7, 3, loadColor(v));
}

void drawSystemPage() {
  textCenter("SYSTEM", 26, 2, C_CLAY);
  if (state == ST_OFFLINE) {
    textCenter("no data", 110, 2, C_GREY);
    return;
  }
  drawBar("CPU", cpu, 54);
  drawBar("RAM", ram, 88);
  if (haveExtra) drawBar("DISK", disk, 122);

  char buf[40];
  if (haveExtra) {
    snprintf(buf, sizeof(buf), "down %s/s", netDn);
    textCenter(buf, 160, 1, C_GREEN);
    snprintf(buf, sizeof(buf), "up %s/s", netUp);
    textCenter(buf, 172, 1, C_BLUE);
    snprintf(buf, sizeof(buf), "uptime %s", uptimeStr);
    textCenter(buf, 184, 1, C_TXT2);
  }
  textCenter(clockStr, 198, 2, C_TXT2);
}

// ====================================================================
//  หน้า 2: Claude
// ====================================================================
void fmtTok(long v, char *buf, int n) {
  if (v < 1000)          snprintf(buf, n, "%ld", v);
  else if (v < 1000000)  snprintf(buf, n, "%.1fk", v / 1000.0);
  else                   snprintf(buf, n, "%.2fM", v / 1000000.0);
}

// กราฟแท่งโทเค็น 7 วัน (แตะแท่งเพื่อดูค่า, แตะที่อื่นเพื่อปิด)
void drawTokenGraph(unsigned long t) {
  textCenter("7 DAYS", 24, 2, C_CLAY);
  if (!histValid) {
    textCenter("loading...", 110, 1, C_TXT2);
    return;
  }

  long mx = 1, total = 0;
  int maxI = 6;
  for (int i = 0; i < 7; i++) {
    total += histVal[i];
    if (histVal[i] > mx) { mx = histVal[i]; maxI = i; }
  }

  // ค่าของวันที่เลือก
  char buf[32], v[16];
  fmtTok(histVal[histSel], v, sizeof(v));
  snprintf(buf, sizeof(buf), "%s %s", histSel == 6 ? "today" : histDay[histSel], v);
  textCenter(buf, 44, 1, C_WHITE);

  // เส้นฐาน + แท่ง (โตขึ้นตอนเปิด)
  float grow = min(1.0f, (t - graphOpenT) / 450.0f);
  gfx->drawFastHLine(GRAPH_X0 - 6, GRAPH_BASE, 7 * GRAPH_STEP + 4, C_TXT2);
  int topOfMax = GRAPH_BASE;
  for (int i = 0; i < 7; i++) {
    int x = GRAPH_X0 + i * GRAPH_STEP;
    int h = (int)((float)histVal[i] / mx * GRAPH_H * grow);
    if (histVal[i] > 0 && h < 2) h = 2;
    uint16_t c = i == 6 ? C_CLAY : C_BLUE;
    if (h > 0) {
      gfx->fillRect(x - 1, GRAPH_BASE - h - 1, GRAPH_BW + 2, h + 1, 0x0841);    // ขอบ
      gfx->fillRect(x, GRAPH_BASE - h, GRAPH_BW, h, c);
      gfx->drawFastHLine(x, GRAPH_BASE - h, GRAPH_BW, towardWhite(c, 0.4));    // ไฮไลต์ด้านบน
    }
    if (i == histSel) gfx->drawRect(x - 3, GRAPH_BASE - max(h, 0) - 3, GRAPH_BW + 6, max(h, 0) + 6, C_YELLOW);
    if (i == maxI) topOfMax = GRAPH_BASE - h;
    textAt(histDay[i], x + 2, GRAPH_BASE + 5, 1, i == histSel ? C_YELLOW : (i == 6 ? C_CLAY : C_TXT2));
  }

  // น้องตัวจิ๋วยืนบนแท่งที่สูงที่สุด
  if (grow >= 1.0f && mx > 1) {
    Pose p;
    p.dy = ((t / 500) % 2) ? -8 : 0;
    p.eyes = EYE_HAPPY;
    p.armL = p.armR = 1;
    const int s = 2;
    int ox = GRAPH_X0 + maxI * GRAPH_STEP + GRAPH_BW / 2 - 8 * s;
    drawMascot(p, ox, topOfMax - 10 * s - 1, s);
  }

  fmtTok(total, v, sizeof(v));
  snprintf(buf, sizeof(buf), "total %s", v);
  textCenter(buf, 180, 1, C_WHITE);
  fmtTok(total / 7, v, sizeof(v));
  snprintf(buf, sizeof(buf), "avg %s / day", v);
  textCenter(buf, 192, 1, C_TXT2);
}

void drawClaudePage(unsigned long t) {
  if (claudeGraph) { drawTokenGraph(t); return; }
  textCenter("CLAUDE", 26, 2, C_CLAY);

  const char *title;
  uint16_t titleColor;
  Pose p = statePose(t, &title, &titleColor);
  drawMascot(p, CX - 32, 50, 4);

  if (state == ST_OFFLINE) {
    textCenter(title, 110, 2, titleColor);
    return;
  }

  textCenter(tokStr, 102, 3, C_WHITE);
  textCenter("tokens today  (tap: 7 days)", 128, 1, C_TXT2);

  char buf[40];
  unsigned long sec = (t - stateSince) / 1000;
  snprintf(buf, sizeof(buf), "%s %lu:%02lu", title, sec / 60, sec % 60);
  textCenter(buf, 146, 2, titleColor);

  if (haveExtra) {
    snprintf(buf, sizeof(buf), "%d msgs  -  %d active", msgs, sessions);
    textCenter(buf, 170, 1, C_TXT2);
  }
  textCenter(label, 184, 1, C_TXT2);
  textCenter(clockStr, 198, 2, C_TXT2);
}

// ====================================================================
//  หน้า 3: สภาพอากาศ
// ====================================================================
#define C_SUN   0xFEA0
#define C_MOON  0xF7BB
#define C_CLOUD 0x8C71
#define C_CLOUD2 0x632C
#define C_RAIN  0x7DDF
#define C_UMB   0xE8E4   // ร่มสีแดง
#define C_UMB2  0xB000

void drawSun(int x, int y, unsigned long t) {
  float rot = t * 0.0008;
  for (int i = 0; i < 8; i++) {
    float a = rot + i * PI / 4;
    gfx->drawLine(x + cos(a) * 14, y + sin(a) * 14, x + cos(a) * 19, y + sin(a) * 19, C_SUN);
    gfx->drawLine(x + cos(a) * 14 + 1, y + sin(a) * 14, x + cos(a) * 19 + 1, y + sin(a) * 19, C_SUN);
  }
  gfx->fillCircle(x, y, 10, C_SUN);
}

void drawMoon(int x, int y, unsigned long t) {
  gfx->fillCircle(x, y, 11, C_MOON);
  gfx->fillCircle(x + 6, y - 4, 10, bgAt(y - 4));
  const int sx[] = {60, 88, 150, 176, 70, 190};
  const int sy[] = {66, 52, 50, 92, 92, 70};
  for (int i = 0; i < 6; i++) {
    if (((t / 400) + i * 3) % 7 == 0) continue;     // กระพริบ
    gfx->drawPixel(sx[i], sy[i], C_WHITE);
    if (i % 2) { gfx->drawPixel(sx[i] + 1, sy[i], C_WHITE); gfx->drawPixel(sx[i], sy[i] + 1, C_WHITE); }
  }
}

void drawCloud(int x, int y, int r, uint16_t c) {
  gfx->fillCircle(x, y, r, c);
  gfx->fillCircle(x + r, y - r * 2 / 3, r + 2, c);
  gfx->fillCircle(x + r * 2 + 2, y, r, c);
  gfx->fillRect(x, y, r * 2 + 2, r + 1, c);
}

// ร่ม (วาดก่อนน้อง ตัวน้องจะทับด้ามร่ม)
void drawUmbrella(int cx, int cy, int R, int bodyTop) {
  gfx->fillRect(cx - 1, cy - R / 2, 3, bodyTop - (cy - R / 2) + 2, C_GREY);
  for (int dy = 0; dy <= R; dy++) {
    int w = sqrt(R * R - dy * dy);
    gfx->drawFastHLine(cx - w, cy - dy, 2 * w, C_UMB);
  }
  for (int k = -1; k <= 1; k += 2)        // ลายบนร่ม
    for (int t = 0; t < 2; t++)
      gfx->drawLine(cx + t, cy - R, cx + k * R / 2 + t, cy, C_UMB2);
  for (int k = 0; k < 4; k++)             // ขอบหยัก
    gfx->fillCircle(cx - R + R / 4 + k * R / 2, cy + 1, R / 4 - 1, bgAt(cy));
  gfx->fillCircle(cx, cy - R - 2, 3, C_GREY);
}

void drawSunglasses(int ox, int oy, int s) {
  int ey = oy + 2 * s;
  gfx->fillRoundRect(ox + 3 * s, ey - 2, 3 * s, s + s / 2, 3, C_EYE);
  gfx->fillRoundRect(ox + 10 * s, ey - 2, 3 * s, s + s / 2, 3, C_EYE);
  gfx->fillRect(ox + 6 * s, ey + 1, 4 * s, 2, C_EYE);
  gfx->fillRect(ox + 2 * s, ey + 1, s, 2, C_EYE);
  gfx->fillRect(ox + 13 * s, ey + 1, s, 2, C_EYE);
  gfx->fillRect(ox + 3 * s + 3, ey + 1, 3, 2, C_WHITE);     // แสงสะท้อน
  gfx->fillRect(ox + 10 * s + 3, ey + 1, 3, 2, C_WHITE);
}

uint16_t pmColor(int pm) {         // เกณฑ์ PM2.5 ของไทย
  if (pm <= 15) return C_BLUE;
  if (pm <= 25) return C_GREEN;
  if (pm <= 37) return C_YELLOW;
  if (pm <= 75) return C_ORANGE;
  return C_RED;
}

void drawWeatherPage(unsigned long t) {
  const int s = 5, ox = CX - 8 * s, oy = 96;

  textCenter(wxValid ? wxCity : "WEATHER", 22, 2, C_CLAY);
  if (!wxValid) {
    Pose p;
    p.dy = ((t / 700) % 2) ? 1 : 0;
    const int look[4] = {-1, 0, 1, 0};
    p.eyeDX = look[(t / 650) % 4];
    applyInteraction(p, t, false);
    drawMascot(p, ox, oy, s);
    drawActOverlay(ox, oy + p.dy * s / S, s, t, false);
    textCenter("loading weather...", 160, 1, C_TXT2);
    return;
  }

  bool flash = wxCat == WC_STORM && (t % 2600) < 180;
  bool sunny = (wxCat == WC_CLEAR || wxCat == WC_PARTLY) && wxDay;
  bool wet = wxCat == WC_RAIN || wxCat == WC_STORM;

  // ท้องฟ้า
  if (wxCat == WC_CLEAR || wxCat == WC_PARTLY) {
    if (wxDay) drawSun(170, 66, t);
    else       drawMoon(170, 66, t);
    if (wxCat == WC_PARTLY) drawCloud(126 + (int)(sin(t * 0.0006) * 6), 72, 9, C_CLOUD);
  } else if (wxCat == WC_CLOUDY) {
    drawCloud(48 + (t / 90) % 40, 64, 9, C_CLOUD2);
    drawCloud(132 - (t / 120) % 30, 72, 11, C_CLOUD);
  } else if (wxCat == WC_FOG) {
    for (int i = 0; i < 4; i++) {
      int off = (t / (60 + i * 20)) % 50;
      for (int x = 24 - off; x < 216; x += 50)
        gfx->drawFastHLine(x, 58 + i * 11, 32, C_CLOUD2);
    }
  }

  // ฝน
  const int umbR = 40, umbCX = CX, umbCY = oy - 6;
  if (wet) {
    int drops = wxCat == WC_STORM ? 22 : 15;
    for (int i = 0; i < drops; i++) {
      int x = 30 + (i * 37) % 180;
      int y = 46 + ((t / 9) + i * 29) % 100;
      if (abs(x - umbCX) < umbR && y > umbCY - umbR - 4) continue;   // ใต้ร่มไม่เปียก
      gfx->drawLine(x, y, x - 2, y + 6, C_RAIN);
    }
    drawUmbrella(umbCX, umbCY, umbR, oy);
  }
  if (flash) {
    const int bxs[] = {58, 48, 58, 44};
    const int bys[] = {50, 72, 72, 100};
    for (int i = 0; i < 3; i++)
      for (int d = 0; d < 3; d++)
        gfx->drawLine(bxs[i] + d, bys[i], bxs[i + 1] + d, bys[i + 1], C_YELLOW);
  }

  // น้อง
  Pose p;
  p.dy = ((t / 700) % 2) ? 1 : 0;
  if (t % 4000 < 160) p.eyes = EYE_CLOSED;
  if (wet) p.armR = 1;                                // ถือร่ม
  if (wxCat == WC_STORM && flash) p.eyes = EYE_WIDE;
  if (!wxDay && !wet) p.eyeDX = 1;                    // มองพระจันทร์
  if (wxTemp <= 20) p.dy += ((t / 60) % 2) ? 1 : -1;  // หนาวสั่น
  applyInteraction(p, t, false);
  bool acting = actOn();
  drawMascot(p, ox, oy, s);
  int myo = oy + p.dy * s / S;
  if (sunny && !acting) drawSunglasses(ox, myo, s);
  if (acting) drawActOverlay(ox, myo, s, t, false);
  if (wxFeels >= 38 && !acting) {                     // ร้อนมาก เหงื่อตก
    int x = ox + 15 * s, y = myo + 2 + (t / 120) % 8;
    gfx->fillTriangle(x, y - 5, x - 3, y + 1, x + 3, y + 1, C_BLUE);
    gfx->fillCircle(x, y + 2, 3, C_BLUE);
  }

  // ตัวเลข
  char buf[40];
  snprintf(buf, sizeof(buf), "%d", wxTemp);
  int w = strlen(buf) * 18;
  int x0 = CX - (w + 22) / 2;
  textAt(buf, x0, 150, 3, C_WHITE);
  gfx->drawCircle(x0 + w + 5, 154, 3, 0x0000);
  gfx->drawCircle(x0 + w + 4, 153, 3, C_WHITE);
  gfx->drawCircle(x0 + w + 4, 153, 2, C_WHITE);
  textAt("C", x0 + w + 10, 150, 2, C_WHITE);

  snprintf(buf, sizeof(buf), "%s, feels %d", wxDesc, wxFeels);
  textCenter(buf, 178, 1, C_TXT2);
  snprintf(buf, sizeof(buf), "H %d  L %d  RH %d%%", wxMax, wxMin, wxHum);
  textCenter(buf, 190, 1, C_WHITE);

  char pmb[16], rnb[16];
  if (wxPm >= 0) snprintf(pmb, sizeof(pmb), "PM2.5 %d", wxPm); else pmb[0] = 0;
  snprintf(rnb, sizeof(rnb), "rain %d%%", wxRain);
  int total = (strlen(pmb) + (pmb[0] ? 3 : 0) + strlen(rnb)) * 6;
  int px = CX - total / 2;
  if (pmb[0]) {
    textAt(pmb, px, 202, 1, pmColor(wxPm));
    px += (strlen(pmb) + 3) * 6;
  }
  textAt(rnb, px, 202, 1, C_RAIN);
}

// ====================================================================
//  หน้า 4: เล่นกับน้อง
// ====================================================================
void drawPlayPage(unsigned long t) {
  // ค่าความรัก
  drawHeart(60, 25, 2, C_PINK);
  gfx->fillRoundRect(80, 28, 80, 7, 3, C_TRACK);
  int w = 80 * aff / 100;
  if (w > 0) gfx->fillRoundRect(80, 28, max(w, 6), 7, 3, C_PINK);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d", aff);
  textAt(buf, 165, 28, 1, C_WHITE);
  const char *mood; uint16_t mc;
  if (aff >= 80)      { mood = "loves you <3"; mc = C_PINK; }
  else if (aff >= 50) { mood = "happy";        mc = C_GREEN; }
  else if (aff >= 25) { mood = "okay";         mc = C_YELLOW; }
  else                { mood = "lonely...";    mc = C_BLUE; }
  textCenter(mood, 42, 1, mc);

  // สนามหญ้า
  {
    uint16_t edge, grass;
    hillColors(&edge, &grass);
    uint16_t tuft = towardWhite(edge, 0.12);
    gfx->fillRect(0, GROUND, 240, 240 - GROUND, grass);
    gfx->drawFastHLine(0, GROUND, 240, edge);
    gfx->drawFastHLine(0, GROUND + 1, 240, edge);
    for (int x = 30; x < 214; x += 13) {
      int h = 3 + (x * 7) % 3;
      gfx->drawLine(x, GROUND, x - 2, GROUND - h, tuft);
      gfx->drawLine(x, GROUND, x + 2, GROUND - h, tuft);
    }
  }

  // น้อง
  Pose p;
  p.dy = ((t / 700) % 2) ? 1 : 0;
  if (t % 3500 < 160) p.eyes = EYE_CLOSED;
  int ox = mascotX(), oy = mascotY();
  if (cookieActive) {
    p.mouth = MOUTH_OPEN; p.eyes = EYE_WIDE;
    lookAt(p, ox, oy, ox + 8 * S, (int)cky);
  } else if (tp.down && !tp.onM) lookAt(p, ox, oy, tp.x, tp.y);
  else if (ballActive) lookAt(p, ox, oy, (int)bx, (int)by);
  applyInteraction(p, t, true);
  drawShadow(ox + 8 * S + p.dx, GROUND + 1, -mOffY);
  drawMascot(p, ox, oy, S);
  drawActOverlay(ox, oy + p.dy, S, t, true);
  if (ballActive) {
    float h = GROUND - (by + BR);
    uint16_t hb, hf;
    hillColors(&hb, &hf);
    gfx->fillEllipse((int)bx, GROUND + 1, max(2, (int)(7 - h / 12)), 2, darken(hf, 0.6));
  }

  if (cookieActive) drawCookie(ox + 8 * S, (int)cky, 8);
  if (ballActive) drawBall((int)bx, (int)by, bAng);

  // ปุ่ม
  gfx->fillCircle(88, 194, 17, C_TRACK);
  drawCookie(88, 194, 9);
  gfx->fillCircle(152, 194, 17, C_TRACK);
  drawBall(152, 194, 0.4);
  if (ballActive) gfx->drawCircle(152, 194, 18, C_CLAY);
}

// ====================================================================
//  เฟรม
// ====================================================================
void drawFrame() {
  unsigned long t = millis();
  if (act != ACT_NONE && t >= actEnd) act = ACT_NONE;
  updatePhysics();
  updateCookie();
  updateBall();
  maybeIdleAct();

  // พื้นหลังของแต่ละหน้า
  useSeason = page == PAGE_MAIN || page == PAGE_PLAY;
  if (page == PAGE_MAIN) {
    setSky(timeSky(), false);
    drawSky(t, true, true);
    drawSeasonScene(t);            // ต้นไม้ ใบไม้ร่วง ดอกไม้ ฯลฯ ตามฤดูกาลจริง
  } else if (page == PAGE_PLAY) {
    setSky(timeSky(), false);
    drawSky(t, false, true);
  } else if (page == PAGE_WX) {
    int sk = timeSky();
    if (wxValid) {
      if (wxCat == WC_STORM)       sk = SKY_STORM;
      else if (wxCat == WC_RAIN)   sk = SKY_RAIN;
      else if (wxCat == WC_FOG)    sk = SKY_FOG;
      else if (wxCat == WC_CLOUDY) sk = wxDay ? SKY_CLOUDY : SKY_NIGHT;
      else                         sk = wxDay ? SKY_DAY : SKY_NIGHT;
    }
    bool flash = wxValid && wxCat == WC_STORM && (t % 2600) < 180;
    setSky(sk, flash);
    drawSky(t, true, false);       // หน้าอากาศวาดเมฆ/ดวงอาทิตย์เองตามสภาพจริง
  } else {
    setSky(SKY_SPACE, false);
    drawSky(t, false, false);
  }

  switch (page) {
    case PAGE_MAIN:   drawMainPage(t); break;
    case PAGE_SYS:    drawSystemPage(); break;
    case PAGE_CLAUDE: drawClaudePage(t); break;
    case PAGE_WX:     drawWeatherPage(t); break;
    default:          drawPlayPage(t); break;
  }

  // จุดบอกหน้า
  for (int i = 0; i < NUM_PAGES; i++)
    gfx->fillCircle(CX - 20 + i * 10, 224, i == page ? 3 : 2, i == page ? C_CLAY : C_TRACK);

  // ข้อความแจ้งชั่วคราว
  if (t < toastUntil) {
    int tw = strlen(toast) * 12 + 16;
    gfx->fillRoundRect(CX - tw / 2, 104, tw, 30, 8, C_TRACK);
    textCenter(toast, 112, 2, C_WHITE);
  }

  gfx->flush();
}

void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());
  initStars();

  ledcAttach(TFT_BL, 5000, 8);
  setBrightness(0);
  gfx->begin(40000000);

  pinMode(TP_INT, INPUT_PULLUP);
  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);  delay(20);
  digitalWrite(TP_RST, HIGH); delay(100);
  Wire.begin(TP_SDA, TP_SCL, 400000);
  tpWrite(0xFE, 0x01);   // ปิด auto-sleep ของชิปทัช

  prefs.begin("buddy", false);
  aff = prefs.getInt("aff", 50);

  stateSince = millis();
  lastDecay = lastAffSave = millis();
  nextIdle = millis() + 10000;
}

void loop() {
  static unsigned long lastFrame = 0, lastTp = 0;
  unsigned long now = millis();
  pollSerial();
  if (now - lastTp >= 15) {
    lastTp = now;
    pollTouch();
  }
  // ใช้ millis() ใหม่ เพราะ pollTouch() อาจตั้ง lastTouch ให้ใหม่กว่า now (ถ้าใช้ now จะลบแล้วค่าวนกลายเป็นเลขใหญ่)
  if (page != PAGE_MAIN && page != PAGE_PLAY && millis() - lastTouch > 30000UL) page = PAGE_MAIN;

  // ค่าความรักลดลง 1 ทุก 15 นาที และบันทึกลง flash ทุก 1 นาทีถ้ามีการเปลี่ยน
  if (now - lastDecay > 900000UL) { lastDecay = now; addAff(-1); }
  if (affDirty && now - lastAffSave > 60000UL) {
    prefs.putInt("aff", aff);
    affDirty = false;
    lastAffSave = now;
  }

  if (now - lastFrame >= 40) {      // ~25 fps
    lastFrame = now;
    drawFrame();
    if (shotPending) {              // ภาพหน้าจอ: RGB565 little-endian 240x240
      shotPending = false;
      Serial.print("SHOT240\n");
      Serial.write((uint8_t *)gfx->getFramebuffer(), 240 * 240 * 2);
      Serial.print("\nEND\n");
      Serial.flush();
    }
  }
}
