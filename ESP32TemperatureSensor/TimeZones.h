#pragma once

struct TimeZonePreset {
  const char *label;
  const char *rule;
};

// Keep the indices stable. The selected index is stored in Preferences.
constexpr TimeZonePreset TimeZones[] = {
    {"Network profile", nullptr},
    {"UTC", "UTC0"},
    {"Athens / Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"Central Europe", "CET-1CEST,M3.5.0/2,M10.5.0/3"},
    {"London", "GMT0BST,M3.5.0/1,M10.5.0/2"},
    {"US Eastern", "EST5EDT,M3.2.0/2,M11.1.0/2"},
    {"US Central", "CST6CDT,M3.2.0/2,M11.1.0/2"},
    {"US Mountain", "MST7MDT,M3.2.0/2,M11.1.0/2"},
    {"US Pacific", "PST8PDT,M3.2.0/2,M11.1.0/2"},
    {"India", "IST-5:30"},
    {"China / Singapore", "CST-8"},
    {"Japan / Korea", "JST-9"},
    {"Sydney", "AEST-10AEDT,M10.1.0/2,M4.1.0/3"},
};
constexpr int TimeZoneCount = sizeof(TimeZones) / sizeof(TimeZones[0]);
