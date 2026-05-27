#ifndef PLC_RESOURCE_INDEX_H
#define PLC_RESOURCE_INDEX_H

#include <stdint.h>

namespace plc {

// Resource group enum used for MQTT topic .../res/<group>/<index>
// and for comparator src_enum encoding (group<<8 | index).
enum ResourceGroup : uint8_t {
    RG_ADC = 0,   // analog input  (ADS1015)
    RG_DAC = 1,   // analog output (DAC7678)
    RG_DI  = 2,   // digital input
    RG_DO  = 3,   // digital output
    RG_NTC = 4,   // NTC temperature
    RG_TC  = 5,   // thermocouple (MAX31856)
    RG_CAN = 6,   // CAN slot
    RG_CFG = 7,   // ConfigManager item
    RG_ERR = 8,   // ErrorCode slot
    RG_PID = 9,   // PID PV/SP/CV pseudo (sub-index 0..2 per channel)
    RG_SYS = 10   // System state (SeqNum/mode/flags)
};

inline uint16_t encode(uint8_t group, uint8_t index) {
    return ((uint16_t)group << 8) | (uint16_t)index;
}
inline uint8_t groupOf(uint16_t enc) { return (uint8_t)(enc >> 8); }
inline uint8_t indexOf(uint16_t enc) { return (uint8_t)(enc & 0xFFU); }

// Read a numeric value from any resource. Returns false if unsupported.
bool readResource(uint8_t group, uint8_t index, float& outValue);

// Write a numeric value to a writable resource. Returns false if denied.
bool writeResource(uint8_t group, uint8_t index, float value);

const char* groupName(uint8_t group);

} // namespace plc

#endif
