#include "CommandRegistry.h"

namespace plc {

const char* idToString(uint16_t id)
{
    switch (id) {
        case CMD_SEQ_NOP:        return "SEQ_NOP";
        case CMD_SEQ_JUMP:       return "SEQ_JUMP";
        case CMD_SEQ_DELAY:      return "SEQ_DELAY";
        case CMD_SEQ_CMP:        return "SEQ_CMP";
        case CMD_SEQ_WAIT_UNTIL: return "SEQ_WAIT_UNTIL";
        case CMD_SEQ_SET_ERR:    return "SEQ_SET_ERR";
        case CMD_SEQ_EMERGENCY:  return "SEQ_EMERGENCY";
        case CMD_MANUAL_DAC_SET: return "MANUAL_DAC_SET";
        case CMD_MANUAL_DO_SET:  return "MANUAL_DO_SET";
        case CMD_MANUAL_ALL_OFF: return "MANUAL_ALL_OFF";
        case CMD_MANUAL_IO_SET:  return "MANUAL_IO_SET";
        case CMD_MANUAL_RESET_ERR: return "MANUAL_RESET_ERR";
        case CMD_PID_EN:         return "PID_EN";
        case CMD_PID_SP:         return "PID_SP";
        case CMD_PID_GAIN:       return "PID_GAIN";
        case CMD_PID_MAP:        return "PID_MAP";
        case CMD_PID_LIMIT:      return "PID_LIMIT";
        case CMD_AUTOSEQ_EN:     return "AUTOSEQ_EN";
        case CMD_AUTOSEQ_RULE:   return "AUTOSEQ_RULE";
        default:                 return "UNKNOWN";
    }
}

} // namespace plc
