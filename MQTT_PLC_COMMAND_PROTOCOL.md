# MQTT PLC Command Protocol (esp32devkitC_PLCmode)

본 문서는 PLC 모드 펌웨어가 사용하는 MQTT 토픽 / 페이로드 / 명령 코드 규격이다.
교육/예제용 명령 코드 샘플을 함께 포함한다.

## 0. 공통 규칙
- Base prefix: `bopdrv/<device_id>` (기존 토픽 체계 승계)
- 예제에서는 base를 `bopdrv/dev` 로 표기
- QoS: 1
- Retain: `*/state`, `prog/info` 는 retain=true / `*/cmd` 는 retain=false
- Payload: JSON UTF-8, **MQTT 버퍼 1024B 이내** (`PubSubClient::setBufferSize(1024)`)
- 모든 리소스/명령은 enum index 기준
- 시간: `ts` (ms, device monotonic)

---

## 1. Topic Map

| Topic | Dir | 용도 |
|---|---|---|
| `bopdrv/dev/seq/state` | pub | 시퀀서 상태 |
| `bopdrv/dev/seq/cmd`   | sub | 시퀀서 제어 |
| `bopdrv/dev/prog/info` | pub | 저장된 설계파일 메타 |
| `bopdrv/dev/prog/upload/begin`    | sub | 업로드 시작 |
| `bopdrv/dev/prog/upload/chunk`    | sub | 청크 |
| `bopdrv/dev/prog/upload/end`      | sub | 종료(CRC) |
| `bopdrv/dev/prog/upload/activate` | sub | NVS 저장(실행 아님) |
| `bopdrv/dev/pid/<n>/cfg`   | sub | PID 채널 n (0,1) 설정 |
| `bopdrv/dev/pid/<n>/state` | pub | PID 채널 n 상태 |
| `bopdrv/dev/autoseq/<n>/cfg`   | sub | Auto Seq Ctl 채널 n 설정 |
| `bopdrv/dev/autoseq/<n>/state` | pub | Auto Seq Ctl 채널 n 상태 |
| `bopdrv/dev/res/<group>/<index>` | pub/sub | 리소스 R/W |
| `bopdrv/dev/sys/state` | pub | 디바이스 종합 상태 |

---

## 2. Sequence 제어

### 2.1 `seq/cmd` 예제
```json
{ "op": "START" }
{ "op": "STOP" }
{ "op": "RESET" }
{ "op": "JUMP", "seq": 250 }
{ "op": "SET_RUN_MODE", "mode": "RUN" }
{ "op": "MANUAL", "cmd_id": 4097, "args": { "ch": 2, "value": 1.23 } }
```

> `SET_RUN_MODE`는 NVS만 변경되고, 적용은 **사용자가 명시적 재부팅** 시점에 이루어진다.

### 2.2 `seq/state` 예제
```json
{
  "ts": 123456789,
  "run_mode": "DESIGN",
  "state": 0,
  "seq": 100,
  "cmd_idx": 2,
  "last_err": 0
}
```

---

## 3. 설계파일 업로드 (4단계)

```json
// 1) begin
{ "size": 12345, "expect_crc32": 2712848124, "name": "program_A", "version": 1 }

// 2) chunk (반복; data_b64는 base64 인코딩된 원본 JSON 조각)
{ "seq": 0, "data_b64": "ewogICJ2ZXJzaW9..." }

// 3) end
{ "total_chunks": 14, "crc32": 2712848124 }

// 4) activate (NVS 저장만; RUN 전환은 별도)
{ "confirm": true }
```

---

## 4. PID 채널 cfg/state

### 4.1 `pid/<n>/cfg`
```json
{
  "enable": true,
  "input_adc": 3,
  "output_dac": 5,
  "sp": 12.50,
  "kp": 1.20, "ki": 0.05, "kd": 0.00,
  "out_min": 0.0, "out_max": 100.0,
  "sample_ms": 50,
  "direction": "DIRECT"
}
```

