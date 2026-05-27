// MQTTService.cpp - PLC mode rewrite
// Replaces the legacy implementation. Topic layout per MQTT_PLC_COMMAND_PROTOCOL.md.
//
//   <base>/seq/state           (pub, retain)
//   <base>/seq/cmd             (sub)
//   <base>/prog/info           (pub, retain)
//   <base>/prog/upload/begin   (sub)
//   <base>/prog/upload/chunk   (sub)
//   <base>/prog/upload/end     (sub)
//   <base>/prog/upload/activate(sub)
//   <base>/pid/<n>/cfg         (sub)
//   <base>/pid/<n>/state       (pub)
//   <base>/autoseq/<n>/cfg     (sub)
//   <base>/autoseq/<n>/state   (pub)
//   <base>/res/<group>/<index> (pub/sub)
//   <base>/sys/state           (pub)

#include "MQTTService.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <mbedtls/base64.h>
#include <string.h>

#include "SequenceEngine.h"
#include "ProgramFile.h"
#include "PidController.h"
#include "AutoSeqController.h"
#include "ResourceIndex.h"
#include "ErrorCode.h"

WiFiClient   wifiClient;
PubSubClient client(wifiClient);
MQTTService  mqttService;

// Base prefix (override at runtime via ConfigManager if desired).
static const char* kBasePrefix = "bopdrv/dev";

// Forward
static void mqttCallback(char* topic, byte* payload, unsigned int length);

bool MQTTService::begin(const char* broker, int port, const char* clientId,
                        const char* username, const char* password)
{
    client.setBufferSize(1024);  // PLC payloads (chunks, cfg) up to 1024B
    client.setServer(broker, port);
    client.setCallback(mqttCallback);
    return connectAndSubscribe(clientId, username, password);
}

bool MQTTService::connectAndSubscribe(const char* clientId, const char* username,
                                      const char* password)
{
    if (WiFi.status() != WL_CONNECTED) return false;
    if (!client.connect(clientId, username, password)) return false;

    char t[96];
    snprintf(t, sizeof(t), "%s/seq/cmd", kBasePrefix);              client.subscribe(t);
    snprintf(t, sizeof(t), "%s/prog/upload/begin", kBasePrefix);    client.subscribe(t);
    snprintf(t, sizeof(t), "%s/prog/upload/chunk", kBasePrefix);    client.subscribe(t);
    snprintf(t, sizeof(t), "%s/prog/upload/end", kBasePrefix);      client.subscribe(t);
    snprintf(t, sizeof(t), "%s/prog/upload/activate", kBasePrefix); client.subscribe(t);
    snprintf(t, sizeof(t), "%s/pid/+/cfg", kBasePrefix);            client.subscribe(t);
    snprintf(t, sizeof(t), "%s/autoseq/+/cfg", kBasePrefix);        client.subscribe(t);
    snprintf(t, sizeof(t), "%s/res/+/+", kBasePrefix);              client.subscribe(t);
    connected = true;
    return true;
}

void MQTTService::reconnect(const char* clientId, const char* username,
                            const char* password)
{
    unsigned long now = millis();
    if (now < nextReconnectAttemptMs) return;
    nextReconnectAttemptMs = now + 1000;
    if (!connectAndSubscribe(clientId, username, password)) {
        connected = false;
    }
}

void MQTTService::loop()
{
    client.loop();
}

void MQTTService::checkSubscribeCommands()
{
    // PubSubClient invokes mqttCallback() from inside loop(); nothing more here.
}

static void publishJson(const char* topic, const JsonDocument& doc, bool retain)
{
    char buf[1024];
    size_t n = serializeJson(doc, buf, sizeof(buf));
    client.publish(topic, (const uint8_t*)buf, n, retain);
}

