#include "Board.h"

#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <Wire.h>

namespace {
constexpr int LcdCs = 14;
constexpr int Backlight = 23;
constexpr int TouchReset = 20;
constexpr uint8_t TouchAddress = 0x63;

Arduino_HWSPI bus(15, LcdCs, 1, 2, 3, &SPI);
Arduino_ST7789 lcd(&bus, 22, 0, false, ScreenWidth, ScreenHeight, 34, 0, 34, 0);
alignas(4) uint16_t pixels[ScreenHeight * 24];
lv_display_t *display = nullptr;
bool displayRefreshSuspended = false;
bool landscapeMode = false;
// Panel register sequence from the Waveshare 01_gfx_helloworld board example.

void lcd_reg_init(void) {
  static const uint8_t init_operations[] = {
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x11,  // 2: Out of sleep mode, no args, w/delay
    END_WRITE,
    DELAY, 120,

    BEGIN_WRITE,
    WRITE_C8_D16, 0xDF, 0x98, 0x53,
    WRITE_C8_D8, 0xB2, 0x23,

    WRITE_COMMAND_8, 0xB7,
    WRITE_BYTES, 4,
    0x00, 0x47, 0x00, 0x6F,

    WRITE_COMMAND_8, 0xBB,
    WRITE_BYTES, 6,
    0x1C, 0x1A, 0x55, 0x73, 0x63, 0xF0,

    WRITE_C8_D16, 0xC0, 0x44, 0xA4,
    WRITE_C8_D8, 0xC1, 0x16,

    WRITE_COMMAND_8, 0xC3,
    WRITE_BYTES, 8,
    0x7D, 0x07, 0x14, 0x06, 0xCF, 0x71, 0x72, 0x77,

    WRITE_COMMAND_8, 0xC4,
    WRITE_BYTES, 12,
    0x00, 0x00, 0xA0, 0x79, 0x0B, 0x0A, 0x16, 0x79, 0x0B, 0x0A, 0x16, 0x82,

    WRITE_COMMAND_8, 0xC8,
    WRITE_BYTES, 32,
    0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00, 0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,

    WRITE_COMMAND_8, 0xD0,
    WRITE_BYTES, 5,
    0x04, 0x06, 0x6B, 0x0F, 0x00,

    WRITE_C8_D16, 0xD7, 0x00, 0x30,
    WRITE_C8_D8, 0xE6, 0x14,
    WRITE_C8_D8, 0xDE, 0x01,

    WRITE_COMMAND_8, 0xB7,
    WRITE_BYTES, 5,
    0x03, 0x13, 0xEF, 0x35, 0x35,

    WRITE_COMMAND_8, 0xC1,
    WRITE_BYTES, 3,
    0x14, 0x15, 0xC0,

    WRITE_C8_D16, 0xC2, 0x06, 0x3A,
    WRITE_C8_D16, 0xC4, 0x72, 0x12,
    WRITE_C8_D8, 0xBE, 0x00,
    WRITE_C8_D8, 0xDE, 0x02,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x00, 0x02, 0x00,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x01, 0x02, 0x00,

    WRITE_C8_D8, 0xDE, 0x00,
    WRITE_C8_D8, 0x35, 0x00,
    WRITE_C8_D8, 0x3A, 0x05,

    WRITE_COMMAND_8, 0x2A,
    WRITE_BYTES, 4,
    0x00, 0x22, 0x00, 0xCD,

    WRITE_COMMAND_8, 0x2B,
    WRITE_BYTES, 4,
    0x00, 0x00, 0x01, 0x3F,

    WRITE_C8_D8, 0xDE, 0x02,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x00, 0x02, 0x00,

    WRITE_C8_D8, 0xDE, 0x00,
    WRITE_C8_D8, 0x36, 0x00,
    WRITE_COMMAND_8, 0x21,
    END_WRITE,

    DELAY, 10,

    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x29,  // 5: Main screen turn on, no args, w/delay
    END_WRITE
  };
  bus.batchOperation(init_operations, sizeof(init_operations));
}

void flushDisplay(lv_display_t *display, const lv_area_t *area, uint8_t *buffer) {
  if (!displayRefreshSuspended) {
    lcd.draw16bitRGBBitmap(area->x1, area->y1,
                          reinterpret_cast<uint16_t *>(buffer),
                          lv_area_get_width(area), lv_area_get_height(area));
  }
  lv_display_flush_ready(display);
}

uint32_t ticks() { return millis(); }
}

void beginBoardBus() {
  pinMode(LcdCs, OUTPUT);
  digitalWrite(LcdCs, HIGH);
  pinMode(SdCs, OUTPUT);
  digitalWrite(SdCs, HIGH);
  SPI.begin(1, 3, 2, SdCs);
  Wire.begin(18, 19, 100000);
  Wire.setTimeOut(10);
}

void beginTouch() {
  pinMode(TouchReset, OUTPUT);
  digitalWrite(TouchReset, LOW);
  delay(200);
  digitalWrite(TouchReset, HIGH);
  delay(300);
}

bool readTouch(lv_point_t &point) {
  // AXS5106L register 1 holds the current contact count and coordinates.
  Wire.beginTransmission(TouchAddress);
  Wire.write(0x01);
  if (Wire.endTransmission() != 0 ||
      Wire.requestFrom(TouchAddress, uint8_t(14)) != 14) return false;

  uint8_t frame[14];
  Wire.readBytes(frame, sizeof(frame));
  if ((frame[1] & 0x0f) == 0 || (frame[2] >> 6) == 1) return false;
  const int x = ((frame[2] & 0x0f) << 8) | frame[3];
  const int y = ((frame[4] & 0x0f) << 8) | frame[5];
  if (x >= ScreenWidth || y >= ScreenHeight) return false;
  // Waveshare's rotation-1 touch mapping is (raw Y, raw X).
  point.x = landscapeMode ? y : ScreenWidth - 1 - x;
  point.y = landscapeMode ? x : y;
  return true;
}

bool beginDisplay(lv_indev_read_cb_t touchCallback) {
  if (!lcd.begin(40000000)) return false;
  lcd_reg_init();
  lcd.setRotation(0);
  lcd.fillScreen(0);
  ledcAttach(Backlight, 5000, 8);
  lv_init();
  lv_tick_set_cb(ticks);
  display = lv_display_create(ScreenWidth, ScreenHeight);
  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(display, pixels, nullptr, sizeof(pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(display, flushDisplay);
  lv_indev_t *touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, touchCallback);
  lv_indev_set_display(touch, display);
  return true;
}

void setBacklight(unsigned percent) {
  ledcWrite(Backlight, (255 * percent + 50) / 100);
}

void suspendDisplayRefresh(bool suspended) {
  displayRefreshSuspended = suspended;
  if (!display) return;
  lv_timer_t *timer = lv_display_get_refr_timer(display);
  if (suspended) {
    if (timer) lv_timer_pause(timer);
  } else {
    if (timer) lv_timer_resume(timer);
    lv_obj_invalidate(lv_display_get_screen_active(display));
  }
}

void setDisplayLandscape(bool landscape) {
  if (!display || landscapeMode == landscape) return;
  landscapeMode = landscape;
  lcd.setRotation(landscape ? 1 : 0);
  lcd.fillScreen(0);
  lv_display_set_resolution(display, lcd.width(), lcd.height());
}
