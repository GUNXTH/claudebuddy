#pragma once
// ตั้งค่าตามบอร์ด: เลือกให้เองจากชิปที่คอมไพล์ (ESP32-C3 หรือ ESP32-S3)
// บอร์ด S3 หมุนจอได้ 4 ทิศ (คำสั่ง O|0..3 หรือกดปุ่ม BOOT 4 ครั้ง)
// ทั้งขาอุปกรณ์และตำแหน่งภาพบนจออยู่ที่นี่ ตัวโปรแกรมหลักใช้ร่วมกัน

#if CONFIG_IDF_TARGET_ESP32S3
// ====================================================================
//  Waveshare ESP32-S3-LCD-1.47: จอเหลี่ยม ST7789 172x320 ไม่มีทัช ใช้ปุ่ม BOOT
// ====================================================================
#define BOARD_ID  "s3-lcd147"
#define HAS_TOUCH 0

#define TFT_SCLK 40
#define TFT_MOSI 45
#define TFT_CS   42
#define TFT_DC   41
#define TFT_RST  39
#define TFT_BL   48
#define TFT_HZ   80000000
#define BTN_PIN  0
#define RGB_PIN  38

// ตำแหน่งภาพทั้งหมด: V(ชื่อ, แนวตั้ง 172x320, แนวนอน 320x172)
// แนวนอน: น้องอยู่ซ้าย ตัวเลขอยู่ขวา
#define LAYOUT(V) \
  V(SCR_W, 172, 320) V(SCR_H, 320, 172) V(CX, 86, 160) V(CY, 160, 86) \
  /* หน้าหลัก (INFO_X = กึ่งกลางคอลัมน์ตัวเลข, INFO_W = ความกว้างที่ใช้ได้) */ \
  V(INFO_X, 86, 232) V(INFO_W, 172, 150) V(MAIN_MX, 22, 22) V(MY, 84, 38) \
  V(MAIN_TITLE_Y, 22, 12) V(MAIN_LABEL_Y, 44, 34) V(OFFLINE_Y, 200, 56) \
  V(GAUGE_Y, 70, 12) V(GAUGE_H, 144, 142) \
  V(TOK_Y, 176, 52) V(TOKLBL_Y, 204, 78) V(LOAD_Y, 220, 93) V(MAIN_CLOCK_Y, 238, 108) \
  V(STAR_R, 80, 68) \
  /* พื้นหลัง */ \
  V(HILL_BACK, 274, 132) V(HILL_FRONT, 288, 148) V(STAR_H, 240, 120) V(CLOUD_Y0, 50, 22) \
  V(TREE_X, 22, 157) V(PETAL_X, 16, 160) V(PETAL_Y, 246, 104) \
  V(POND_X, 132, 286) V(POND_Y, 294, 154) \
  V(FIRE_X, 14, 24) V(FIRE_STEP, 26, 52) V(FIRE_Y, 225, 122) \
  V(LEAF_X, 10, 10) V(LEAF_W, 145, 295) V(LEAF_H, 250, 110) V(MIST_Y, 264, 122) V(MIST_END, 172, 320) \
  /* หน้าเครื่อง */ \
  V(PAGE_TITLE_Y, 22, 10) V(BAR_X, 14, 14) V(BAR_W, 144, 164) V(BAR_Y, 62, 38) V(BAR_DY, 46, 38) \
  V(SYS_X, 86, 254) V(NET_Y, 206, 48) V(NET_DY, 15, 16) V(PAGE_CLOCK_Y, 256, 106) \
  /* หน้า CLAUDE */ \
  V(CL_LEFT, 86, 80) V(CL_M_Y, 56, 40) V(CL_TOK_Y, 136, 20) V(CL_TOKLBL_Y, 164, 47) \
  V(CL_ST_Y, 184, 112) V(CL_TIME_Y, 204, 132) V(CL_MSG_Y, 226, 64) V(CL_LABEL_Y, 240, 78) \
  V(CL_CLOCK_Y, 256, 98) V(CL_HINT_Y, 288, 134) \
  /* กราฟ 7 วัน */ \
  V(GRAPH_X0, 12, 14) V(GRAPH_STEP, 22, 28) V(GRAPH_BW, 16, 20) V(GRAPH_BASE, 220, 146) V(GRAPH_H, 140, 112) \
  V(GRAPH_X, 86, 264) V(GRAPH_TITLE_Y, 22, 24) V(GRAPH_SEL_Y, 44, 56) V(GRAPH_TOTAL_Y, 250, 84) V(GRAPH_AVG_Y, 266, 102) \
  /* หน้าอากาศ */ \
  V(WX_MCX, 86, 86) V(WX_Y, 130, 78) V(WX_X, 86, 238) V(WX_CITY_Y, 22, 16) V(WX_LOAD_Y, 214, 60) \
  V(SUN_X, 134, 142) V(SUN_Y, 66, 32) V(PARTLY_Y, 72, 40) V(UMB_R, 48, 46) \
  V(CLOUD1_X, 34, 20) V(CLOUD1_Y, 64, 34) V(CLOUD2_X, 94, 90) V(CLOUD2_Y, 72, 44) V(FOG_Y, 58, 26) \
  V(RAIN_X, 10, 8) V(RAIN_W, 152, 304) V(RAIN_Y, 46, 4) V(RAIN_H, 140, 120) V(BOLT_DX, 0, -6) V(BOLT_DY, 0, -36) \
  V(WX_TEMP_Y, 204, 46) V(WX_DESC_Y, 234, 80) V(WX_HL_Y, 248, 96) V(WX_PM_Y, 262, 112) \
  /* หน้าเล่น */ \
  V(PLAY_MX, 22, 96) V(PLAY_Y, 134, 57) V(GROUND, 215, 138) V(AFF_X, 26, 12) V(MOOD_X, 86, 72) V(MOOD_Y, 42, 42) \
  V(COOKIE_Y0, 56, 8) V(TUFT_X0, 6, 6) V(TUFT_X1, 170, 318) \
  V(BALL_L, 20, 24) V(BALL_R, 152, 296) V(BALL_TOP, 60, 6) V(CHASE, 20, 80) \
  V(BTN_Y, 250, 30) V(COOKIE_X, 54, 252) V(BALLBTN_X, 118, 294) V(PLAYHINT_X, 86, 273) V(PLAYHINT_Y, 278, 54) \
  /* จุดบอกหน้า / ข้อความชั่วคราว */ \
  V(DOTS_Y, 308, 163) V(TOAST_Y, 144, 70)