void MQTTService::publish()
{
    if (!client.connected()) return;
    char topic[96];

    {
        JsonDocument d;
        const auto& s = plc::sequenceEngine.status();
        d["ts"]       = millis();
        d["run_mode"] = (plc::programFile.runMode() == plc::RUN_MODE_RUN) ? "RUN" : "DESIGN";
        d["state"]    = (int)s.state;
        d["seq"]      = s.seq;
        d["cmd_idx"]  = s.cmdIdx;
        d["last_err"] = s.lastErr;
        snprintf(topic, sizeof(topic), "%s/seq/state", kBasePrefix);
        publishJson(topic, d, true);
    }
    {
        JsonDocument d;
        const auto& m = plc::programFile.meta();
        d["valid"]   = m.valid;
        d["version"] = m.version;
        d["crc32"]   = m.crc32;
        d["size"]    = m.size;
        d["name"]    = m.name;
        snprintf(topic, sizeof(topic), "%s/prog/info", kBasePrefix);
        publishJson(topic, d, true);
    }
    for (int ch = 0; ch < 2; ++ch) {
        const auto& st = (ch == 0) ? plc::pidCh0.state() : plc::pidCh1.state();
        const auto& cf = (ch == 0) ? plc::pidCh0.config() : plc::pidCh1.config();
        JsonDocument d;
        d["ts"]      = millis();
        d["en"]      = st.enabled;
        d["pv"]      = st.pv;
        d["sp"]      = st.sp;
        d["cv"]      = st.cv;
        d["err"]     = st.err;
        d["in_adc"]  = cf.inputAdcCh;
        d["out_dac"] = cf.outputDacCh;
        snprintf(topic, sizeof(topic), "%s/pid/%d/state", kBasePrefix, ch);
        publishJson(topic, d, false);
    }
    for (int ch = 0; ch < 2; ++ch) {
        const auto& st = (ch == 0) ? plc::autoSeqCh0.state() : plc::autoSeqCh1.state();
        JsonDocument d;
        d["ts"]        = millis();
        d["en"]        = st.enabled;
        d["last_rule"] = st.lastRuleId;
        d["fired_cnt"] = st.firedCnt;
        snprintf(topic, sizeof(topic), "%s/autoseq/%d/state", kBasePrefix, ch);
        publishJson(topic, d, false);
    }
}

