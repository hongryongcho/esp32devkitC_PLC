#ifndef PLC_PID_CONTROLLER_H
#define PLC_PID_CONTROLLER_H

#include <stdint.h>

namespace plc {

struct PidConfig {
    bool     enable      = false;
    uint8_t  inputAdcCh  = 0;     // ADS1015 channel index
    uint8_t  outputDacCh = 0;     // DAC7678 channel index
    float    setpoint    = 0.0f;
    float    kp          = 1.0f;
    float    ki          = 0.0f;
    float    kd          = 0.0f;
    float    outMin      = 0.0f;
    float    outMax      = 100.0f;
    uint16_t sampleMs    = 50;
    bool     reverse     = false; // false=DIRECT, true=REVERSE
};

struct PidState {
    float    pv      = 0.0f;
    float    sp      = 0.0f;
    float    cv      = 0.0f;
    float    err     = 0.0f;
    bool     enabled = false;
    uint32_t lastTickMs = 0;
};

class PidController {
public:
    void begin(uint8_t channelId);
    void setConfig(const PidConfig& cfg);
    const PidConfig& config() const { return cfg_; }
    const PidState&  state()  const { return st_;  }

    // To be called by the PID task at >= sampleMs cadence.
    void tick(uint32_t nowMs);

    // Direct control hooks (used by Sequence/AutoSeq commands).
    void setEnable(bool en);
    void setSetpoint(float sp) { cfg_.setpoint = sp; }

private:
    uint8_t   id_ = 0;
    PidConfig cfg_{};
    PidState  st_{};
    float     integ_ = 0.0f;
    float     prevErr_ = 0.0f;
};

// Two channels: 0 and 1.
extern PidController pidCh0;
extern PidController pidCh1;

} // namespace plc

#endif