#define V_DECL(n, p, l) int n = p;
LAYOUT(V_DECL)
void applyLayout(bool land) {
#define V_SET(n, p, l) n = land ? l : p;
  LAYOUT(V_SET)
}
const int SCR_MAX = 320;           // ด้านที่ยาวที่สุด
const int CLOCK_SZ = 3, WX_S = 6;
#define TEXT_COL(x, w) (textCX = (x), textW = (w))

#else
// ====================================================================
//  ESP32-2424S012: ESP32-C3 + จอกลม GC9A01 240x240 + ทัช CST816D
// ====================================================================
#define BOARD_ID  "c3-round128"
#define HAS_TOUCH 1
#define SHOT_TAG  "SHOT240\n"

#define TFT_SCLK 6
#define TFT_MOSI 7
#define TFT_CS   10
#define TFT_DC   2
#define TFT_RST  -1
#define TFT_BL   3
#define TFT_HZ   40000000

#define TP_SDA   4
#define TP_SCL   5
#define TP_INT   0
#define TP_RST   1
#define TP_ADDR  0x15

const int SCR_W = 240, SCR_H = 240;
const int CX = 120, CY = 120;
const int SCR_MAX = 240;
const int MAIN_MX = 56, PLAY_MX = 56, STAR_R = 80, CLOUD_Y0 = 50, SYS_X = CX, GRAPH_X = CX;
const int WX_MCX = CX, WX_X = CX, PARTLY_Y = 72, CLOUD1_X = 48, CLOUD1_Y = 64, CLOUD2_X = 132, CLOUD2_Y = 72;
const int FOG_Y = 58, RAIN_Y = 46, MOOD_X = CX;
#define TEXT_COL(x, w)             // จอกลม: ข้อความอยู่กลางจอเสมอ

// หน้าหลัก
const int MAIN_TITLE_Y = 28, MAIN_LABEL_Y = 48, MY = 72;
const int MAIN_CLOCK_Y = 194, CLOCK_SZ = 2;
const int OFFLINE_Y = 170;
// พื้นหลัง
const int HILL_BACK = 194, HILL_FRONT = 208;
const int TREE_X = 30, PETAL_X = 26, PETAL_Y = 166;
const int POND_X = 176, POND_Y = 214;
const int FIRE_X = 45, FIRE_STEP = 28, FIRE_Y = 150;
const int LEAF_X = 25, LEAF_W = 190, LEAF_H = 170;
const int MIST_Y = 184, MIST_END = 230;
// หน้าเครื่อง
const int PAGE_TITLE_Y = 26;
const int BAR_X = 38, BAR_W = 164, BAR_Y = 54, BAR_DY = 34;
const int NET_Y = 160, NET_DY = 12, PAGE_CLOCK_Y = 198;
// กราฟ 7 วัน
const int GRAPH_X0 = 42, GRAPH_STEP = 23, GRAPH_BW = 16, GRAPH_BASE = 160, GRAPH_H = 84;
const int GRAPH_TITLE_Y = 24, GRAPH_SEL_Y = 44, GRAPH_TOTAL_Y = 180, GRAPH_AVG_Y = 192;
// หน้าอากาศ
const int WX_S = 5, WX_Y = 96, WX_CITY_Y = 22, WX_LOAD_Y = 160;
const int SUN_X = 170, SUN_Y = 66, UMB_R = 40;
const int RAIN_X = 30, RAIN_W = 180, RAIN_H = 100;
const int WX_TEMP_Y = 150, WX_DESC_Y = 178, WX_HL_Y = 190, WX_PM_Y = 202;
// หน้าเล่น
const int PLAY_Y = 84, GROUND = 165;
const int AFF_X = 60, MOOD_Y = 42, COOKIE_Y0 = 36;
const int TUFT_X0 = 30, TUFT_X1 = 214;
const int BALL_L = 40, BALL_R = 200, CHASE = 45;
const int BTN_Y = 194, COOKIE_X = 88, BALLBTN_X = 152;
// จุดบอกหน้า / ข้อความชั่วคราว
const int DOTS_Y = 224, TOAST_Y = 104;
#endif
