#include "PidController.h"
#include "ResourceIndex.h"

namespace plc {

PidController pidCh0;
PidController pidCh1;

void PidController::begin(uint8_t channelId)
{
    id_ = channelId;
    cfg_ = PidConfig{};
    st_  = PidState{};
    integ_ = 0.0f;
    prevErr_ = 0.0f;
}

void PidController::setConfig(const PidConfig& cfg)
{
    cfg_ = cfg;
    // reset internal state on reconfig
    integ_ = 0.0f;
    prevErr_ = 0.0f;
    st_.enabled = cfg.enable;
}

void PidController::setEnable(bool en)
{
    cfg_.enable = en;
    st_.enabled = en;
    if (!en) {
        integ_ = 0.0f;
        prevErr_ = 0.0f;
    }
}

void PidController::tick(uint32_t nowMs)
{
    if (!cfg_.enable) return;
    if ((uint32_t)(nowMs - st_.lastTickMs) < cfg_.sampleMs) return;
    const float dt = (st_.lastTickMs == 0) ? (cfg_.sampleMs / 1000.0f)
                                           : ((nowMs - st_.lastTickMs) / 1000.0f);
    st_.lastTickMs = nowMs;

    float pv = 0.0f;
    if (!readResource(RG_ADC, cfg_.inputAdcCh, pv)) {
        // input unavailable: hold output
        return;
    }
    st_.pv = pv;
    st_.sp = cfg_.setpoint;

    float err = cfg_.setpoint - pv;
    if (cfg_.reverse) err = -err;

    integ_ += err * dt * cfg_.ki;
    // anti-windup clamp
    if (integ_ > cfg_.outMax) integ_ = cfg_.outMax;
    if (integ_ < cfg_.outMin) integ_ = cfg_.outMin;

    const float deriv = (dt > 0.0f) ? ((err - prevErr_) / dt) : 0.0f;
    prevErr_ = err;

    float cv = cfg_.kp * err + integ_ + cfg_.kd * deriv;
    if (cv > cfg_.outMax) cv = cfg_.outMax;
    if (cv < cfg_.outMin) cv = cfg_.outMin;

    st_.err = err;
    st_.cv = cv;

    writeResource(RG_DAC, cfg_.outputDacCh, cv);
}

} // namespace plc
