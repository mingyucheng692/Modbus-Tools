// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QLatin1StringView>
#include <QString>
#include <QStringView>

namespace core::common::settings_keys {

namespace groups {
inline constexpr char kSerial[]               = "serial";
inline constexpr char kSerialTraffic[]        = "serial/traffic";
inline constexpr char kSerialInput[]          = "serial/input";
inline constexpr char kModbusTcp[]            = "modbus/tcp";
inline constexpr char kModbusRtuSerial[]      = "modbus/rtu/serial";
inline constexpr char kModbusAsciiSerial[]    = "modbus/ascii/serial";
inline constexpr char kNetworkClient[]        = "network/client";
inline constexpr char kNetworkClientTraffic[] = "network/client/traffic";
inline constexpr char kNetworkClientInput[]   = "network/client/input";
inline constexpr char kNetworkServer[]        = "network/server";
inline constexpr char kNetworkServerTraffic[] = "network/server/traffic";
inline constexpr char kNetworkServerInput[]   = "network/server/input";
inline constexpr char kNetworkUdp[]           = "network/udp";
inline constexpr char kNetworkUdpTraffic[]    = "network/udp/traffic";
inline constexpr char kNetworkUdpInput[]      = "network/udp/input";
} // namespace groups

namespace suffixes {
inline constexpr char kDisplayMode[]         = "displayMode";
inline constexpr char kTimestampFormat[]     = "timestampFormat";
inline constexpr char kRxEncoding[]          = "rxEncoding";
inline constexpr char kFilterPreset[]        = "filterPreset";
inline constexpr char kAutoScroll[]          = "autoScroll";
inline constexpr char kFormat[]              = "format";
inline constexpr char kIntervalMs[]          = "intervalMs";
inline constexpr char kAutoSend[]            = "autoSend";
inline constexpr char kLineEnding[]          = "lineEnding";
inline constexpr char kEncoding[]            = "encoding";
inline constexpr char kSendHistory[]         = "sendHistory";
inline constexpr char kSendHistoryV2[]       = "sendHistoryV2";
inline constexpr char kIp[]                  = "ip";
inline constexpr char kPort[]                = "port";
inline constexpr char kPortName[]            = "portName";
inline constexpr char kRemoteIp[]            = "remoteIp";
inline constexpr char kRemotePort[]          = "remotePort";
inline constexpr char kBaudRate[]            = "baudRate";
inline constexpr char kDataBits[]            = "dataBits";
inline constexpr char kParity[]              = "parity";
inline constexpr char kStopBits[]            = "stopBits";
inline constexpr char kFlowControl[]         = "flowControl";
inline constexpr char kConnectionCollapsed[] = "ui/connectionSettingsCollapsed";
inline constexpr char kInputCollapsed[]      = "ui/inputCollapsed";

// Read-only legacy migration keys; not written by current code.
inline constexpr char kLegacyShowTx[]        = "showTx";
inline constexpr char kLegacyShowRx[]        = "showRx";
inline constexpr char kLegacyShowSys[]       = "showSys";
} // namespace suffixes

[[nodiscard]] inline QString makeKey(QStringView group, QLatin1StringView suffix) {
    return QStringLiteral("%1/%2").arg(group, suffix);
}

[[nodiscard]] inline QString makeKey(QLatin1StringView group, QLatin1StringView suffix) {
    return QStringLiteral("%1/%2").arg(group, suffix);
}

namespace legacy {
// Read-only legacy migration keys; not written by current code.
inline constexpr char kAppUpdateCheckFrequency[] = "app/updateCheckFrequency";
} // namespace legacy

inline constexpr char kAppLanguage[] = "app/language";
inline constexpr char kAppThemeMode[] = "app/themeMode";
inline constexpr char kAppNavigationCollapsed[] = "app/navigationCollapsed";
inline constexpr char kAppUpdateAutoCheck[] = "app/autoCheckUpdate";
inline constexpr char kAppUpdateChannel[] = "app/updateChannel";
inline constexpr char kAppUpdateLastCheckUtc[] = "app/updateLastCheckUtc";
inline constexpr char kAppDisclaimerAccepted[] = "app/disclaimerAccepted";
inline constexpr char kAppMainWindowGeometry[] = "app/mainWindowGeometry";
inline constexpr char kAppMainWindowState[] = "app/mainWindowState";
inline constexpr char kLoggingLevel[] = "Logging/Level";

inline constexpr char kModbusTimeoutMs[] = "modbus/timeoutMs";
inline constexpr char kModbusRetryCount[] = "modbus/retryCount";
inline constexpr char kModbusRetryIntervalMs[] = "modbus/retryIntervalMs";
inline constexpr char kModbusRetryEnabled[] = "modbus/retryEnabled";
inline constexpr char kModbusAddressBase[] = "modbus/addressBase";
inline constexpr char kModbusUnresponsiveThreshold[] = "modbus/unresponsiveThreshold";
inline constexpr char kModbusPollFrameSampleRate[] = "modbus/pollFrameSampleRate";
inline constexpr char kModbusProtocol[] = "modbus/protocol";

inline constexpr char kFrameAnalyzerStartAddr[] = "frame_analyzer/startAddr";
// Key string "decodeMode" is preserved for config.ini compatibility.
inline constexpr char kFrameAnalyzerDecodeType[] = "frame_analyzer/decodeMode";
inline constexpr char kFrameAnalyzerRegisterOrder[] = "frame_analyzer/registerOrder";
inline constexpr char kFrameAnalyzerHistoryCollapsed[] = "frame_analyzer/historyCollapsed";

inline constexpr char kModbusTcpIp[] = "modbus/tcp/ip";
inline constexpr char kModbusTcpPort[] = "modbus/tcp/port";
inline constexpr char kModbusTcpConnectionCollapsed[] = "modbus/tcp/ui/connectionSettingsCollapsed";

inline constexpr char kModbusRtuBaudRate[] = "modbus/rtu/serial/baudRate";
inline constexpr char kModbusRtuDataBits[] = "modbus/rtu/serial/dataBits";
inline constexpr char kModbusRtuParity[] = "modbus/rtu/serial/parity";
inline constexpr char kModbusRtuStopBits[] = "modbus/rtu/serial/stopBits";
inline constexpr char kModbusRtuPortName[] = "modbus/rtu/serial/portName";
inline constexpr char kModbusRtuConnectionCollapsed[] = "modbus/rtu/serial/ui/connectionSettingsCollapsed";

// Network Page canonical keys.
inline constexpr char kNetworkProtocol[] = "network/protocol";
inline constexpr char kNetworkClientIp[] = "network/client/ip";
inline constexpr char kNetworkClientPort[] = "network/client/port";
inline constexpr char kNetworkClientConnectionCollapsed[] = "network/client/ui/connectionSettingsCollapsed";
inline constexpr char kNetworkClientTrafficAutoScroll[] = "network/client/traffic/autoScroll";
inline constexpr char kNetworkClientInputFormat[] = "network/client/input/format";
inline constexpr char kNetworkClientInputIntervalMs[] = "network/client/input/intervalMs";
inline constexpr char kNetworkClientInputCollapsed[] = "network/client/ui/inputCollapsed";
inline constexpr char kNetworkUdpRemoteIp[] = "network/udp/remoteIp";
inline constexpr char kNetworkUdpRemotePort[] = "network/udp/remotePort";

// Serial Page canonical keys.
inline constexpr char kSerialBaudRate[] = "serial/baudRate";
inline constexpr char kSerialDataBits[] = "serial/dataBits";
inline constexpr char kSerialParity[] = "serial/parity";
inline constexpr char kSerialStopBits[] = "serial/stopBits";
inline constexpr char kSerialPortName[] = "serial/portName";
inline constexpr char kSerialConnectionCollapsed[] = "serial/ui/connectionSettingsCollapsed";
inline constexpr char kSerialTrafficAutoScroll[] = "serial/traffic/autoScroll";
inline constexpr char kSerialInputFormat[] = "serial/input/format";
inline constexpr char kSerialInputIntervalMs[] = "serial/input/intervalMs";
inline constexpr char kSerialInputCollapsed[] = "serial/ui/inputCollapsed";
inline constexpr char kSerialDtr[] = "serial/dtr";
inline constexpr char kSerialRts[] = "serial/rts";

// Modbus ASCII mode — canonical keys (symmetric with RTU).
inline constexpr char kModbusAsciiBaudRate[] = "modbus/ascii/serial/baudRate";
inline constexpr char kModbusAsciiDataBits[] = "modbus/ascii/serial/dataBits";
inline constexpr char kModbusAsciiParity[] = "modbus/ascii/serial/parity";
inline constexpr char kModbusAsciiStopBits[] = "modbus/ascii/serial/stopBits";
inline constexpr char kModbusAsciiFlowControl[] = "modbus/ascii/serial/flowControl";
inline constexpr char kModbusAsciiPortName[] = "modbus/ascii/serial/portName";
inline constexpr char kModbusAsciiConnectionCollapsed[] = "modbus/ascii/serial/ui/connectionSettingsCollapsed";

// Modbus Workbench settings keys.
inline constexpr char kModbusWorkbenchMode[] = "modbus/workbench/mode";
inline constexpr char kModbusWorkbenchSlaveId[] = "modbus/workbench/slaveId";
inline constexpr char kModbusWorkbenchFunctionCode[] = "modbus/workbench/functionCode";
inline constexpr char kModbusWorkbenchStartAddress[] = "modbus/workbench/startAddress";
inline constexpr char kModbusWorkbenchQuantity[] = "modbus/workbench/quantity";
inline constexpr char kModbusWorkbenchRadix[] = "modbus/workbench/radix";
inline constexpr char kModbusWorkbenchDataRadix[] = "modbus/workbench/dataRadix";
inline constexpr char kModbusWorkbenchPollIntervalMs[] = "modbus/workbench/pollIntervalMs";
inline constexpr char kModbusWorkbenchFc05Value[] = "modbus/workbench/fc05Value";
inline constexpr char kModbusWorkbenchFc06Value[] = "modbus/workbench/fc06Value";
inline constexpr char kModbusWorkbenchFc0fValue[] = "modbus/workbench/fc0fValue";
inline constexpr char kModbusWorkbenchFc10Value[] = "modbus/workbench/fc10Value";
inline constexpr char kModbusWorkbenchRawText[] = "modbus/workbench/rawText";

inline constexpr char kModbusBuilderProtocol[] = "tools/builder/protocol";
inline constexpr char kModbusBuilderSlaveId[] = "tools/builder/slaveId";
inline constexpr char kModbusBuilderFunctionCode[] = "tools/builder/functionCode";
inline constexpr char kModbusBuilderStartAddress[] = "tools/builder/startAddress";
inline constexpr char kModbusBuilderQuantity[] = "tools/builder/quantity";
inline constexpr char kModbusBuilderWriteData[] = "tools/builder/writeData";
inline constexpr char kModbusBuilderDataFormat[] = "tools/builder/dataFormat";

}
