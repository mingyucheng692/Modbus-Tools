// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "core/Config.h"
#include <QChar>
#include <QLatin1StringView>
#include <QSerialPort>
#include <QString>
#include <QStringView>

namespace io {

namespace serial_keys {
inline constexpr char kParityNone[]  = "none";
inline constexpr char kParityEven[]  = "even";
inline constexpr char kParityOdd[]   = "odd";
inline constexpr char kParitySpace[] = "space";
inline constexpr char kParityMark[]  = "mark";

inline constexpr char kFlowNone[]    = "none";
inline constexpr char kFlowRtsCts[]  = "rts_cts";
inline constexpr char kFlowXonXoff[] = "xon_xoff";
} // namespace serial_keys

struct SerialConfig {
    QString portName;
    qint32 baudRate = config::Serial::kDefaultBaudRate;
    int dataBits = config::Serial::kDefaultDataBits;
    int stopBits = config::Serial::kDefaultStopBits;
    QSerialPort::Parity parity = QSerialPort::NoParity;
    QSerialPort::FlowControl flowControl = QSerialPort::NoFlowControl;

    [[nodiscard]] bool isValid(QString* errorOut = nullptr) const;
};

// Centralized serial parameter validation and bidirectional mappings shared by infra, core, and ui.
[[nodiscard]] bool isValidBaudRate(qint32 baudRate) noexcept;
[[nodiscard]] bool isValidDataBits(int dataBits) noexcept;
[[nodiscard]] bool isValidStopBits(int stopBits) noexcept;
[[nodiscard]] bool isValidParity(QSerialPort::Parity parity) noexcept;
[[nodiscard]] bool isValidFlowControl(QSerialPort::FlowControl flowControl) noexcept;

[[nodiscard]] QSerialPort::Parity parityFromInt(int value) noexcept;
[[nodiscard]] QSerialPort::Parity parityFromKey(QStringView key) noexcept;
[[nodiscard]] QLatin1StringView parityToKey(QSerialPort::Parity parity) noexcept;
[[nodiscard]] QChar parityToShortChar(QSerialPort::Parity parity) noexcept;

[[nodiscard]] QSerialPort::StopBits stopBitsFromString(QStringView text) noexcept;
[[nodiscard]] QString stopBitsToString(int stopBits);

[[nodiscard]] QSerialPort::FlowControl flowControlFromKey(QStringView key) noexcept;
[[nodiscard]] QLatin1StringView flowControlToKey(QSerialPort::FlowControl flowControl) noexcept;
[[nodiscard]] QString flowControlToDisplayString(QSerialPort::FlowControl flowControl);

} // namespace io
