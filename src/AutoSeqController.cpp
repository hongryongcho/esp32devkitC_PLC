#include "AutoSeqController.h"
#include "ResourceIndex.h"
#include "PidController.h"
#include "ErrorCode.h"
#include <ArduinoJson.h>
#include <string.h>

namespace plc {

AutoSeqController autoSeqCh0;
AutoSeqController autoSeqCh1;

void AutoSeqController::begin(uint8_t channelId)
{
    id_ = channelId;
    st_ = AutoSeqState{};
    lastTickMs_ = 0;
    clearRules();
}

void AutoSeqController::clearRules()
{
    for (uint8_t i = 0; i < AUTOSEQ_MAX_RULES; ++i) rules_[i] = AutoSeqRule{};
}

void AutoSeqController::loadRulesFromJson(const void* jsonArrayPtr)
{
    clearRules();
    if (!jsonArrayPtr) return;
    const JsonArrayConst arr = *static_cast<const JsonArrayConst*>(jsonArrayPtr);
    uint8_t slot = 0;
    for (JsonVariantConst v : arr) {
        if (slot >= AUTOSEQ_MAX_RULES) break;
        JsonObjectConst r = v.as<JsonObjectConst>();
        if (r.isNull()) continue;
        AutoSeqRule& dst = rules_[slot];
        dst.inUse   = true;
        dst.id      = (uint16_t)(r["id"]       | 0);
        dst.srcEnum = (uint16_t)(r["src_enum"] | 0);
        dst.low     = r["low"]  | 0.0f;
        dst.high    = r["high"] | 0.0f;
        JsonArrayConst acts = r["on_out"].as<JsonArrayConst>();
        dst.onOutCount = 0;
        for (JsonVariantConst av : acts) {
            if (dst.onOutCount >= 4) break;
            JsonObjectConst ao = av.as<JsonObjectConst>();
            if (ao.isNull()) continue;
            AutoSeqAction& a = dst.onOut[dst.onOutCount];
            const char* op = ao["op"] | "";
            if      (strcmp(op, "PID_SP")  == 0) a.type = AS_ACT_PID_SP;
            else if (strcmp(op, "PID_EN")  == 0) a.type = AS_ACT_PID_EN;
            else if (strcmp(op, "SET_ERR") == 0) a.type = AS_ACT_SET_ERR;
            else if (strcmp(op, "ALARM")   == 0) a.type = AS_ACT_ALARM;
            else                                  a.type = AS_ACT_NONE;
            a.ch     = (uint8_t)(ao["ch"]     | 0);
            a.value  = ao["value"]  | 0.0f;
            a.enable = ao["enable"] | false;
            a.code   = (uint16_t)(ao["code"] | 0);
            if (a.type != AS_ACT_NONE) dst.onOutCount++;
        }
        slot++;
    }
}

void AutoSeqController::dispatchAction(const AutoSeqAction& a)
{
    switch (a.type) {
        case AS_ACT_PID_SP:
            ((a.ch == 0) ? pidCh0 : pidCh1).setSetpoint(a.value);
            break;
        case AS_ACT_PID_EN:
            ((a.ch == 0) ? pidCh0 : pidCh1).setEnable(a.enable);
            break;
        case AS_ACT_SET_ERR:
        case AS_ACT_ALARM:
            // Action surface is intentionally limited. SafetySupervisor /
            // ErrorCode sink can consume st_.firedCnt / state() pulls.
            break;
        default:
            break;
    }
}

void AutoSeqController::evaluateRule(AutoSeqRule& r)
{
    if (!r.inUse) return;
    float pv = 0.0f;
    if (!readResource(groupOf(r.srcEnum), indexOf(r.srcEnum), pv)) return;
    const bool outOfRange = (pv < r.low) || (pv > r.high);
    if (!outOfRange) return;
    for (uint8_t i = 0; i < r.onOutCount; ++i) dispatchAction(r.onOut[i]);
    st_.lastRuleId = r.id;
    st_.firedCnt++;
}

void AutoSeqController::tick(uint32_t nowMs)
{
    if (!st_.enabled) return;
    if ((uint32_t)(nowMs - lastTickMs_) < st_.tickMs) return;
    lastTickMs_ = nowMs;
    for (uint8_t i = 0; i < AUTOSEQ_MAX_RULES; ++i) evaluateRule(rules_[i]);
}

} // namespace plc
