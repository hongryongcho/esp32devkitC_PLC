#ifndef PLC_SEQUENCE_ENGINE_H
#define PLC_SEQUENCE_ENGINE_H

#include <stdint.h>

namespace plc {

enum SeqState : uint8_t {
    SEQ_STATE_IDLE      = 0,
    SEQ_STATE_RUNNING   = 1,
    SEQ_STATE_EMERGENCY = 2,
    SEQ_STATE_FAULT     = 3
};

// Reserved SeqNum ranges (see MQTT_PLC_COMMAND_PROTOCOL.md)
static constexpr uint16_t SEQ_BOOT          = 0;
static constexpr uint16_t SEQ_INIT_BEGIN    = 1;
static constexpr uint16_t SEQ_INIT_END      = 99;
static constexpr uint16_t SEQ_USER_BEGIN    = 100;
static constexpr uint16_t SEQ_USER_END      = 9799;
static constexpr uint16_t SEQ_EMERG_BEGIN   = 9800;
static constexpr uint16_t SEQ_EMERG_END     = 9899;
static constexpr uint16_t SEQ_FAULT_BEGIN   = 9900;
static constexpr uint16_t SEQ_FAULT_END     = 9999;

struct SeqStatus {
    SeqState state    = SEQ_STATE_IDLE;
    uint16_t seq      = SEQ_BOOT;
    uint16_t cmdIdx   = 0;
    uint32_t lastErr  = 0;
    uint16_t emergSeq = 0;     // 0 if not emergency
    uint32_t enteredAtMs = 0;
    uint32_t cmdStartMs  = 0;  // ms when current cmdIdx began
    uint32_t jumpCount   = 0;
};

class SequenceEngine {
public:
    void begin();        // resolves DESIGN/RUN, prepares state
    void tick10ms();     // step engine, called from sequence task

    void start();
    void stop();
    void reset();
    bool jumpTo(uint16_t seq);   // returns false if seq invalid

    // Trigger emergency (called by SafetySupervisor / Comparator timeout etc.)
    void enterEmergency(uint32_t errCode);

    const SeqStatus& status() const { return st_; }

private:
    SeqStatus st_{};

    bool executeCurrentCommand();
    void advanceCmd();
    void setSeq(uint16_t newSeq);
    void checkLoopGuards(uint32_t nowMs);
};

extern SequenceEngine sequenceEngine;

} // namespace plc

#endif