### 4.2 `pid/<n>/state`
```json
{ "ts": 12345, "en": true, "pv": 12.45, "sp": 12.50, "cv": 42.7, "err": 0.05, "in_adc": 3, "out_dac": 5 }
```

---

## 5. Auto Seq Ctl (2ch)

허용 액션: `PID_SP`, `PID_EN`, `SET_ERR`, `ALARM`  
금지 액션: 메인 `JUMP`, 메인 SeqNum 변경, 설계파일 수정

### 5.1 `autoseq/<n>/cfg`
```json
{
  "enable": true,
  "tick_ms": 100,
  "rules": [
    { "id": 1, "src_enum": 12, "low": 0.0, "high": 80.0,
      "on_out": [ { "op": "PID_SP", "ch": 0, "value": 8.0 } ] },
    { "id": 2, "src_enum": 14, "low": 0.0, "high": 200.0,
      "on_out": [ { "op": "SET_ERR", "code": 9210 } ] }
  ]
}
```

### 5.2 `autoseq/<n>/state`
```json
{ "ts": 12345, "en": true, "last_rule": 2, "fired_cnt": 17 }
```

---

## 6. Resource R/W (`res/<group>/<index>`)

| group | 의미 | 예 |
|---|---|---|
| `adc` | ADS1015 채널 (read-only) | `bopdrv/dev/res/adc/0` |
| `dac` | DAC7678 채널 | `bopdrv/dev/res/dac/2` |
| `di`  | Digital Input (read-only) | `bopdrv/dev/res/di/4` |
| `do`  | Digital Output | `bopdrv/dev/res/do/1` |
| `ntc` | NTC (read-only) | `bopdrv/dev/res/ntc/0` |
| `tc`  | MAX31856 (read-only) | `bopdrv/dev/res/tc/0` |
| `can` | CAN 슬롯 | `bopdrv/dev/res/can/0` |
| `cfg` | ConfigManager item | `bopdrv/dev/res/cfg/12` |
| `err` | ErrorCode slot | `bopdrv/dev/res/err/0` |
| `pid` | PID PV/SP/CV pseudo (idx=ch*3+subidx, sub 0=PV,1=SP,2=CV) | `bopdrv/dev/res/pid/2` |
| `sys` | 시스템 상태 슬롯 | `bopdrv/dev/res/sys/0` |

Read (디바이스가 publish):
```json
{ "ts": 12345, "v": 1.234, "u": "V" }
```
Write (sub):
```json
{ "v": 1.234 }
```
출력 불가 리소스에 write 시 `err` 슬롯에 `ERR_AUTOSEQ_ACTION_DENIED` 또는 `ERR_PID_MAP_INVALID` 등록.

---

## 7. 명령 ID Enum 그룹

| Range | 그룹 | 예 |
|---|---|---|
| `0x0000–0x0FFF` | `CMD_SEQ_*`     | `JUMP=0x0001`, `DELAY=0x0002`, `CMP=0x0003`, `NOP=0x0000`, `WAIT_UNTIL=0x0004`, `SET_ERR=0x0005`, `EMERGENCY=0x0006` |
| `0x1000–0x1FFF` | `CMD_MANUAL_*`  | `DAC_SET=0x1001`, `DO_SET=0x1002`, `ALL_OFF=0x1003`, `IO_SET=0x1004`, `RESET_ERR=0x1005` |
| `0x2000–0x2FFF` | `CMD_PID_*`     | `EN=0x2001`, `SP=0x2002`, `GAIN=0x2003`, `MAP=0x2004`, `LIMIT=0x2005` |
| `0x3000–0x3FFF` | `CMD_AUTOSEQ_*` | `EN=0x3001`, `RULE=0x3002` |

---

## 8. Comparator (CMP) 명령

### 8.1 명령 단위
```json
{
  "op": "CMP",
  "src_enum": 12,
  "low": 1.0, "high": 2.5,
  "expect": "SAME",
  "timeout_ms": 1000,
  "on_true": "NEXT",
  "on_false": "SKIP",
  "on_timeout_err": 9301
}
```

