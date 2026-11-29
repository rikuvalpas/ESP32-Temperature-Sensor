#pragma once

#include <lvgl.h>

enum class Page { Temperature, Humidity, Clock, System, Screen, Ble, Network };
enum class Action { Navigate, Dim, Brightness, Landscape, Ble };

struct UiState {
  const char *indicator = "";
  const char *device = "";
  const char *value = "";
  const char *detail = "";
  const char *network = "";
  bool online = false;
  bool dim = true;
  bool landscape = false;
  bool ble = true;
  int brightness = 75;
};

using UiAction = void (*)(Action, int);
void buildUi(Page page, const UiState &state, UiAction action);
void refreshUi(const UiState &state);
