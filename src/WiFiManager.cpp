#include "WiFiManager.h"
#include "ConfigManager.h"
#include <WiFi.h>

WiFiManager wifiManager;

static const int WIFI_CONNECT_RETRY_INTERVAL_MS = 500;
static const int WIFI_CONNECT_MAX_ATTEMPTS = 40;  // 40 * 500ms = 20s

#define AP_SSID "ESP32-PLC-SETUP"
#define AP_PASS "12345678"

// AP mode: SoftAP only (no HTTP server). All provisioning is done via the
// UART command console - see UartConfig.cpp. Returns immediately so the
// main scheduler (and uartConfigPoll in loop()) keeps running.
void WiFiManager::startAPMode() {
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress ip = WiFi.softAPIP();
  Serial.printf("[NET] AP up: SSID=%s IP=%s\n", AP_SSID, ip.toString().c_str());
  Serial.println("[NET] Configure via UART:");
  Serial.println("[NET]   ba+wificfg=ssid,<name>");
  Serial.println("[NET]   ba+wificfg=pass,<password>");
  Serial.println("[NET]   ba+mqttcfg=server,<host>");
  Serial.println("[NET]   ba+mqttcfg=port,<n>");
  Serial.println("[NET]   ba+mqttcfg=id,<id>      ba+mqttcfg=pass,<pw>");
  Serial.println("[NET]   ba+mqttcfg=mode,<M|P|E> ba+mqttcfg=devno,<0-999>");
  Serial.println("[NET]   ba+netsave   ba+netinfo   ba+reboot");
}

bool WiFiManager::connectToWiFi() {
  const WiFiConfig& c = configManager.getConfig();
  Serial.printf("[NET] WiFi connect SSID='%s'\n", c.ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(c.ssid, c.password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < WIFI_CONNECT_MAX_ATTEMPTS) {
    delay(WIFI_CONNECT_RETRY_INTERVAL_MS);
    Serial.print('.');
    attempts++;
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("\n[NET-FAIL] WiFi connect timeout after %d ms\n",
                  WIFI_CONNECT_MAX_ATTEMPTS * WIFI_CONNECT_RETRY_INTERVAL_MS);
    return false;
  }
  Serial.printf("\n[NET] WiFi OK  IP=%s\n", WiFi.localIP().toString().c_str());
  return true;
}
