#pragma once

#include <Arduino.h>
#include <IPAddress.h>

enum class WifiAuth { Personal, Peap, Ttls, Tls };

struct NetworkConfig {
  String ssid, password, name, identity, username, domain;
  String timezone = "UTC0";
  String ntp = "time.cloudflare.com";
  String ntpFallback = "time.google.com";
  String caFile, certFile, keyFile;
  String ca, cert, key;
  WifiAuth auth = WifiAuth::Personal;
  int phase2 = 1;
  IPAddress ip, subnet, gateway, dns1, dns2;
};

extern NetworkConfig network;
extern const char *configSource;
extern const char *configNotice;

bool loadNetworkConfig();
bool startNetwork();
bool saveBluetoothNetwork(const String &ssid, const String &password);
