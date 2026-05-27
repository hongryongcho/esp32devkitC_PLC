#include "SequenceEngine.h"
#include "ProgramFile.h"
#include "ErrorCode.h"
#include "PidController.h"
#include "ResourceIndex.h"
#include "CommandRegistry.h"
#include <ArduinoJson.h>
#include <Arduino.h>
#include <string.h>

namespace plc {

SequenceEngine sequenceEngine;

// --------- Program JSON cache -------------------------------------------------
// Parsed lazily; reparsed when program meta version changes or when blob
// validity flips. ArduinoJson v7 JsonDocument is dynamically sized.
static JsonDocument g_progDoc;
static bool         g_progDocValid  = false;
static uint16_t     g_progDocVer    = 0xFFFF;
static uint16_t     g_progDocSize   = 0;

static bool ensureProgramParsed()
{
    const ProgramMeta& m = programFile.meta();
    if (!m.valid) {
        g_progDocValid = false;
        g_progDocVer   = 0xFFFF;
        g_progDocSize  = 0;
        return false;
    }
    if (g_progDocValid && g_progDocVer == m.version && g_progDocSize == m.size) {
        return true;
    }
    g_progDoc.clear();
    DeserializationError err = deserializeJson(g_progDoc, programFile.data(), m.size);
    if (err) {
        g_progDocValid = false;
        return false;
    }
    g_progDocValid = true;
    g_progDocVer   = m.version;
    g_progDocSize  = m.size;
    return true;
}

// Find the JsonObject for a given seqNum within the parsed program.
// Returns null JsonObject (isNull()==true) if not found.
static JsonObject findSequence(uint16_t seqNum)
{
    if (!g_progDocValid) return JsonObject();
    // emergency override (single object) ------------------------------------
    JsonObject eo = g_progDoc["emergency_override"].as<JsonObject>();
    if (!eo.isNull() && (uint16_t)(eo["seq"] | 0) == seqNum) {
        return eo;
    }
    // sequences array --------------------------------------------------------
    JsonArray arr = g_progDoc["sequences"].as<JsonArray>();
    for (JsonObject s : arr) {
        if ((uint16_t)(s["seq"] | 0) == seqNum) return s;
    }
    return JsonObject();
}

// --------- Lifecycle ----------------------------------------------------------

void SequenceEngine::begin()
{
    st_ = SeqStatus{};
    st_.state       = SEQ_STATE_IDLE;
    st_.seq         = SEQ_BOOT;
    st_.enteredAtMs = millis();
    st_.cmdStartMs  = st_.enteredAtMs;
    g_progDocValid  = false;
}

void SequenceEngine::start()
{
    if (programFile.runMode() != RUN_MODE_RUN) return;
    if (!programFile.hasProgram())             return;
    if (st_.state == SEQ_STATE_FAULT)          return;
    st_.state = SEQ_STATE_RUNNING;
    if (st_.seq < SEQ_USER_BEGIN) {
        setSeq(SEQ_USER_BEGIN);
    }
}

void SequenceEngine::stop()
{
    st_.state = SEQ_STATE_IDLE;
}

void SequenceEngine::reset()
{
    st_.seq        = SEQ_BOOT;
    st_.cmdIdx     = 0;
    st_.jumpCount  = 0;
    st_.enteredAtMs = millis();
    st_.cmdStartMs  = st_.enteredAtMs;
    st_.state      = SEQ_STATE_IDLE;
}

bool SequenceEngine::jumpTo(uint16_t seq)
{
    if (seq > SEQ_FAULT_END) return false;
    st_.jumpCount++;
    setSeq(seq);
    return true;
}

void SequenceEngine::enterEmergency(uint32_t errCode)
{
    st_.lastErr = errCode;
    st_.emergSeq = SEQ_EMERG_BEGIN;
    setSeq(SEQ_EMERG_BEGIN);
    st_.state = SEQ_STATE_EMERGENCY;
}

void SequenceEngine::setSeq(uint16_t newSeq)
{
    st_.seq         = newSeq;
    st_.cmdIdx      = 0;
    st_.enteredAtMs = millis();
    st_.cmdStartMs  = st_.enteredAtMs;
}

void SequenceEngine::checkLoopGuards(uint32_t nowMs)
{
    if (st_.jumpCount > programFile.loopGuardJumpMax()) {
        enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_SEQ,
                                       ErrorCode::SRC_RUNTIME,
                                       ErrorCode::ERR_SEQ_LOOPGUARD));
        return;
    }
    if ((uint32_t)(nowMs - st_.enteredAtMs) > programFile.loopGuardDwellMs()) {
        enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_SEQ,
                                       ErrorCode::SRC_RUNTIME,
                                       ErrorCode::ERR_SEQ_DWELL));
    }
}

