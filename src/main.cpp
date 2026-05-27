// esp32devkitC_PLCmode - main entry
//
// PLC mode firmware. Internal algorithms removed. Local logic limited to:
//   - SequenceEngine        (1 instance, SeqNum 0..9999)
//   - PidController         (2ch, dynamic ADC->DAC mapping)
//   - AutoSeqController     (2ch, monitor-only with restricted actions)
//
// Topic/payload spec: MQTT_PLC_COMMAND_PROTOCOL.md

#include <Arduino.h>
#include <WiFi.h>

#include "main.h"             // legacy shared typedefs / extern declarations
#include "ErrorCode.h"
#include "SequenceEngine.h"
#include "ProgramFile.h"
#include "PidController.h"
#include "AutoSeqController.h"
#include "CommandRegistry.h"
#include "UartConfig.h"

// Globals declared in main.h
system_t rSys = {};
bool     g_i2cError = false;

// ---------- FreeRTOS tasks ----------
static void TaskSequence(void*)
{
    const TickType_t period = pdMS_TO_TICKS(10);
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        plc::sequenceEngine.tick10ms();
        vTaskDelayUntil(&last, period);
    }
}

static void TaskPid(void*)
{
    const TickType_t period = pdMS_TO_TICKS(20);
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        const uint32_t now = millis();
        plc::pidCh0.tick(now);
        plc::pidCh1.tick(now);
        vTaskDelayUntil(&last, period);
    }
}

static void TaskAutoSeq(void*)
{
    const TickType_t period = pdMS_TO_TICKS(50);
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        const uint32_t now = millis();
        plc::autoSeqCh0.tick(now);
        plc::autoSeqCh1.tick(now);
        vTaskDelayUntil(&last, period);
    }
}

static void TaskMqtt(void*)
{
    const TickType_t period = pdMS_TO_TICKS(100);
    TickType_t last = xTaskGetTickCount();
    uint32_t pubTick = 0;
    for (;;) {
        mqttService.loop();
        if (++pubTick >= 10) {     // publish state ~1Hz
            pubTick = 0;
            mqttService.publish();
        }
        vTaskDelayUntil(&last, period);
    }
}

void setup()
{
    Serial.begin(115200);
    delay(100);
    Serial.println();
    Serial.println("[PLC] boot");

    // Driver init order: I2C peripherals first, then services.
    Wire.begin();
    ioBoard;        // ensure instantiation (already defined in IOBoard.cpp)
    ads1015Manager.init();
    dac7678Manager.init();

    // Persistent config (WiFi/MQTT) ----------------------------------------
    configManager.load();

    // WiFi bring-up: try station mode; if no valid config, start AP for
    // provisioning. Either path keeps PLC tasks running.
    if (configManager.hasValidWiFiConfig()) {
        wifiManager.connectToWiFi();
    } else {
        wifiManager.startAPMode();
    }
    // timeService.begin();   // enable when NTP needed

    // PLC subsystems
    plc::pidCh0.begin(0);
    plc::pidCh1.begin(1);
    plc::autoSeqCh0.begin(0);
    plc::autoSeqCh1.begin(1);
    uint32_t e = plc::programFile.begin();
    if (ErrorCode::isError(e)) {
        Serial.printf("[PLC] program load: 0x%08X (%s)\n",
                      e, ErrorCode::toString(ErrorCode::number(e)));
    }
    plc::sequenceEngine.begin();

    // MQTT - broker/port/credentials from ConfigManager.
    {
        const WiFiConfig& wc = configManager.getConfig();
        if (wc.mqttServer[0] != 0 && wc.mqttPort > 0) {
            mqttService.begin(wc.mqttServer, wc.mqttPort,
                              wc.mqttClientId[0] ? wc.mqttClientId : "esp32_plc",
                              wc.mqttId[0]   ? wc.mqttId   : nullptr,
                              wc.mqttPass[0] ? wc.mqttPass : nullptr);
        } else {
            Serial.println("[PLC] MQTT skipped: broker/port not configured");
        }
    }

    // Tasks
    xTaskCreatePinnedToCore(TaskSequence, "seq",     4096, nullptr, 5, nullptr, 1);
    xTaskCreatePinnedToCore(TaskPid,      "pid",     4096, nullptr, 5, nullptr, 1);
    xTaskCreatePinnedToCore(TaskAutoSeq,  "autoseq", 4096, nullptr, 4, nullptr, 1);
    xTaskCreatePinnedToCore(TaskMqtt,     "mqtt",    8192, nullptr, 3, nullptr, 0);

    // Auto-start sequencer if run_mode==RUN and program is valid.
    if (plc::programFile.runMode() == plc::RUN_MODE_RUN &&
        plc::programFile.hasProgram()) {
        plc::sequenceEngine.start();
    }

    Serial.println("[PLC] setup done");
}

void loop()
{
    // Heavy work is in FreeRTOS tasks; loop services the UART config console.
    plc::uartConfigPoll();
    vTaskDelay(pdMS_TO_TICKS(20));
}
