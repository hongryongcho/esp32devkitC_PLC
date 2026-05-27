#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>

class WiFiManager {
public:
  bool connectToWiFi();
  // Bring up AP for diagnostic IP visibility only (no HTTP server).
  // Configuration is done via UART commands (see UartConfig.cpp).
  void startAPMode();
};

extern WiFiManager wifiManager;

#endif