void SequenceEngine::advanceCmd()
{
    st_.cmdIdx++;
    st_.cmdStartMs = millis();
}

// --------- Command dispatch ---------------------------------------------------

// "NEXT"/"SKIP" branch helper for CMP
static void applyBranch(SeqStatus& st, const char* branch)
{
    // NEXT = advance one; SKIP = advance two
    if (branch && strcmp(branch, "SKIP") == 0) {
        st.cmdIdx += 2;
    } else {
        st.cmdIdx += 1;
    }
    st.cmdStartMs = millis();
}

// Evaluate one command. Returns false to keep cmdIdx the same (waiting),
// true after issuing a state mutation that may advance cmdIdx or seq.
bool SequenceEngine::executeCurrentCommand()
{
    if (!ensureProgramParsed()) return true;

    JsonObject seqObj = findSequence(st_.seq);
    if (seqObj.isNull()) {
        // Unknown SeqNum: in non-user range, idle. In user range, advance/idle.
        if (st_.seq >= SEQ_EMERG_BEGIN) {
            // emergency seq missing -> back to IDLE
            st_.state = SEQ_STATE_IDLE;
        }
        return true;
    }

    JsonArray cmds = seqObj["commands"].as<JsonArray>();
    if (cmds.isNull() || st_.cmdIdx >= (uint16_t)cmds.size()) {
        // End of sequence; stay until external jump or stop.
        return true;
    }
    JsonObject c = cmds[st_.cmdIdx].as<JsonObject>();
    const char* op = c["op"] | "NOP";
    const uint32_t now = millis();

    if (strcmp(op, "NOP") == 0) {
        advanceCmd();
        return true;
    }
    if (strcmp(op, "DELAY") == 0) {
        const uint32_t ms = (uint32_t)(c["ms"] | 0);
        if ((uint32_t)(now - st_.cmdStartMs) >= ms) advanceCmd();
        return true;
    }
    if (strcmp(op, "JUMP") == 0) {
        const uint16_t target = (uint16_t)(c["seq"] | 0);
        if (target == 0 || target > SEQ_FAULT_END) {
            enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_SEQ,
                                           ErrorCode::SRC_RUNTIME,
                                           ErrorCode::ERR_SEQ_JUMP_INVALID));
            return true;
        }
        jumpTo(target);
        return true;
    }
    if (strcmp(op, "SET_ERR") == 0) {
        const uint16_t code = (uint16_t)(c["code"] | 0);
        st_.lastErr = ErrorCode::make(ErrorCode::MODULE_PLC_SEQ,
                                      ErrorCode::SRC_RUNTIME, code);
        advanceCmd();
        return true;
    }
    if (strcmp(op, "EMERGENCY") == 0) {
        const uint16_t code = (uint16_t)(c["code"] | 0);
        enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_SEQ,
                                       ErrorCode::SRC_RUNTIME, code));
        return true;
    }
    if (strcmp(op, "CMP") == 0) {
        const uint16_t srcEnum = (uint16_t)(c["src_enum"] | 0);
        const float    low     = c["low"]  | 0.0f;
        const float    high    = c["high"] | 0.0f;
        const char*    expect  = c["expect"] | "SAME";
        const uint32_t timeout = (uint32_t)(c["timeout_ms"] | 0);
        const char*    onTrue  = c["on_true"]  | "NEXT";
        const char*    onFalse = c["on_false"] | "NEXT";

        float pv = 0.0f;
        if (!readResource(groupOf(srcEnum), indexOf(srcEnum), pv)) {
            enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_CMP,
                                           ErrorCode::SRC_RUNTIME,
                                           ErrorCode::ERR_CMP_SRC_INVALID));
            return true;
        }
        // classify
        bool inRange = (pv >= low) && (pv <= high);
        bool match;
        if      (strcmp(expect, "IN")   == 0) match = inRange;
        else if (strcmp(expect, "OUT")  == 0) match = !inRange;
        else if (strcmp(expect, "SAME") == 0) match = inRange;
        else                                   match = inRange;

        if (match) { applyBranch(st_, onTrue);  return true; }

        // not matched yet: keep polling until timeout
        if (timeout > 0 && (uint32_t)(now - st_.cmdStartMs) >= timeout) {
            const uint16_t errCode = (uint16_t)(c["on_timeout_err"] | 9301);
            enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_CMP,
                                           ErrorCode::SRC_RUNTIME, errCode));
            return true;
        }
        // If on_false is SKIP/NEXT and there is NO timeout we treat as immediate
        // resolution after first sample (legacy semantics).
        if (timeout == 0) { applyBranch(st_, onFalse); return true; }
        return true;
    }
    if (strcmp(op, "WAIT_UNTIL") == 0) {
        const uint16_t srcEnum = (uint16_t)(c["src_enum"] | 0);
        const float    low     = c["low"]  | 0.0f;
        const float    high    = c["high"] | 0.0f;
        const uint32_t timeout = (uint32_t)(c["timeout_ms"] | 0);
        float pv = 0.0f;
        if (!readResource(groupOf(srcEnum), indexOf(srcEnum), pv)) {
            enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_CMP,
                                           ErrorCode::SRC_RUNTIME,
                                           ErrorCode::ERR_CMP_SRC_INVALID));
            return true;
        }
        if (pv >= low && pv <= high) { advanceCmd(); return true; }
        if (timeout > 0 && (uint32_t)(now - st_.cmdStartMs) >= timeout) {
            enterEmergency(ErrorCode::make(ErrorCode::MODULE_PLC_SEQ,
                                           ErrorCode::SRC_RUNTIME,
                                           ErrorCode::ERR_SEQ_TIMEOUT));
        }
        return true;
    }
    if (strcmp(op, "SET_PID_MAP") == 0) {
        const uint8_t ch    = (uint8_t)(c["ch"] | 0);
        const uint8_t inAdc = (uint8_t)(c["in_adc"]  | 0);
        const uint8_t outDc = (uint8_t)(c["out_dac"] | 0);
        PidController& p = (ch == 0) ? pidCh0 : pidCh1;
        PidConfig cfg = p.config();
        cfg.inputAdcCh  = inAdc;
        cfg.outputDacCh = outDc;
        p.setConfig(cfg);
        advanceCmd();
        return true;
    }
    if (strcmp(op, "SET_PID_SP") == 0) {
        const uint8_t ch = (uint8_t)(c["ch"] | 0);
        const float   sp = c["value"] | 0.0f;
        ((ch == 0) ? pidCh0 : pidCh1).setSetpoint(sp);
        advanceCmd();
        return true;
    }
    if (strcmp(op, "SET_PID_EN") == 0) {
        const uint8_t ch = (uint8_t)(c["ch"] | 0);
        const bool    en = c["enable"] | false;
        ((ch == 0) ? pidCh0 : pidCh1).setEnable(en);
        advanceCmd();
        return true;
    }
    if (strcmp(op, "MANUAL") == 0) {
        const uint16_t cmdId = (uint16_t)(c["cmd_id"] | 0);
        JsonObject args = c["args"].as<JsonObject>();
        switch (cmdId) {
            case CMD_MANUAL_DAC_SET: {
                const uint8_t ch = (uint8_t)(args["ch"] | 0);
                const float   v  = args["value"] | 0.0f;
                writeResource(RG_DAC, ch, v);
                break;
            }
            case CMD_MANUAL_DO_SET: {
                const uint8_t ch = (uint8_t)(args["ch"] | 0);
                const bool    s  = args["state"] | false;
                writeResource(RG_DO, ch, s ? 1.0f : 0.0f);
                break;
            }
            case CMD_MANUAL_ALL_OFF: {
                for (uint8_t i = 0; i < 8; ++i) writeResource(RG_DAC, i, 0.0f);
                for (uint8_t i = 0; i < 8; ++i) writeResource(RG_DO,  i, 0.0f);
                pidCh0.setEnable(false);
                pidCh1.setEnable(false);
                break;
            }
            case CMD_MANUAL_RESET_ERR:
                st_.lastErr = 0;
                break;
            default:
                break;
        }
        advanceCmd();
        return true;
    }

    // Unknown op: skip to avoid stalling
    advanceCmd();
    return true;
}

void SequenceEngine::tick10ms()
{
    if (st_.state != SEQ_STATE_RUNNING && st_.state != SEQ_STATE_EMERGENCY) return;
    const uint32_t now = millis();
    checkLoopGuards(now);
    (void)executeCurrentCommand();
}

} // namespace plc
