#include "Board.h"
#include "Services.h"

#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

namespace {
constexpr uint32_t DimAfterMs = 15000;
constexpr uint32_t SampleEveryMs = 5000;
constexpr int MinimumBrightness = 10;
const char *const PageTitles[] = {"Temperature", "Humidity", "Date & time", "Settings"};
enum Page { Temperature, Humidity, Clock, Settings, PageCount };

Preferences preferences;
bool preferencesReady = false;
bool displayReady = false;
bool autoDim = true;
bool dimmed = false;
bool wakeTouch = false;
bool savePending = false;
int brightness = 75;
uint32_t lastTouch = 0;
uint32_t lastSample = 0;
uint32_t lastRefresh = 0;
uint32_t changedAt = 0;
Page currentPage = Temperature;
bool nextRequested = false;
lv_obj_t *wifiLabel = nullptr;
lv_obj_t *valueLabel = nullptr;
lv_obj_t *detailLabel = nullptr;
lv_obj_t *brightnessLabel = nullptr;

void setLabel(lv_obj_t *label, const char *text) {
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

lv_obj_t *makeLabel(lv_obj_t *parent, const char *text, int y, uint32_t color) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_width(label, 152);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  lv_label_set_text(label, text);
  return label;
}

void refreshPage() {
  const IPAddress ip = WiFi.localIP();
  const bool online = WiFi.status() == WL_CONNECTED && ip != IPAddress();
  if (online) {
    const String indicator = String(LV_SYMBOL_WIFI " ") + ip.toString();
    setLabel(wifiLabel, indicator.c_str());
  } else {
    setLabel(wifiLabel, networkStatus);
  }
  lv_obj_set_style_text_color(wifiLabel, lv_color_hex(online ? 0x67e8ad : 0xfcc779), 0);

  char text[32];
  switch (currentPage) {
    case Temperature:
    case Humidity:
      if (reading.valid) {
        snprintf(text, sizeof(text), "%.1f",
                 currentPage == Temperature ? reading.temperature : reading.humidity);
        setLabel(valueLabel, text);
        setLabel(detailLabel, currentPage == Temperature ? "Degrees Celsius" : "Relative humidity (%)");
      } else {
        setLabel(valueLabel, "--");
        setLabel(detailLabel, "Sensor unavailable");
      }
      break;
    case Clock: {
      const time_t now = time(nullptr);
      struct tm local;
      if (now >= 1704067200 && localtime_r(&now, &local)) {
        strftime(text, sizeof(text), "%H:%M:%S", &local);
        setLabel(valueLabel, text);
        strftime(text, sizeof(text), "%Y-%m-%d", &local);
        setLabel(detailLabel, text);
      } else {
        setLabel(valueLabel, "--:--:--");
        setLabel(detailLabel, "Waiting for NTP");
      }
      break;
    }
    case Settings:
      snprintf(text, sizeof(text), "Brightness %d%%", brightness);
      setLabel(brightnessLabel, text);
      break;
    default:
      break;
  }
}

void advancePage(lv_event_t *) { nextRequested = true; }

void touchRead(lv_indev_t *, lv_indev_data_t *data) {
  lv_point_t point;
  const bool pressed = readTouch(point);
  if (!pressed) wakeTouch = false;
  if (pressed) {
    lastTouch = millis();
    if (dimmed) {
      dimmed = false;
      setBacklight(brightness);
      wakeTouch = true;
    }
  }
  if (pressed && !wakeTouch) {
    data->point = point;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

void settingsChanged(lv_event_t *event) {
  lv_obj_t *control = lv_event_get_target_obj(event);
  if (lv_obj_check_type(control, &lv_switch_class)) {
    autoDim = lv_obj_has_state(control, LV_STATE_CHECKED);
  } else {
    brightness = lv_slider_get_value(control);
    setBacklight(brightness);
  }
  changedAt = millis();
  savePending = preferencesReady;
  refreshPage();
}

void buildPage() {
  lv_obj_t *screen = lv_screen_active();
  lv_obj_clean(screen);
  lv_obj_remove_event_cb(screen, advancePage);
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x101b2b), 0);
  lv_obj_set_style_pad_all(screen, 0, 0);
  lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

  wifiLabel = makeLabel(screen, "", 15, 0x67e8ad);
  makeLabel(screen, deviceName.c_str(), 42, 0xafbfd2);
  makeLabel(screen, PageTitles[currentPage], 83, 0xffffff);

  lv_obj_t *next = lv_button_create(screen);
  lv_obj_set_size(next, 136, 42);
  lv_obj_align(next, LV_ALIGN_BOTTOM_MID, 0, -15);
  lv_obj_add_event_cb(next, advancePage, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *nextLabel = lv_label_create(next);
  lv_label_set_text(nextLabel, "Next screen");
  lv_obj_center(nextLabel);

  if (currentPage != Settings) {
    lv_obj_add_event_cb(screen, advancePage, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_flag(screen, LV_OBJ_FLAG_CLICKABLE);
    valueLabel = makeLabel(screen, "", 132, 0x91c8ff);
#if LV_FONT_MONTSERRAT_28
    lv_obj_set_style_text_font(valueLabel, &lv_font_montserrat_28, 0);
#else
    lv_obj_set_style_transform_pivot_x(valueLabel, 76, 0);
    lv_obj_set_style_transform_pivot_y(valueLabel, 0, 0);
    lv_obj_set_style_transform_scale(valueLabel, 448, 0);
#endif
    detailLabel = makeLabel(screen, "", 185, 0xafbfd2);
  } else {
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_CLICKABLE);
    makeLabel(screen, "Dim after 15 seconds", 115, 0xafbfd2);
    lv_obj_t *toggle = lv_switch_create(screen);
    lv_obj_align(toggle, LV_ALIGN_TOP_MID, 0, 141);
    if (autoDim) lv_obj_add_state(toggle, LV_STATE_CHECKED);
    lv_obj_add_event_cb(toggle, settingsChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    brightnessLabel = makeLabel(screen, "", 193, 0xafbfd2);
    lv_obj_t *slider = lv_slider_create(screen);
    lv_obj_set_size(slider, 120, 12);
    lv_obj_align(slider, LV_ALIGN_TOP_MID, 0, 223);
    lv_slider_set_range(slider, MinimumBrightness, 100);
    lv_slider_set_value(slider, brightness, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, settingsChanged, LV_EVENT_VALUE_CHANGED, nullptr);
  }
  refreshPage();
}
}

void setup() {
  Serial.begin(115200);
  beginBoardBus();
  loadNetworkSettings();
  beginTouch();
  preferencesReady = preferences.begin("display", false);
  if (preferencesReady) {
    brightness = constrain(int(preferences.getUChar("brightness", 75)), MinimumBrightness, 100);
    autoDim = preferences.getBool("auto-dim", true);
  }
  displayReady = beginDisplay(touchRead);
  if (displayReady) {
    buildPage();
    setBacklight(brightness);
  } else {
    Serial.println("LCD initialization failed");
  }
  beginServices();
  sampleSensor();
  lastSample = lastTouch = millis();
}

void loop() {
  if (displayReady) {
    lv_timer_handler();
    if (nextRequested) {
      nextRequested = false;
      currentPage = static_cast<Page>((currentPage + 1) % PageCount);
      buildPage();
    }
  }
  const uint32_t now = millis();
  if (displayReady && autoDim && !dimmed && now - lastTouch >= DimAfterMs) {
    dimmed = true;
    setBacklight(max(1, brightness / 5));
  }
  if (savePending && now - changedAt >= 1000 && now - lastTouch >= 250) {
    preferences.putUChar("brightness", brightness);
    preferences.putBool("auto-dim", autoDim);
    savePending = false;
  }
  if (now - lastSample >= SampleEveryMs) {
    lastSample = now;
    sampleSensor();
  }
  serviceConnections();
  if (displayReady && now - lastRefresh >= 250) {
    lastRefresh = now;
    refreshPage();
  }
  delay(5);
}
