#pragma once
#include <stdint.h>

enum State { ST_OFFLINE, ST_IDLE, ST_SLEEP, ST_THINK, ST_TOOL, ST_WAIT, ST_DONE };
enum WCat { WC_CLEAR, WC_PARTLY, WC_CLOUDY, WC_FOG, WC_RAIN, WC_STORM };
enum Eyes { EYE_OPEN, EYE_CLOSED, EYE_HAPPY, EYE_X, EYE_WIDE, EYE_SPIRAL, EYE_SAD, EYE_SQUEEZE };
enum Mouth { MOUTH_NONE, MOUTH_O, MOUTH_OPEN, MOUTH_SMILE };

// ท่าทาง/ปฏิกิริยาของน้อง
enum Act {
  ACT_NONE, ACT_HEART, ACT_SURPRISE, ACT_GIGGLE, ACT_WAVE, ACT_DIZZY, ACT_HUGBURST,
  ACT_EAT, ACT_FULL, ACT_LAND, ACT_YAWN, ACT_DANCE, ACT_LOOK, ACT_STRETCH,
  ACT_LONELY, ACT_LOVE, ACT_BUMP, ACT_WAKE
};

// โหมดการสัมผัสตัวน้อง
enum TMode { TM_NONE, TM_STROKE, TM_HOLD, TM_DRAG, TM_HUG };

struct Pose {
  int dy = 0;               // เลื่อนทั้งตัวขึ้นลง (px ที่ขนาดช่อง 8)
  int dx = 0;               // เลื่อนซ้ายขวา (สั่น/หัวเราะ)
  int sq = 0;               // ยุบตัว (px) ตอนกอด/ตกพื้น
  Eyes eyes = EYE_OPEN;
  int eyeDX = 0;            // ตามองซ้าย/ขวา (ช่อง)
  int eyeOX = 0, eyeOY = 0; // ตามองตามนิ้ว (px)
  Mouth mouth = MOUTH_NONE;
  bool blush = false;       // แก้มแดง
  int armL = 0, armR = 0;   // ยกแขน (ช่อง)
  int legA = 2, legB = 2;   // ความสูงขาคู่ A (3,10) และ B (5,12)
  bool sit = false;
  uint16_t body = 0xD40B, line = 0xAB07;
};
