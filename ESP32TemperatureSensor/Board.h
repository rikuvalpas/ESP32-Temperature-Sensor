#pragma once

#include <Arduino.h>
#include <lvgl.h>

constexpr int ScreenWidth = 172;
constexpr int ScreenHeight = 320;
constexpr int SdCs = 4;

void beginBoardBus();
void beginTouch();
bool beginDisplay(lv_indev_read_cb_t touchCallback);
bool readTouch(lv_point_t &point);
void setBacklight(unsigned percent);
void suspendDisplayRefresh(bool suspended);
void setDisplayLandscape(bool landscape);
