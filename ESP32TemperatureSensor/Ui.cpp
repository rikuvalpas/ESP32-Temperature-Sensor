#include "Ui.h"
#include "TimeZones.h"

#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>

namespace {
constexpr uint32_t Background = 0x101b2b;
constexpr uint32_t Muted = 0xafbfd2;
constexpr uint32_t Accent = 0x91c8ff;
constexpr uint32_t Foreground = 0xffffff;
constexpr uint32_t Connected = 0x67e8ad;
constexpr uint32_t Offline = 0xfcc779;
constexpr const char *Titles[] = {"Temperature", "Humidity", "Date & time", "System settings 1/2",
                                  "Screen Settings", "BLE Broadcast", "Network Monitoring", "Data logging",
                                  "Cloud Upload", "Bluetooth Setup", "Factory reset",
                                  "System settings 2/2", "Timezone Settings"};

lv_obj_t *indicator;
lv_obj_t *value;
lv_obj_t *detail;
lv_obj_t *brightnessLabel;
lv_obj_t *networkLabel;
lv_obj_t *telemetryLabel;
lv_obj_t *bluetoothLabel;
lv_obj_t *resetLabel;
lv_obj_t *timezoneLabel;
lv_obj_t *logIntervalLabel;
lv_obj_t *logStatusLabel;
UiAction dispatch;

void setLabel(lv_obj_t *label, const char *text) {
  if (label && std::strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

lv_obj_t *label(lv_obj_t *parent, const char *text, int x, int y, int width,
                uint32_t color, bool centered = false) {
  lv_obj_t *obj = lv_label_create(parent);
  lv_obj_set_width(obj, width);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
  if (centered) lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(obj, text);
  return obj;
}

void navigate(lv_event_t *event) {
  dispatch(Action::Navigate, static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))));
}

void change(lv_event_t *event) {
  const auto action = static_cast<Action>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  lv_obj_t *obj = lv_event_get_target_obj(event);
  const int val = action == Action::Brightness || action == Action::LogInterval ? lv_slider_get_value(obj) :
                  lv_obj_has_state(obj, LV_STATE_CHECKED);
  dispatch(action, val);
}

lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int x, int y, int w, int h) {
  lv_obj_t *obj = lv_button_create(parent);
  lv_obj_set_size(obj, w, h);
  lv_obj_set_pos(obj, x, y);
  lv_obj_t *caption = lv_label_create(obj);
  lv_label_set_text(caption, text);
  lv_obj_center(caption);
  return obj;
}

void button(lv_obj_t *parent, const char *text, Page destination, int x, int y, int w, int h = 36) {
  lv_obj_add_event_cb(makeButton(parent, text, x, y, w, h), navigate, LV_EVENT_CLICKED,
                      reinterpret_cast<void *>(static_cast<intptr_t>(destination)));
}

void actionButton(lv_obj_t *parent, const char *text, Action action, int x, int y, int w) {
  lv_obj_add_event_cb(makeButton(parent, text, x, y, w, 36), [](lv_event_t *event) {
    dispatch(static_cast<Action>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))), 0);
  }, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(action)));
}

void toggle(lv_obj_t *parent, int x, int y, bool on, Action action) {
  lv_obj_t *obj = lv_switch_create(parent);
  lv_obj_set_size(obj, 44, 24);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_style_bg_color(obj, lv_color_hex(0x42546a), LV_PART_MAIN);
  lv_obj_set_style_bg_color(obj, lv_color_hex(0x178be5), LV_PART_INDICATOR | LV_STATE_CHECKED);
  if (on) lv_obj_add_state(obj, LV_STATE_CHECKED);
  lv_obj_add_event_cb(obj, change, LV_EVENT_VALUE_CHANGED,
                      reinterpret_cast<void *>(static_cast<intptr_t>(action)));
}

lv_obj_t *monitor(lv_obj_t *root, int width, int height, int top = 51) {
  lv_obj_t *panel = lv_obj_create(root);
  lv_obj_set_pos(panel, 10, top);
  lv_obj_set_size(panel, width - 20, height - top - 52);
  lv_obj_set_style_bg_color(panel, lv_color_hex(0x1b2c42), 0);
  lv_obj_set_style_border_width(panel, 0, 0);
  lv_obj_set_style_pad_all(panel, 7, 0);
  lv_obj_set_scroll_dir(panel, LV_DIR_VER);
  return label(panel, "", 0, 0, width - 36, Foreground);
}
}

