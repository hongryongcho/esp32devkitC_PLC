# esp32devkitC_PLCmode

`esp32devkitC` 에서 분기된 **PLC 모드 펌웨어**.
외부 PLC가 MQTT로 장비를 제어하고, 로컬 펌웨어는 다음 3개의 모듈만 제공한다.

1. **Sequence Engine** (1ch, SeqNum 0..9999)
2. **PID Controller** (2ch, ADC→DAC 동적 매핑)
3. **Auto Seq Ctl** (2ch, 모니터링 전용 + 제한된 액션)

## 핵심 문서
- [MQTT_PLC_COMMAND_PROTOCOL.md](MQTT_PLC_COMMAND_PROTOCOL.md) — 토픽 / 페이로드 / 명령 ID / 예제
- [AGENTS.md](AGENTS.md) — 워크스페이스 원칙 (승계)
- [UART_COMMAND_PROTOCOL.md](UART_COMMAND_PROTOCOL.md), [UART_RECIPE_JSON_PROTOCOL.md](UART_RECIPE_JSON_PROTOCOL.md) — 승계
- [ALGORITHM_FLOWCHART.md](ALGORITHM_FLOWCHART.md), [Algorithm_Ignition.md](Algorithm_Ignition.md) — 사양 승계
- [ENUM_BASED_REFACTORING.md](ENUM_BASED_REFACTORING.md), [NTC_THERMISTOR_INTEGRATION.md](NTC_THERMISTOR_INTEGRATION.md) — 승계

## 빌드
```powershell
platformio run
platformio run --target upload
platformio device monitor
```

## 운영 모드
- **DESIGN**: 외부 MQTT manual 명령으로 시퀀스 직접 구동.
- **RUN**: NVS 저장 설계파일을 단독 실행, MQTT 끊김에도 진행.
- 전환: `seq/cmd { "op": "SET_RUN_MODE", "mode": "RUN" }` → **명시적 reboot** 후 적용.

## 폴더 구조
```
esp32devkitC_PLCmode/
├── platformio.ini             # env: esp32dev_plc
├── MQTT_PLC_COMMAND_PROTOCOL.md
├── src/
│   ├── main.cpp               # FreeRTOS tasks entry
│   ├── main.h                 # 승계 typedef/extern
│   ├── SequenceEngine.{h,cpp}
│   ├── ProgramFile.{h,cpp}    # NVS 16KB JSON, CRC32
│   ├── CommandRegistry.{h,cpp}
│   ├── ResourceIndex.{h,cpp}
│   ├── PidController.{h,cpp}      # 2ch
│   ├── AutoSeqController.{h,cpp}  # 2ch
│   ├── ErrorCode.h                # 확장
│   ├── MQTTService.{h,cpp}        # PLC 토픽, buffer 1024B
│   └── (ADS1015/DAC7678/IOBoard/IOExpander/CAN/Config/WiFi/Time/Safety 드라이버 승계)
└── .vscode/settings.json
```

## 스캐폴드 메모 (TODO)
- `SequenceEngine::executeCurrentCommand()` 의 JSON 파싱/실행
- `ResourceIndex::read/writeResource()` 의 실제 드라이버 연결
- `prog/upload/chunk` 의 base64 decode
- AutoSeq 룰 NVS 영속화
- WiFi/MQTT 연결 정보의 `ConfigManager` 연동