// ---------- dispatch helpers ----------
static bool startsWith(const char* s, const char* prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

static void handleSeqCmd(JsonDocument& d)
{
    const char* op = d["op"] | "";
    if      (strcmp(op, "START") == 0) plc::sequenceEngine.start();
    else if (strcmp(op, "STOP")  == 0) plc::sequenceEngine.stop();
    else if (strcmp(op, "RESET") == 0) plc::sequenceEngine.reset();
    else if (strcmp(op, "JUMP")  == 0) plc::sequenceEngine.jumpTo((uint16_t)(d["seq"] | 0));
    else if (strcmp(op, "SET_RUN_MODE") == 0) {
        const char* m = d["mode"] | "DESIGN";
        plc::programFile.setRunMode((strcmp(m, "RUN") == 0) ? plc::RUN_MODE_RUN
                                                            : plc::RUN_MODE_DESIGN);
    }
    // MANUAL during DESIGN mode would dispatch via CommandRegistry (TODO).
}

static void handlePidCfg(uint8_t ch, JsonDocument& d)
{
    plc::PidConfig c;
    c.enable      = d["enable"]    | false;
    c.inputAdcCh  = (uint8_t)(d["input_adc"]  | 0);
    c.outputDacCh = (uint8_t)(d["output_dac"] | 0);
    c.setpoint    = d["sp"]   | 0.0f;
    c.kp          = d["kp"]   | 1.0f;
    c.ki          = d["ki"]   | 0.0f;
    c.kd          = d["kd"]   | 0.0f;
    c.outMin      = d["out_min"]  | 0.0f;
    c.outMax      = d["out_max"]  | 100.0f;
    c.sampleMs    = (uint16_t)(d["sample_ms"] | 50);
    const char* dir = d["direction"] | "DIRECT";
    c.reverse = (strcmp(dir, "REVERSE") == 0);
    if (ch == 0) plc::pidCh0.setConfig(c);
    else         plc::pidCh1.setConfig(c);
}

static void handleAutoSeqCfg(uint8_t ch, JsonDocument& d)
{
    plc::AutoSeqController& ctl = (ch == 0) ? plc::autoSeqCh0 : plc::autoSeqCh1;
    ctl.setEnable(d["enable"] | false);
    ctl.setTickMs((uint16_t)(d["tick_ms"] | 100));
    JsonArrayConst rules = d["rules"].as<JsonArrayConst>();
    if (!rules.isNull()) {
        ctl.loadRulesFromJson(&rules);
    }
}

static void handleProgUpload(const char* subtopic, JsonDocument& d)
{
    if (strcmp(subtopic, "begin") == 0) {
        uint16_t sz  = (uint16_t)(d["size"] | 0);
        uint32_t crc = (uint32_t)(d["expect_crc32"] | 0);
        const char* nm = d["name"] | "";
        uint16_t ver = (uint16_t)(d["version"] | 0);
        plc::programFile.uploadBegin(sz, crc, nm, ver);
    } else if (strcmp(subtopic, "chunk") == 0) {
        uint16_t seq = (uint16_t)(d["seq"] | 0);
        const char* b64 = d["data_b64"] | "";
        const size_t b64len = strlen(b64);
        if (b64len == 0) return;
        // Worst-case decoded size = b64len * 3 / 4. Cap at 1024 (single payload).
        uint8_t  decoded[1024];
        size_t   outLen = 0;
        int rc = mbedtls_base64_decode(decoded, sizeof(decoded), &outLen,
                                       (const unsigned char*)b64, b64len);
        if (rc != 0) return;
        plc::programFile.uploadChunk(seq, decoded, outLen);
    } else if (strcmp(subtopic, "end") == 0) {
        uint32_t crc = (uint32_t)(d["crc32"] | 0);
        plc::programFile.uploadEnd(crc);
    } else if (strcmp(subtopic, "activate") == 0) {
        if (d["confirm"] | false) plc::programFile.uploadActivate();
    }
}

static void handleResWrite(const char* group, const char* indexStr, JsonDocument& d)
{
    uint8_t g = 0xFF;
    if      (strcmp(group, "dac") == 0) g = plc::RG_DAC;
    else if (strcmp(group, "do")  == 0) g = plc::RG_DO;
    else if (strcmp(group, "cfg") == 0) g = plc::RG_CFG;
    else if (strcmp(group, "err") == 0) g = plc::RG_ERR;
    else return; // read-only group
    uint8_t idx = (uint8_t)atoi(indexStr);
    float v = d["v"] | 0.0f;
    plc::writeResource(g, idx, v);
}

static void mqttCallback(char* topic, byte* payload, unsigned int length)
{
    // Tokenize topic against kBasePrefix.
    const size_t baseLen = strlen(kBasePrefix);
    if (!startsWith(topic, kBasePrefix)) return;
    const char* sub = topic + baseLen;
    if (*sub == '/') sub++;

    JsonDocument d;
    DeserializationError perr = deserializeJson(d, payload, length);
    if (perr) {
        // Non-JSON payloads are accepted only for raw chunk path (not used here).
        return;
    }

    if (strcmp(sub, "seq/cmd") == 0) {
        handleSeqCmd(d);
        return;
    }
    if (startsWith(sub, "prog/upload/")) {
        handleProgUpload(sub + strlen("prog/upload/"), d);
        return;
    }
    if (startsWith(sub, "pid/")) {
        // pid/<n>/cfg
        const char* p = sub + 4;
        uint8_t ch = (uint8_t)atoi(p);
        const char* slash = strchr(p, '/');
        if (slash && strcmp(slash + 1, "cfg") == 0) handlePidCfg(ch, d);
        return;
    }
    if (startsWith(sub, "autoseq/")) {
        const char* p = sub + 8;
        uint8_t ch = (uint8_t)atoi(p);
        const char* slash = strchr(p, '/');
        if (slash && strcmp(slash + 1, "cfg") == 0) handleAutoSeqCfg(ch, d);
        return;
    }
    if (startsWith(sub, "res/")) {
        char buf[64];
        strncpy(buf, sub + 4, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = 0;
        char* group = buf;
        char* idx   = strchr(buf, '/');
        if (!idx) return;
        *idx = 0; idx++;
        handleResWrite(group, idx, d);
        return;
    }
}
