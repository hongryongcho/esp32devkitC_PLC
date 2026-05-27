// UART configuration command handler.
//
// Replaces the legacy WebServer/AP-config UI. All WiFi / MQTT
// provisioning is now done over the USB-Serial console.
//
// Frame format:    ba+<cmd>=<arg1>[,<arg2>...]\n
// Terminator:      CR, LF, or CRLF
// Case:            command keyword lowercase; values verbatim
//
// Supported commands:
//   ba+wificfg=ssid,<name>            set WiFi SSID
//   ba+wificfg=pass,<password>        set WiFi password
//   ba+mqttcfg=server,<host>          set MQTT broker host
//   ba+mqttcfg=port,<n>               set MQTT broker port
//   ba+mqttcfg=id,<id>                set MQTT username
//   ba+mqttcfg=pass,<password>        set MQTT password
//   ba+mqttcfg=client,<id>            set MQTT client id
//   ba+mqttcfg=mode,<M|P|E>           set log mode char
//   ba+mqttcfg=devno,<0-999>          set device number
//   ba+netsave                        persist + auto-derive BAGO topics
//   ba+netinfo                        print current config + IP
//   ba+reboot                         ESP.restart()
//
// All responses are printed as plain text starting with "[CFG] ".
#pragma once

namespace plc {

// Polls Serial input and processes one line per call when terminator
// arrives. Non-blocking. Call from main loop.
void uartConfigPoll();

}  // namespace plc
