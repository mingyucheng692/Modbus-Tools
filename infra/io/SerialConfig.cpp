// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "SerialConfig.h"
#include <QCoreApplication>
#include <array>

namespace io {

namespace {

struct ParityEntry {
    QSerialPort::Parity value;
    QLatin1StringView key;
    char shortChar;
};

constexpr std::array<ParityEntry, 5> kParityTable = {{
    {QSerialPort::NoParity,    QLatin1StringView(serial_keys::kParityNone),  'N'},
    {QSerialPort::EvenParity,  QLatin1StringView(serial_keys::kParityEven),  'E'},
    {QSerialPort::OddParity,   QLatin1StringView(serial_keys::kParityOdd),   'O'},
    {QSerialPort::SpaceParity, QLatin1StringView(serial_keys::kParitySpace), 'S'},
    {QSerialPort::MarkParity,  QLatin1StringView(serial_keys::kParityMark),  'M'},
}};

struct StopBitsEntry {
    QSerialPort::StopBits value;
    QLatin1StringView text;
};

// QSerialPort represents 1, 2, and 1.5 stop bits as 1, 2, and 3 respectively.
constexpr std::array<StopBitsEntry, 3> kStopBitsTable = {{
    {QSerialPort::OneStop,        QLatin1StringView("1")},
    {QSerialPort::OneAndHalfStop, QLatin1StringView("1.5")},
    {QSerialPort::TwoStop,        QLatin1StringView("2")},
}};

struct FlowControlEntry {
    QSerialPort::FlowControl value;
    QLatin1StringView key;
    QLatin1StringView display;
};

constexpr std::array<FlowControlEntry, 3> kFlowControlTable = {{
    {QSerialPort::NoFlowControl,   QLatin1StringView(serial_keys::kFlowNone),    QLatin1StringView("None")},
    {QSerialPort::HardwareControl, QLatin1StringView(serial_keys::kFlowRtsCts),  QLatin1StringView("RTS/CTS")},
    {QSerialPort::SoftwareControl, QLatin1StringView(serial_keys::kFlowXonXoff), QLatin1StringView("XON/XOFF")},
}};

constexpr std::array<qint32, 11> kStandardBaudRates = {
    1200, 2400, 4800, 9600, 19200, 38400, 57600,
    115200, 230400, 460800, 921600
};

bool failValidation(QString* errorOut, const QString& message)
{
    if (errorOut) {
        *errorOut = message;
    }
    return false;
}

} // namespace

bool isValidBaudRate(qint32 baudRate) noexcept
{
    for (const qint32 candidate : kStandardBaudRates) {
        if (candidate == baudRate) {
            return true;
        }
    }
    return false;
}

bool isValidDataBits(int dataBits) noexcept
{
    return dataBits >= 5 && dataBits <= 8;
}

bool isValidStopBits(int stopBits) noexcept
{
    for (const auto& entry : kStopBitsTable) {
        if (static_cast<int>(entry.value) == stopBits) {
            return true;
        }
    }
    return false;
}

bool isValidParity(QSerialPort::Parity parity) noexcept
{
    for (const auto& entry : kParityTable) {
        if (entry.value == parity) {
            return true;
        }
    }
    return false;
}

bool isValidFlowControl(QSerialPort::FlowControl flowControl) noexcept
{
    for (const auto& entry : kFlowControlTable) {
        if (entry.value == flowControl) {
            return true;
        }
    }
    return false;
}

QSerialPort::Parity parityFromInt(int value) noexcept
{
    for (const auto& entry : kParityTable) {
        if (static_cast<int>(entry.value) == value) {
            return entry.value;
        }
    }
    return QSerialPort::NoParity;
}

QSerialPort::Parity parityFromKey(QStringView key) noexcept
{
    for (const auto& entry : kParityTable) {
        if (key == entry.key) {
            return entry.value;
        }
    }
    return QSerialPort::NoParity;
}

QLatin1StringView parityToKey(QSerialPort::Parity parity) noexcept
{
    for (const auto& entry : kParityTable) {
        if (entry.value == parity) {
            return entry.key;
        }
    }
    return kParityTable[0].key;
}

QChar parityToShortChar(QSerialPort::Parity parity) noexcept
{
    for (const auto& entry : kParityTable) {
        if (entry.value == parity) {
            return QLatin1Char(entry.shortChar);
        }
    }
    return QLatin1Char(kParityTable[0].shortChar);
}

QSerialPort::StopBits stopBitsFromString(QStringView text) noexcept
{
    for (const auto& entry : kStopBitsTable) {
        if (text == entry.text) {
            return entry.value;
        }
    }
    return QSerialPort::OneStop;
}

QString stopBitsToString(int stopBits)
{
    for (const auto& entry : kStopBitsTable) {
        if (static_cast<int>(entry.value) == stopBits) {
            return QString::fromLatin1(entry.text);
        }
    }
    return QString::fromLatin1(kStopBitsTable[0].text);
}

QSerialPort::FlowControl flowControlFromKey(QStringView key) noexcept
{
    for (const auto& entry : kFlowControlTable) {
        if (key == entry.key) {
            return entry.value;
        }
    }
    return QSerialPort::NoFlowControl;
}

QLatin1StringView flowControlToKey(QSerialPort::FlowControl flowControl) noexcept
{
    for (const auto& entry : kFlowControlTable) {
        if (entry.value == flowControl) {
            return entry.key;
        }
    }
    return kFlowControlTable[0].key;
}

QString flowControlToDisplayString(QSerialPort::FlowControl flowControl)
{
    for (const auto& entry : kFlowControlTable) {
        if (entry.value == flowControl) {
            return QString::fromLatin1(entry.display);
        }
    }
    return QString::fromLatin1(kFlowControlTable[0].display);
}

bool SerialConfig::isValid(QString* errorOut) const
{
    if (portName.trimmed().isEmpty()) {
        return failValidation(errorOut,
            QCoreApplication::translate("SerialConfig", "Port name is empty"));
    }
    if (!isValidBaudRate(baudRate)) {
        return failValidation(errorOut,
            QCoreApplication::translate("SerialConfig", "Unsupported baud rate: %1").arg(baudRate));
    }
    if (!isValidDataBits(dataBits)) {
        return failValidation(errorOut,
            QCoreApplication::translate("SerialConfig",
                "Invalid data bits: %1 (expected 5, 6, 7, or 8)").arg(dataBits));
    }
    if (!isValidStopBits(stopBits)) {
        return failValidation(errorOut,
            QCoreApplication::translate("SerialConfig",
                "Invalid stop bits: %1 (expected 1, 1.5, or 2)").arg(stopBits));
    }
    if (!isValidParity(parity)) {
        return failValidation(errorOut,
            QCoreApplication::translate("SerialConfig",
                "Unsupported parity setting: %1").arg(static_cast<int>(parity)));
    }
    if (!isValidFlowControl(flowControl)) {
        return failValidation(errorOut,
            QCoreApplication::translate("SerialConfig",
                "Unsupported flow control setting: %1").arg(static_cast<int>(flowControl)));
    }
    return true;
}

} // namespace io
