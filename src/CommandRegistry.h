#ifndef PLC_COMMAND_REGISTRY_H
#define PLC_COMMAND_REGISTRY_H

#include <stdint.h>

namespace plc {

// Command ID grouping (16-bit ID, reserved regions)
//   0x0000 - 0x0FFF : Sequencer-native commands (SEQ)
//   0x1000 - 0x1FFF : Manual control commands (legacy UART manual cmd)
//   0x2000 - 0x2FFF : PID commands
//   0x3000 - 0x3FFF : Auto Seq Ctl commands
enum CommandId : uint16_t {
    // SEQ group
    CMD_SEQ_NOP        = 0x0000,
    CMD_SEQ_JUMP       = 0x0001,
    CMD_SEQ_DELAY      = 0x0002,
    CMD_SEQ_CMP        = 0x0003,
    CMD_SEQ_WAIT_UNTIL = 0x0004,
    CMD_SEQ_SET_ERR    = 0x0005,
    CMD_SEQ_EMERGENCY  = 0x0006,

    // MANUAL group (extend per existing UART manual command set)
    CMD_MANUAL_BASE        = 0x1000,
    CMD_MANUAL_DAC_SET     = 0x1001,
    CMD_MANUAL_DO_SET      = 0x1002,
    CMD_MANUAL_ALL_OFF     = 0x1003,
    CMD_MANUAL_IO_SET      = 0x1004,
    CMD_MANUAL_RESET_ERR   = 0x1005,

    // PID group
    CMD_PID_BASE       = 0x2000,
    CMD_PID_EN         = 0x2001,
    CMD_PID_SP         = 0x2002,
    CMD_PID_GAIN       = 0x2003,
    CMD_PID_MAP        = 0x2004,
    CMD_PID_LIMIT      = 0x2005,

    // AUTOSEQ group
    CMD_AUTOSEQ_BASE   = 0x3000,
    CMD_AUTOSEQ_EN     = 0x3001,
    CMD_AUTOSEQ_RULE   = 0x3002
};

inline bool isSeq(uint16_t id)     { return (id & 0xF000U) == 0x0000U; }
inline bool isManual(uint16_t id)  { return (id & 0xF000U) == 0x1000U; }
inline bool isPid(uint16_t id)     { return (id & 0xF000U) == 0x2000U; }
inline bool isAutoSeq(uint16_t id) { return (id & 0xF000U) == 0x3000U; }

const char* idToString(uint16_t id);

} // namespace plc

#endif
