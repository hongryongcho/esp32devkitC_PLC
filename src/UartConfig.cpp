#include "UartConfig.h"
#include "ConfigManager.h"
#include <Arduino.h>
#include <WiFi.h>

namespace plc {

namespace {

constexpr size_t CFG_LINE_MAX = 160;
char g_buf[CFG_LINE_MAX];
size_t g_len = 0;

// safe strncpy that always null-terminates dst
void copyStr(char* dst, size_t dstSize, const char* src) {
  if (!dst || dstSize == 0) return;
  size_t n = strlen(src);
  if (n >= dstSize) n = dstSize - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

void printInfo() {
  const WiFiConfig& c = configManager.getConfig();
  Serial.println("[CFG] --- current ---");
  Serial.printf ("[CFG] wifi.ssid    = %s\n", c.ssid);
  Serial.printf ("[CFG] wifi.pass    = %s\n", c.password[0] ? "(set)" : "(empty)");
  Serial.printf ("[CFG] mqtt.server  = %s\n", c.mqttServer);
  Serial.printf ("[CFG] mqtt.port    = %d\n", c.mqttPort);
  Serial.printf ("[CFG] mqtt.id      = %s\n", c.mqttId);
  Serial.printf ("[CFG] mqtt.pass    = %s\n", c.mqttPass[0] ? "(set)" : "(empty)");
  Serial.printf ("[CFG] mqtt.client  = %s\n", c.mqttClientId);
  Serial.printf ("[CFG] mqtt.mode    = %c\n", c.mqttlogMode ? c.mqttlogMode : '?');
  Serial.printf ("[CFG] mqtt.devno   = %d\n", c.mqttlogNumber);
  Serial.printf ("[CFG] mqtt.sub     = %s\n", c.mqttSubTopic);
  Serial.printf ("[CFG] mqtt.cmd     = %s\n", c.mqttCMDTopic);
  Serial.printf ("[CFG] mqtt.pub     = %s\n", c.mqttPubTopic);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf ("[CFG] net.sta_ip   = %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.printf ("[CFG] net.ap_ip    = %s\n", WiFi.softAPIP().toString().c_str());
  }
}

void deriveTopics(WiFiConfig& c) {
  char buf[64];
  snprintf(buf, sizeof(buf), "BAGO/%c%d/Log",    c.mqttlogMode, c.mqttlogNumber);
  copyStr(c.mqttSubTopic, sizeof(c.mqttSubTopic), buf);
  snprintf(buf, sizeof(buf), "BAGO/%c%d/Cmd",    c.mqttlogMode, c.mqttlogNumber);
  copyStr(c.mqttCMDTopic, sizeof(c.mqttCMDTopic), buf);
  snprintf(buf, sizeof(buf), "BAGO/%c%d/Status", c.mqttlogMode, c.mqttlogNumber);
  copyStr(c.mqttPubTopic, sizeof(c.mqttPubTopic), buf);
}

// Returns true if command was recognized (even on argument error).
bool handleWifiCfg(const char* key, const char* val) {
  WiFiConfig& c = configManager.getConfig();
  if (strcmp(key, "ssid") == 0) {
    copyStr(c.ssid, sizeof(c.ssid), val);
    Serial.printf("[CFG] wifi.ssid <- %s\n", c.ssid);
    return true;
  }
  if (strcmp(key, "pass") == 0) {
    copyStr(c.password, sizeof(c.password), val);
    Serial.println("[CFG] wifi.pass <- (updated)");
    return true;
  }
  Serial.printf("[CFG] ERR unknown wificfg key: %s\n", key);
  return true;
}

bool handleMqttCfg(const char* key, const char* val) {
  WiFiConfig& c = configManager.getConfig();
  if (strcmp(key, "server") == 0) {
    copyStr(c.mqttServer, sizeof(c.mqttServer), val);
    Serial.printf("[CFG] mqtt.server <- %s\n", c.mqttServer);
    return true;
  }
  if (strcmp(key, "port") == 0) {
    int p = atoi(val);
    if (p > 0 && p < 65536) { c.mqttPort = p; Serial.printf("[CFG] mqtt.port <- %d\n", p); }
    else Serial.printf("[CFG] ERR port out of range: %s\n", val);
    return true;
  }
  if (strcmp(key, "id") == 0) {
    copyStr(c.mqttId, sizeof(c.mqttId), val);
    Serial.printf("[CFG] mqtt.id <- %s\n", c.mqttId);
    return true;
  }
  if (strcmp(key, "pass") == 0) {
    copyStr(c.mqttPass, sizeof(c.mqttPass), val);
    Serial.println("[CFG] mqtt.pass <- (updated)");
    return true;
  }
  if (strcmp(key, "client") == 0) {
    copyStr(c.mqttClientId, sizeof(c.mqttClientId), val);
    Serial.printf("[CFG] mqtt.client <- %s\n", c.mqttClientId);
    return true;
  }
  if (strcmp(key, "mode") == 0) {
    if (val[0] && val[1] == '\0') { c.mqttlogMode = val[0]; Serial.printf("[CFG] mqtt.mode <- %c\n", c.mqttlogMode); }
    else Serial.printf("[CFG] ERR mode must be 1 char: %s\n", val);
    return true;
  }
  if (strcmp(key, "devno") == 0) {
    int n = atoi(val);
    if (n >= 0 && n <= 999) { c.mqttlogNumber = n; Serial.printf("[CFG] mqtt.devno <- %d\n", n); }
    else Serial.printf("[CFG] ERR devno out of range: %s\n", val);
    return true;
  }
  Serial.printf("[CFG] ERR unknown mqttcfg key: %s\n", key);
  return true;
}

void process(char* line) {
  // strip leading whitespace
  while (*line == ' ' || *line == '\t') ++line;
  // strip trailing whitespace
  size_t L = strlen(line);
  while (L && (line[L-1] == ' ' || line[L-1] == '\t' || line[L-1] == '\r')) line[--L] = '\0';
  if (L == 0) return;

  // require "ba+" prefix
  if (strncmp(line, "ba+", 3) != 0) {
    Serial.printf("[CFG] ERR expected ba+ prefix: %s\n", line);
    return;
  }
  char* cmd = line + 3;

  // split at '='
  char* eq = strchr(cmd, '=');
  char* args = nullptr;
  if (eq) { *eq = '\0'; args = eq + 1; }

  // dispatch
  if (strcmp(cmd, "netinfo") == 0) { printInfo(); return; }
  if (strcmp(cmd, "netsave") == 0) {
    WiFiConfig& c = configManager.getConfig();
    deriveTopics(c);
    configManager.save();
    Serial.println("[CFG] saved. topics derived. ba+reboot to apply.");
    return;
  }
  if (strcmp(cmd, "reboot") == 0) {
    Serial.println("[CFG] rebooting...");
    delay(100);
    ESP.restart();
    return;
  }
  if (!args) {
    Serial.printf("[CFG] ERR missing '=' in: %s\n", cmd);
    return;
  }

  // args = "key,value" - split at first comma
  char* comma = strchr(args, ',');
  const char* key;
  const char* val;
  if (comma) { *comma = '\0'; key = args; val = comma + 1; }
  else       { key = args;     val = "";   }

  if (strcmp(cmd, "wificfg") == 0) { handleWifiCfg(key, val); return; }
  if (strcmp(cmd, "mqttcfg") == 0) { handleMqttCfg(key, val); return; }
  Serial.printf("[CFG] ERR unknown command: %s\n", cmd);
}

}  // namespace

void uartConfigPoll() {
  while (Serial.available()) {
    int ch = Serial.read();
    if (ch < 0) break;
    if (ch == '\r' || ch == '\n') {
      if (g_len > 0) {
        g_buf[g_len] = '\0';
        process(g_buf);
        g_len = 0;
      }
      continue;
    }
    if (g_len < CFG_LINE_MAX - 1) {
      g_buf[g_len++] = (char)ch;
    } else {
      // overflow - reset
      g_len = 0;
      Serial.println("[CFG] ERR line too long");
    }
  }
}

}  // namespace plc