규칙:
- 분류: `value < low → LOW`, `low ≤ value ≤ high → SAME`, `value > high → HIGH`
- `expect=IN` ≡ SAME, `expect=OUT` ≡ LOW ∨ HIGH
- expect 일치 → true / 미일치 → false
- true → on_true, false → on_false (`NEXT` 또는 `SKIP`)
- timeout 초과 → on_timeout_err 등록 + Emergency 전환

### 8.2 설계파일 시퀀스 예제
```json
{
  "version": 1,
  "name": "demo_program",
  "crc32": 3735928559,
  "sequences": [
    {
      "seq": 100,
      "max_dwell_ms": 30000,
      "commands": [
        { "op": "SET_PID_MAP", "ch": 0, "in_adc": 3, "out_dac": 5 },
        { "op": "SET_PID_SP",  "ch": 0, "value": 8.0 },
        { "op": "SET_PID_EN",  "ch": 0, "enable": true },
        { "op": "DELAY", "ms": 500 },
        { "op": "CMP", "src_enum": 12, "low": 7.8, "high": 8.2,
          "expect": "SAME", "timeout_ms": 3000,
          "on_true": "NEXT", "on_false": "SKIP",
          "on_timeout_err": 9301 },
        { "op": "MANUAL", "cmd_id": 4112, "args": { "ch": 1, "state": true } },
        { "op": "JUMP", "seq": 200 }
      ]
    },
    {
      "seq": 200,
      "commands": [
        { "op": "SET_PID_EN", "ch": 0, "enable": false },
        { "op": "NOP" }
      ]
    }
  ],
  "emergency_override": {
    "seq": 9800,
    "commands": [
      { "op": "SET_PID_EN", "ch": 0, "enable": false },
      { "op": "SET_PID_EN", "ch": 1, "enable": false },
      { "op": "MANUAL", "cmd_id": 4099, "args": { "all_off": true } }
    ]
  }
}
```

---

## 9. Loop Guard / Timeout 기본값 (NVS 조정 가능)

| Key | 기본값 | 설명 |
|---|---|---|
| `lg_jump`   | 1000   | SeqNum JUMP 누적 횟수 한도 |
| `lg_dwell`  | 60000  | SeqNum 1개 체류 max(ms) |

위반 시 → `ERR_SEQ_LOOPGUARD` / `ERR_SEQ_DWELL` 등록 후 Emergency.

---

## 10. ErrorCode 영역

| Code | 의미 |
|---|---|
| 9100 | `ERR_PROG_MISSING` |
| 9101 | `ERR_PROG_CRC` |
| 9102 | `ERR_PROG_VERSION` |
| 9103 | `ERR_PROG_TOO_LARGE` |
| 9104 | `ERR_PROG_PARSE` |
| 9105 | `ERR_PROG_NVS` |
| 9200 | `ERR_SEQ_TIMEOUT` |
| 9201 | `ERR_SEQ_DWELL` |
| 9202 | `ERR_SEQ_LOOPGUARD` |
| 9203 | `ERR_SEQ_JUMP_INVALID` |
| 9301 | `ERR_CMP_TIMEOUT` |
| 9302 | `ERR_CMP_SRC_INVALID` |
| 9401 | `ERR_PID_MAP_INVALID` |
| 9402 | `ERR_PID_CFG_INVALID` |
| 9501 | `ERR_AUTOSEQ_RULE` |
| 9502 | `ERR_AUTOSEQ_ACTION_DENIED` |

---

## 11. 상태 머신 요약

```
BOOT
 └─ SeqNum=0
    ├─ init(1..99) OK ──> IDLE
    └─ init fail   ───> FAULT(9900~)
 └─ run_mode==RUN && program 유효 ──> RUNNING(>=100)
 └─ 그 외 ────────────> DESIGN (외부 manual 수신)

RUNNING
 ├─ 순차/JUMP/CMP 분기
 ├─ Timeout/Dwell/LoopGuard ──> EMERGENCY(9800~)
 └─ E-Stop/Safety ────────────> EMERGENCY

EMERGENCY → 내장 또는 override 시퀀스 실행 → IDLE 또는 FAULT
```
