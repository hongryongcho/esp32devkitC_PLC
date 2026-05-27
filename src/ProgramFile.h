#ifndef PLC_PROGRAM_FILE_H
#define PLC_PROGRAM_FILE_H

#include <stdint.h>
#include <stddef.h>
#include <Arduino.h>

namespace plc {

// Max stored program blob size (NVS-backed). See MQTT_PLC_COMMAND_PROTOCOL.md.
static constexpr size_t PROGRAM_MAX_BYTES = 16 * 1024;

enum RunMode : uint8_t {
    RUN_MODE_DESIGN = 0,
    RUN_MODE_RUN    = 1
};

struct ProgramMeta {
    uint16_t version = 0;
    uint32_t crc32   = 0;
    uint16_t size    = 0;
    char     name[32] = {0};
    bool     valid   = false;
};

class ProgramFile {
public:
    // Open NVS namespace and load meta + program blob if present.
    uint32_t begin();

    // Upload session API (matches MQTT 4-step: begin/chunk/end/activate).
    uint32_t uploadBegin(uint16_t totalSize, uint32_t expectCrc32,
                         const char* name, uint16_t version);
    uint32_t uploadChunk(uint16_t seq, const uint8_t* data, size_t len);
    uint32_t uploadEnd(uint32_t crc32);     // validates CRC into staging
    uint32_t uploadActivate();              // persists staging -> NVS

    // Run-time access
    bool     hasProgram() const { return meta_.valid; }
    const ProgramMeta& meta() const { return meta_; }
    const uint8_t* data() const { return blob_; }

    // Run mode (separate NVS key)
    RunMode  runMode() const { return runMode_; }
    uint32_t setRunMode(RunMode m);

    // Loop guard tunables (NVS-backed, defaults applied if absent)
    uint32_t loopGuardJumpMax() const  { return loopGuardJumpMax_; }
    uint32_t loopGuardDwellMs() const  { return loopGuardDwellMs_; }

    static uint32_t crc32(const uint8_t* data, size_t len);

private:
    uint8_t     blob_[PROGRAM_MAX_BYTES];
    uint8_t     staging_[PROGRAM_MAX_BYTES];
    size_t      stagingLen_  = 0;
    size_t      stagingExp_  = 0;
    uint32_t    stagingCrc_  = 0;
    char        stagingName_[32] = {0};
    uint16_t    stagingVer_  = 0;
    bool        uploadInProgress_ = false;

    ProgramMeta meta_{};
    RunMode     runMode_ = RUN_MODE_DESIGN;
    uint32_t    loopGuardJumpMax_ = 1000;
    uint32_t    loopGuardDwellMs_ = 60000;
};

extern ProgramFile programFile;

} // namespace plc

#endif
