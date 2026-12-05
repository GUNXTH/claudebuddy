// ทดสอบจอกลม 1.28" GC9A01 (240x240) บน ESP32-C3
// ขาตามบอร์ด ESP32-2424S012 (ESP32-C3 + จอกลม 1.28" ที่พบบ่อย)
// ถ้าจอไม่ติด ให้แก้ค่าขาด้านล่างให้ตรงกับบอร์ด

#include <Arduino_GFX_Library.h>

#define TFT_SCLK 6
#define TFT_MOSI 7
#define TFT_CS   10
#define TFT_DC   2
#define TFT_RST  -1   // ไม่มีขารีเซ็ตแยก
#define TFT_BL   3    // ไฟพื้นหลัง

Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *gfx = new Arduino_GC9A01(bus, TFT_RST, 0 /* rotation */, true /* IPS */);

const int CX = 120, CY = 120;

// สี RGB565
#define BLACK    0x0000
#define WHITE    0xFFFF
#define RED      0xF800
#define GREEN    0x07E0
#define BLUE     0x001F
#define CYAN     0x07FF
#define MAGENTA  0xF81F
#define YELLOW   0xFFE0
#define ORANGE   0xFD20
#define DARKGREY 0x7BEF

void colorBars() {
  const uint16_t colors[] = {RED, GREEN, BLUE, WHITE};
  const char *names[] = {"RED", "GREEN", "BLUE", "WHITE"};
  for (int i = 0; i < 4; i++) {
    gfx->fillScreen(colors[i]);
    gfx->setTextColor(i == 3 ? BLACK : WHITE);
    gfx->setTextSize(3);
    int w = strlen(names[i]) * 18;
    gfx->setCursor(CX - w / 2, CY - 12);
    gfx->print(names[i]);
    Serial.printf("Color: %s\n", names[i]);
    delay(700);
  }
}

void rings() {
  gfx->fillScreen(BLACK);
  const uint16_t c[] = {RED, ORANGE, YELLOW, GREEN, CYAN, BLUE, MAGENTA};
  for (int i = 0; i < 7; i++) {
    gfx->drawCircle(CX, CY, 119 - i * 16, c[i]);
    gfx->drawCircle(CX, CY, 118 - i * 16, c[i]);
    delay(120);
  }
  gfx->setTextColor(WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(CX - 42, CY - 18);
  gfx->print("GC9A01");
  gfx->setCursor(CX - 42, CY + 4);
  gfx->print("240x240");
  delay(1500);
}

void drawClock(int sec) {
  gfx->fillCircle(CX, CY, 100, BLACK);
  for (int i = 0; i < 12; i++) {
    float a = i * PI / 6;
    int x1 = CX + sin(a) * 92, y1 = CY - cos(a) * 92;
    int x2 = CX + sin(a) * 108, y2 = CY - cos(a) * 108;
    gfx->drawLine(x1, y1, x2, y2, WHITE);
  }
  float a = sec * PI / 30;
  gfx->drawLine(CX, CY, CX + sin(a) * 85, CY - cos(a) * 85, RED);
  gfx->fillCircle(CX, CY, 4, RED);
  gfx->setTextColor(CYAN, BLACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - 30, CY + 35);
  gfx->printf("%02d s", sec);
}

void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  if (!gfx->begin()) {
    Serial.println("gfx->begin() failed!");
  }
  Serial.println("Display test start");
  colorBars();
  rings();
  gfx->fillScreen(BLACK);
  gfx->drawCircle(CX, CY, 119, DARKGREY);
}

void loop() {
  static int sec = 0;
  drawClock(sec);
  sec = (sec + 1) % 60;
  delay(1000);
}
