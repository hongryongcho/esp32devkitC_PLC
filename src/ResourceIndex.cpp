#include "ResourceIndex.h"
#include "ADS1015Manager.h"
#include "DAC7678Manager.h"
#include "IOBoard.h"
#include "IOExpander.h"
#include "PidController.h"

namespace plc {

// Resource layout assumptions (see MQTT_PLC_COMMAND_PROTOCOL.md):
//   adc : 0..7  -> ADS1015 chip[index/4] channel[index%4]    (V)
//   dac : 0..7  -> DAC7678 channels via ioBoard.dac7678_target (V, 0..5V)
//   di  : 0..7  -> ioEx_IO  input  bit 'index'
//   do  : 0..7  -> ioEx_FET output bit 'index' (FET-side digital out)
//   ntc : 0..7  -> ioBoard.temperature[index]  (NTC converted temp)
//   tc  : 0..3  -> ioBoard.TC_average[index]   (thermocouple averaged)
//   pid : index = channel*3 + sub, sub 0=PV,1=SP,2=CV (read-only)
//   sys : 0..3 reserved (read-only)
//   err/cfg/can : reserved (no-op)

static constexpr uint16_t DAC_FULL_SCALE = 0xFFFF;
static constexpr float    DAC_VOLT_MAX   = 5.0f;

static bool readAdc(uint8_t index, float& v)
{
    if (index >= 8) return false;
    v = ads1015Manager.getVoltage(index / 4, index % 4);
    return true;
}

static bool readDac(uint8_t index, float& v)
{
    if (index >= 8) return false;
    const int raw = ioBoard.dac7678_target[index];
    v = ((float)raw / (float)DAC_FULL_SCALE) * DAC_VOLT_MAX;
    return true;
}

static bool writeDac(uint8_t index, float v)
{
    if (index >= 8) return false;
    if (v < 0.0f) v = 0.0f;
    if (v > DAC_VOLT_MAX) v = DAC_VOLT_MAX;
    int raw = (int)((v / DAC_VOLT_MAX) * (float)DAC_FULL_SCALE + 0.5f);
    if (raw < 0) raw = 0;
    if (raw > DAC_FULL_SCALE) raw = DAC_FULL_SCALE;
    ioBoard.dac7678_target[index] = raw;
    return true;
}

static bool readDi(uint8_t index, float& v)
{
    if (index >= 8) return false;
    const uint8_t port = ioEx_IO.readAll();
    v = ((port >> index) & 0x01) ? 1.0f : 0.0f;
    return true;
}

static bool readDo(uint8_t index, float& v)
{
    if (index >= 8) return false;
    v = ioBoard.fet[index] ? 1.0f : 0.0f;
    return true;
}

static bool writeDo(uint8_t index, float v)
{
    if (index >= 8) return false;
    const uint8_t level = (v >= 0.5f) ? 1 : 0;
    ioBoard.fet[index] = level;
    Set_TCA9534_FET_ch_Status(index, level);
    return true;
}

static bool readNtc(uint8_t index, float& v)
{
    if (index >= 8) return false;
    v = ioBoard.temperature[index];
    return true;
}

static bool readTc(uint8_t index, float& v)
{
    if (index >= 4) return false;
    v = ioBoard.TC_average[index];
    return true;
}

static bool readPidPseudo(uint8_t index, float& v)
{
    const uint8_t ch  = index / 3;
    const uint8_t sub = index % 3;
    if (ch >= 2) return false;
    const PidState& st = (ch == 0) ? pidCh0.state() : pidCh1.state();
    switch (sub) {
        case 0: v = st.pv; return true;
        case 1: v = st.sp; return true;
        case 2: v = st.cv; return true;
    }
    return false;
}

bool readResource(uint8_t group, uint8_t index, float& outValue)
{
    outValue = 0.0f;
    switch (group) {
        case RG_ADC: return readAdc(index, outValue);
        case RG_DAC: return readDac(index, outValue);
        case RG_DI:  return readDi(index, outValue);
        case RG_DO:  return readDo(index, outValue);
        case RG_NTC: return readNtc(index, outValue);
        case RG_TC:  return readTc(index, outValue);
        case RG_PID: return readPidPseudo(index, outValue);
        case RG_SYS:
        case RG_CFG:
        case RG_ERR:
        case RG_CAN:
        default:
            return false;
    }
}

bool writeResource(uint8_t group, uint8_t index, float value)
{
    switch (group) {
        case RG_DAC: return writeDac(index, value);
        case RG_DO:  return writeDo(index, value);
        default:     return false;
    }
}

const char* groupName(uint8_t group)
{
    switch (group) {
        case RG_ADC: return "adc";
        case RG_DAC: return "dac";
        case RG_DI:  return "di";
        case RG_DO:  return "do";
        case RG_NTC: return "ntc";
        case RG_TC:  return "tc";
        case RG_CAN: return "can";
        case RG_CFG: return "cfg";
        case RG_ERR: return "err";
        case RG_PID: return "pid";
        case RG_SYS: return "sys";
        default:     return "unknown";
    }
}

} // namespace plc