void buildUi(Page page, const UiState &state, UiAction action) {
  dispatch = action;
  lv_obj_t *root = lv_screen_active();
  lv_obj_remove_event_cb(root, navigate);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clean(root);
  lv_obj_set_style_bg_color(root, lv_color_hex(Background), 0);
  lv_obj_set_style_pad_all(root, 0, 0);

  const int width = lv_display_get_horizontal_resolution(nullptr);
  const int height = lv_display_get_vertical_resolution(nullptr);
  const bool wide = width > height;
  const bool measurement = page <= Page::Clock;
  const int footer = height - 43;
  indicator = label(root, "", 8, 7, width - 16, Offline, true);
  value = detail = brightnessLabel = networkLabel = nullptr;
  telemetryLabel = nullptr;
  bluetoothLabel = nullptr;
  resetLabel = nullptr;
  timezoneLabel = nullptr;
  logIntervalLabel = logStatusLabel = nullptr;
  label(root, Titles[static_cast<int>(page)], 8, 30, width - 16, Foreground, true);

  if (measurement) {
    const Page next = static_cast<Page>(static_cast<int>(page) + 1);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root, navigate, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(next)));
    if (!wide) label(root, state.device, 8, 67, width - 16, Muted, true);
    const bool sensorReading = page != Page::Clock;
    value = label(root, "", 8, wide ? 51 : 118, width - 16, Accent, true);
#if LV_FONT_MONTSERRAT_28
    lv_obj_set_style_text_font(value, &lv_font_montserrat_28, 0);
#endif
#if LV_FONT_MONTSERRAT_44
    if (sensorReading) lv_obj_set_style_text_font(value, &lv_font_montserrat_44, 0);
