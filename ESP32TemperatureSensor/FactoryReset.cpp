#include "FactoryReset.h"
#include "Board.h"

#include <Preferences.h>
#include <esp_partition.h>
#include <nvs_flash.h>

namespace {
// GPIO9 is sampled by the ROM before firmware runs. Read it only after boot.
constexpr int BootButton = 9;
constexpr uint32_t StartWindowMs = 3000;
constexpr uint32_t HoldMs = 5000;
constexpr uint32_t ReleaseWindowMs = 15000;
constexpr uint32_t ReleaseDebounceMs = 60;

void show(lv_obj_t *label, const char *message) {
  if (label) {
    lv_label_set_text(label, message);
    lv_refr_now(nullptr);
  }
}

bool eraseDataPartition(esp_partition_subtype_t subtype) {
  const esp_partition_t *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, subtype, nullptr);
  if (!partition) return true;
  const esp_err_t result = esp_partition_erase_range(partition, 0, partition->size);
  if (result != ESP_OK) Serial.printf("Factory reset: %s erase failed (%s)\n", partition->label, esp_err_to_name(result));
  return result == ESP_OK;
}

bool eraseOnboardData() {
  // This runs before opening Preferences, importing SD profiles, or starting the radios.
  const esp_err_t result = nvs_flash_erase();
  if (result != ESP_OK) Serial.printf("Factory reset: NVS erase failed (%s)\n", esp_err_to_name(result));
  const bool filesystem = eraseDataPartition(ESP_PARTITION_SUBTYPE_DATA_SPIFFS);
  const bool crashDump = eraseDataPartition(ESP_PARTITION_SUBTYPE_DATA_COREDUMP);
  return result == ESP_OK && filesystem && crashDump;
}

bool consumeResetRequest() {
  Preferences storage;
  return storage.begin("factory-reset", false) && storage.getBool("pending", false) &&
         storage.remove("pending");
}

void resetAndRestart(lv_obj_t *label) {
  show(label, "Erasing onboard data");
  const bool erased = eraseOnboardData();
  Serial.println(erased ? "Factory reset complete" : "Factory reset incomplete");
  show(label, erased ? "Reset complete\nRestarting" : "Erase incomplete\nSee USB serial");
  delay(2000);
  ESP.restart();
}
}

bool requestFactoryReset() {
  Preferences storage;
  return storage.begin("factory-reset", false) && storage.putBool("pending", true) != 0;
}

void checkFactoryReset(bool displayReady) {
  pinMode(BootButton, INPUT_PULLUP);
  lv_obj_t *label = nullptr;
  if (displayReady) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101b2b), 0);
    label = lv_label_create(screen);
    lv_obj_set_width(label, ScreenWidth - 16);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), 0);
    lv_obj_center(label);
    setBacklight(35);
  }
  if (consumeResetRequest()) {
    resetAndRestart(label);
    return;
  }
  show(label, "Starting sensor\n\nHold BOOT to reset");
  const uint32_t started = millis();
  while (digitalRead(BootButton) == HIGH) {
    if (millis() - started >= StartWindowMs) return;
    delay(10);
  }

  show(label, "Keep holding BOOT\nfor 5 seconds\n\nRelease early to cancel");
  const uint32_t pressedAt = millis();
  while (millis() - pressedAt < HoldMs) {
    if (digitalRead(BootButton) == HIGH) return;
    delay(10);
  }

  show(label, "Release BOOT\nto erase onboard data");
  const uint32_t waitingAt = millis();
  uint32_t lastLow = waitingAt;
  while (millis() - waitingAt < ReleaseWindowMs) {
    const uint32_t now = millis();
    if (digitalRead(BootButton) == LOW) lastLow = now;
    else if (now - lastLow >= ReleaseDebounceMs) {
      resetAndRestart(label);
      return;
    }
    delay(10);
  }
}
