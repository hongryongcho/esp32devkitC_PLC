#include "ProgramFile.h"
#include "ErrorCode.h"
#include <Preferences.h>
#include <string.h>

namespace plc {

ProgramFile programFile;

static const char* kNvsNamespace = "plc";
static const char* kKeyBlob      = "prog_blob";
static const char* kKeyMetaVer   = "prog_ver";
static const char* kKeyMetaCrc   = "prog_crc";
static const char* kKeyMetaSize  = "prog_size";
static const char* kKeyMetaName  = "prog_name";
static const char* kKeyRunMode   = "run_mode";
static const char* kKeyLgJump    = "lg_jump";
static const char* kKeyLgDwell   = "lg_dwell";

uint32_t ProgramFile::crc32(const uint8_t* data, size_t len)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c ^= data[i];
        for (int b = 0; b < 8; ++b) {
            c = (c >> 1) ^ (0xEDB88320u & -(int32_t)(c & 1u));
        }
    }
    return c ^ 0xFFFFFFFFu;
}

uint32_t ProgramFile::begin()
{
    Preferences p;
    if (!p.begin(kNvsNamespace, true)) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_NVS,
                               ErrorCode::ERR_PROG_NVS);
    }
    runMode_ = (RunMode)p.getUChar(kKeyRunMode, RUN_MODE_DESIGN);
    loopGuardJumpMax_ = p.getULong(kKeyLgJump, 1000);
    loopGuardDwellMs_ = p.getULong(kKeyLgDwell, 60000);

    size_t sz = p.getBytesLength(kKeyBlob);
    if (sz == 0 || sz > PROGRAM_MAX_BYTES) {
        p.end();
        meta_.valid = false;
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_NVS,
                               ErrorCode::ERR_PROG_MISSING);
    }
    p.getBytes(kKeyBlob, blob_, sz);
    meta_.size    = (uint16_t)sz;
    meta_.version = (uint16_t)p.getUShort(kKeyMetaVer, 0);
    meta_.crc32   = p.getULong(kKeyMetaCrc, 0);
    String n      = p.getString(kKeyMetaName, "");
    strncpy(meta_.name, n.c_str(), sizeof(meta_.name) - 1);
    meta_.name[sizeof(meta_.name) - 1] = 0;
    p.end();

    const uint32_t calc = crc32(blob_, sz);
    if (calc != meta_.crc32) {
        meta_.valid = false;
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_NVS,
                               ErrorCode::ERR_PROG_CRC);
    }
    meta_.valid = true;
    return 0;
}

uint32_t ProgramFile::setRunMode(RunMode m)
{
    Preferences p;
    if (!p.begin(kNvsNamespace, false)) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_NVS,
                               ErrorCode::ERR_PROG_NVS);
    }
    p.putUChar(kKeyRunMode, (uint8_t)m);
    p.end();
    runMode_ = m;
    return 0;
}

uint32_t ProgramFile::uploadBegin(uint16_t totalSize, uint32_t expectCrc32,
                                  const char* name, uint16_t version)
{
    if (totalSize == 0 || totalSize > PROGRAM_MAX_BYTES) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_TOO_LARGE);
    }
    stagingLen_ = 0;
    stagingExp_ = totalSize;
    stagingCrc_ = expectCrc32;
    stagingVer_ = version;
    if (name) {
        strncpy(stagingName_, name, sizeof(stagingName_) - 1);
        stagingName_[sizeof(stagingName_) - 1] = 0;
    } else {
        stagingName_[0] = 0;
    }
    uploadInProgress_ = true;
    return 0;
}

uint32_t ProgramFile::uploadChunk(uint16_t /*seq*/, const uint8_t* data, size_t len)
{
    if (!uploadInProgress_) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_PARSE);
    }
    if (stagingLen_ + len > stagingExp_ || stagingLen_ + len > PROGRAM_MAX_BYTES) {
        uploadInProgress_ = false;
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_TOO_LARGE);
    }
    memcpy(staging_ + stagingLen_, data, len);
    stagingLen_ += len;
    return 0;
}

uint32_t ProgramFile::uploadEnd(uint32_t reportedCrc)
{
    if (!uploadInProgress_) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_PARSE);
    }
    if (stagingLen_ != stagingExp_) {
        uploadInProgress_ = false;
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_PARSE);
    }
    const uint32_t calc = crc32(staging_, stagingLen_);
    if (calc != reportedCrc || calc != stagingCrc_) {
        uploadInProgress_ = false;
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_CRC);
    }
    return 0;
}

uint32_t ProgramFile::uploadActivate()
{
    if (!uploadInProgress_) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_MQTT,
                               ErrorCode::ERR_PROG_PARSE);
    }
    Preferences p;
    if (!p.begin(kNvsNamespace, false)) {
        return ErrorCode::make(ErrorCode::MODULE_PLC_PROG,
                               ErrorCode::SRC_NVS,
                               ErrorCode::ERR_PROG_NVS);
    }
    p.putBytes(kKeyBlob, staging_, stagingLen_);
    p.putUShort(kKeyMetaVer, stagingVer_);
    p.putULong(kKeyMetaCrc, stagingCrc_);
    p.putUShort(kKeyMetaSize, (uint16_t)stagingLen_);
    p.putString(kKeyMetaName, stagingName_);
    p.end();

    // Reload working copy
    memcpy(blob_, staging_, stagingLen_);
    meta_.size    = (uint16_t)stagingLen_;
    meta_.version = stagingVer_;
    meta_.crc32   = stagingCrc_;
    strncpy(meta_.name, stagingName_, sizeof(meta_.name) - 1);
    meta_.name[sizeof(meta_.name) - 1] = 0;
    meta_.valid   = true;
    uploadInProgress_ = false;
    // NOTE: run_mode is NOT changed here. User must explicitly set RUN+reboot.
    return 0;
}

} // namespace plc