#endif
    const int detailY = sensorReading ? (wide ? 104 : 177) : (wide ? 88 : 165);
    detail = label(root, "", 8, detailY, width - 16, Muted, true);
    button(root, "Next screen", next, (width - 142) / 2, footer, 142);
  } else if (page == Page::System || page == Page::System2) {
    const Page first[] = {Page::Screen, Page::Timezone, Page::Logging, Page::Ble};
    const Page second[] = {Page::Telemetry, Page::Network, Page::BluetoothSetup, Page::Reset};
    const Page *destinations = page == Page::System ? first : second;
    for (int i = 0; i < 4; ++i) {
      const int w = wide ? 144 : width - 24;
      const int x = wide ? 10 + (i % 2) * 156 : (width - w) / 2;
      const int y = wide ? 51 + (i / 2) * 36 : 59 + i * 49;
      const char *caption = destinations[i] == Page::Reset ? "Reset" : Titles[static_cast<int>(destinations[i])];
      button(root, caption, destinations[i], x, y, w, wide ? 30 : 38);
    }
    button(root, "Next Screen", page == Page::System ? Page::System2 : Page::Temperature,
           (width - 142) / 2, footer, 142);
  } else if (page == Page::Timezone) {
    lv_obj_t *picker = lv_dropdown_create(root);
    std::string options;
    for (const auto &zone : TimeZones) {
      if (!options.empty()) options += '\n';
      options += zone.label;
    }
    lv_dropdown_set_options(picker, options.c_str());
    lv_dropdown_set_selected(picker, state.timezone);
    lv_obj_set_size(picker, wide ? 164 : 156, 34);
    lv_obj_set_pos(picker, wide ? 10 : 8, wide ? 51 : 84);
    lv_obj_set_style_max_height(lv_dropdown_get_list(picker), wide ? 79 : 177, 0);
    lv_obj_add_event_cb(picker, [](lv_event_t *event) {
      dispatch(Action::Timezone, lv_dropdown_get_selected(lv_event_get_target_obj(event)));
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    timezoneLabel = label(root, "", 8, wide ? 91 : 129, wide ? 168 : width - 16, Muted, true);
    label(root, "Sync time at startup", wide ? 182 : 12, wide ? 52 : 176,
          wide ? 128 : width - 24, Foreground, wide);
    toggle(root, wide ? 224 : 64, wide ? 89 : 203, state.syncAtBoot, Action::StartupSync);
    button(root, "Back", Page::System, (width - 142) / 2, footer, 142);
  } else if (page == Page::BluetoothSetup) {
    bluetoothLabel = label(root, "", 8, wide ? 49 : 104, width - 16, Foreground, true);
    if (state.provisioning) {
      actionButton(root, "Cancel", Action::CancelBluetooth, (width - 142) / 2, footer, 142);
    } else {
      actionButton(root, "Start setup", Action::StartBluetooth, (width - 142) / 2, footer - 38, 142);
      button(root, "Back", Page::System2, (width - 142) / 2, footer, 142);
    }
  } else if (page == Page::Reset) {
    resetLabel = label(root, "", 8, wide ? 50 : 86, width - 16, Offline, true);
    const int gap = wide ? 14 : 3;
    const int eraseWidth = wide ? 138 : 106;
    const int cancelWidth = wide ? 88 : 57;
    const int x = (width - eraseWidth - cancelWidth - gap) / 2;
    actionButton(root, "Erase flash", Action::FactoryReset, x, footer, eraseWidth);
    button(root, "Cancel", Page::System2, x + eraseWidth + gap, footer, cancelWidth);
  } else {
    const Page parent = page == Page::Network || page == Page::Telemetry ? Page::System2 : Page::System;
    button(root, "Back", parent, (width - 142) / 2, footer, 142);
    if (page == Page::Screen) {
      label(root, "Auto dim", 12, wide ? 56 : 75, 100, Foreground);
      toggle(root, wide ? 99 : 113, wide ? 52 : 71, state.dim, Action::Dim);
      label(root, "Landscape", wide ? 166 : 12, wide ? 56 : 131, 104, Foreground);
      toggle(root, wide ? 265 : 113, wide ? 52 : 127, state.landscape, Action::Landscape);
      brightnessLabel = label(root, "", 12, wide ? 80 : 185, width - 24, Muted, true);
      lv_obj_t *slider = lv_slider_create(root);
      lv_obj_set_size(slider, width - 52, 12);
      lv_obj_set_pos(slider, 26, wide ? 105 : 220);
      lv_slider_set_range(slider, 10, 100);
      lv_slider_set_value(slider, state.brightness, LV_ANIM_OFF);
      lv_obj_add_event_cb(slider, change, LV_EVENT_VALUE_CHANGED,
                          reinterpret_cast<void *>(static_cast<intptr_t>(Action::Brightness)));
    } else if (page == Page::Ble) {
      label(root, wide ? "Broadcast readings" : "Broadcast", 12, wide ? 63 : 87, 175, Foreground);
      toggle(root, wide ? 252 : 113, wide ? 59 : 83, state.ble, Action::Ble);
      label(root, state.blePaused ? "Paused after crash" : "BTHome v2",
            12, wide ? 94 : 140, width - 24, Muted, true);
    } else if (page == Page::Network) {
      label(root, "Wi-Fi", 12, 55, 84, Foreground);
      toggle(root, width - 58, 50, state.wifi, Action::Wifi);
      networkLabel = monitor(root, width, height, 79);
    } else if (page == Page::Telemetry) {
      telemetryLabel = monitor(root, width, height);
    } else {
      label(root, "Log to microSD", 12, wide ? 56 : 75, 132, Foreground);
      toggle(root, wide ? 132 : 116, wide ? 52 : 98, state.logging, Action::Logging);
      logStatusLabel = label(root, "", wide ? 179 : 12, wide ? 51 : 132,
                             wide ? 129 : width - 24, Muted, !wide);
      logIntervalLabel = label(root, "", 12, wide ? 84 : 177, width - 24, Foreground, true);
      lv_obj_t *slider = lv_slider_create(root);
      lv_obj_set_size(slider, width - 52, 12);
      lv_obj_set_pos(slider, 26, wide ? 106 : 212);
      lv_slider_set_range(slider, MinimumLogMinutes, MaximumLogMinutes);
      lv_slider_set_value(slider, state.logMinutes, LV_ANIM_OFF);
      lv_obj_add_event_cb(slider, change, LV_EVENT_VALUE_CHANGED,
                          reinterpret_cast<void *>(static_cast<intptr_t>(Action::LogInterval)));
    }
  }
  refreshUi(state);
}

void refreshUi(const UiState &state) {
  const uint32_t color = state.online ? Connected : Offline;
  if (std::strcmp(lv_label_get_text(indicator), state.indicator) != 0 ||
      lv_color_to_u32(lv_obj_get_style_text_color(indicator, LV_PART_MAIN)) != lv_color_to_u32(lv_color_hex(color))) {
    setLabel(indicator, state.indicator);
    lv_obj_set_style_text_color(indicator, lv_color_hex(color), 0);
  }
  setLabel(value, state.value);
  setLabel(detail, state.detail);
  setLabel(networkLabel, state.network);
  setLabel(telemetryLabel, state.telemetry);
  setLabel(bluetoothLabel, state.bluetoothSetup);
  setLabel(resetLabel, state.resetStatus);
  setLabel(timezoneLabel, state.timezoneStatus);
  setLabel(logStatusLabel, state.logStatus);
  char text[25];
  std::snprintf(text, sizeof(text), "Brightness %d%%", state.brightness);
  setLabel(brightnessLabel, text);
  std::snprintf(text, sizeof(text), "Interval %d min", state.logMinutes);
  setLabel(logIntervalLabel, text);
}
