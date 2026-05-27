#ifndef PLC_AUTO_SEQ_CONTROLLER_H
#define PLC_AUTO_SEQ_CONTROLLER_H

#include <stdint.h>

namespace plc {

// Auto Seq Ctl is independent of the main SequenceEngine.
// It only monitors resources and may issue restricted actions:
//   - Set PID setpoint / enable
//   - Register ErrorCode
//   - Raise alarm
// It is FORBIDDEN to change main SeqNum or jump the main engine.
struct AutoSeqState {
    bool     enabled    = false;
    uint16_t lastRuleId = 0;
    uint32_t firedCnt   = 0;
    uint16_t tickMs     = 100;
};

// Restricted action types allowed inside an Auto Seq rule
enum AutoSeqActionType : uint8_t {
    AS_ACT_NONE    = 0,
    AS_ACT_PID_SP  = 1,   // {ch,value}
    AS_ACT_PID_EN  = 2,   // {ch,enable}
    AS_ACT_SET_ERR = 3,   // {code}
    AS_ACT_ALARM   = 4    // {code}
};

struct AutoSeqAction {
    uint8_t  type   = AS_ACT_NONE;
    uint8_t  ch     = 0;
    float    value  = 0.0f;
    bool     enable = false;
    uint16_t code   = 0;
};

struct AutoSeqRule {
    bool          inUse  = false;
    uint16_t      id     = 0;
    uint16_t      srcEnum = 0;   // encoded resource (group<<8 | index)
    float         low    = 0.0f;
    float         high   = 0.0f;
    AutoSeqAction onOut[4];      // up to 4 actions per rule
    uint8_t       onOutCount = 0;
};

static constexpr uint8_t AUTOSEQ_MAX_RULES = 8;

class AutoSeqController {
public:
    void begin(uint8_t channelId);
    void tick(uint32_t nowMs);

    void setEnable(bool en) { st_.enabled = en; }
    bool isEnabled() const  { return st_.enabled; }
    void setTickMs(uint16_t ms) { if (ms > 0) st_.tickMs = ms; }
    const AutoSeqState& state() const { return st_; }

    // Populate rules from a parsed JSON array (MQTT autoseq/<n>/cfg .rules).
    // Pass-through pointer to avoid pulling ArduinoJson into this header.
    void loadRulesFromJson(const void* jsonArrayPtr);
    void clearRules();

private:
    uint8_t      id_ = 0;
    AutoSeqState st_{};
    uint32_t     lastTickMs_ = 0;
    AutoSeqRule  rules_[AUTOSEQ_MAX_RULES];

    void evaluateRule(AutoSeqRule& r);
    void dispatchAction(const AutoSeqAction& a);
};

extern AutoSeqController autoSeqCh0;
extern AutoSeqController autoSeqCh1;

} // namespace plc

#endif
