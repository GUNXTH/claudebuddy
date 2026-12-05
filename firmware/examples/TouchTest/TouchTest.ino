// ทดสอบทัชสกรีน CST816 บนจอกลม 1.28" (ESP32-C3, ขาแบบ ESP32-2424S012)
// แตะ/ลากนิ้วบนจอ -> วาดจุดตามนิ้ว, แสดงพิกัดและท่าทาง (gesture)
// กดค้าง = ล้างจอ

#include <Arduino_GFX_Library.h>
#include <Wire.h>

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
Arduino_GFX *gfx = new Arduino_GC9A01(bus, TFT_RST, 0, true);

#define C_BG    0x18C3
#define C_CLAY  0xD40B
#define C_TXT2  0x9CD3
#define C_WHITE 0xFFFF
#define C_GREEN 0x3E4B
#define C_RED   0xF2A8
#define C_YEL   0xFE60

uint8_t chipId = 0;
bool tpFound = false;
int touches = 0;
int lastX = -1, lastY = -1;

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

const char *gestureName(uint8_t g) {
  switch (g) {
    case 0x01: return "SWIPE UP";
    case 0x02: return "SWIPE DOWN";
    case 0x03: return "SWIPE LEFT";
    case 0x04: return "SWIPE RIGHT";
    case 0x05: return "TAP";
    case 0x0B: return "DOUBLE TAP";
    case 0x0C: return "LONG PRESS";
    default:   return "";
  }
}

void textCenter(const char *s, int y, int size, uint16_t color) {
  int w = strlen(s) * 6 * size;
  gfx->fillRect(30, y, 180, 8 * size, C_BG);
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(120 - w / 2, y);
  gfx->print(s);
}

void drawBase() {
  gfx->fillScreen(C_BG);
  gfx->drawCircle(120, 120, 119, C_CLAY);
  textCenter("TOUCH TEST", 22, 2, C_CLAY);
  char buf[32];
  if (tpFound) snprintf(buf, sizeof(buf), "CST816 id 0x%02X OK", chipId);
  else         snprintf(buf, sizeof(buf), "touch chip not found");
  textCenter(buf, 44, 1, tpFound ? C_GREEN : C_RED);
  textCenter("long press = clear", 206, 1, C_TXT2);
}

void scanI2C() {
  Serial.print("I2C scan:");
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", a);
  }
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  gfx->begin();

  // รีเซ็ตชิปทัช
  pinMode(TP_INT, INPUT_PULLUP);
  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);  delay(20);
  digitalWrite(TP_RST, HIGH); delay(100);

  Wire.begin(TP_SDA, TP_SCL, 400000);
  tpWrite(0xFE, 0x01);                    // ปิด auto-sleep ของชิปทัช
  tpFound = tpRead(0xA7, &chipId, 1);
  scanI2C();
  drawBase();
}

void loop() {
  static unsigned long lastInfo = 0;
  static uint8_t lastGesture = 0;

  uint8_t d[6];
  if (tpRead(0x01, d, 6)) {
    if (!tpFound) { tpFound = true; tpRead(0xA7, &chipId, 1); drawBase(); }
    uint8_t gesture = d[0];
    uint8_t fingers = d[1];
    int x = ((d[2] & 0x0F) << 8) | d[3];
    int y = ((d[4] & 0x0F) << 8) | d[5];

    if (fingers > 0 && x < 240 && y < 240) {
      if (lastX < 0) touches++;
      if (lastX >= 0) {
        for (int t = -1; t <= 1; t++) gfx->drawLine(lastX + t, lastY, x + t, y, C_CLAY);
      }
      gfx->fillCircle(x, y, 3, C_YEL);
      lastX = x; lastY = y;

      char buf[32];
      snprintf(buf, sizeof(buf), "x=%3d  y=%3d", x, y);
      textCenter(buf, 180, 1, C_WHITE);
      Serial.printf("TOUCH x=%d y=%d fingers=%d gesture=0x%02X\n", x, y, fingers, gesture);
    } else {
      if (lastX >= 0) Serial.println("RELEASE");
      lastX = -1;
    }

    if (gesture != 0 && gesture != lastGesture) {
      Serial.printf("GESTURE %s (0x%02X)\n", gestureName(gesture), gesture);
      if (gesture == 0x0C) {
        drawBase();
      } else {
        textCenter(gestureName(gesture), 160, 2, C_GREEN);
      }
    }
    lastGesture = gesture;
  }

  if (millis() - lastInfo > 3000) {
    lastInfo = millis();
    Serial.printf("INFO touch_chip=%s id=0x%02X touches=%d\n", tpFound ? "found" : "missing", chipId, touches);
    if (!tpFound) scanI2C();
  }
  delay(15);
}
