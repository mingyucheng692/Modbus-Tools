// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>
#include <cstdint>
#include "Config.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "modbus/base/ModbusConfig.h"
#include "modbus/base/ModbusFrame.h"

namespace modbus::analyzer::frame_builder {

struct FrameBuildRequest {
    base::ModbusMode protocol = base::ModbusMode::RTU;
    QString slaveIdText;
    base::FunctionCode functionCode = base::FunctionCode::ReadHoldingRegisters;
    address::AddressBase addressBase = address::AddressBase::Offset0Based;
    QString startAddressText;
    int quantity = 2;
    QString writeDataText;
    int dataFormatIndex = 0;
};

struct FrameFieldRow {
    QString field;
    QString hex;
    QString description;
};

struct FrameBuildOutput {
    bool isValid = false;
    QString errorMessage;
    QByteArray adu;
    QString spacedHex;
    QVector<FrameFieldRow> fieldRows;
};

struct FunctionFormRules {
    bool showQuantity = true;
    int minQuantity = 1;
    int maxQuantity = config::Modbus::kMaxReadQuantity;
    bool showWriteData = false;
};

[[nodiscard]] FunctionFormRules evaluateFormRules(base::FunctionCode fc) noexcept;
[[nodiscard]] QString formatFunctionCodeName(base::FunctionCode fc);
[[nodiscard]] FrameBuildOutput buildFrame(const FrameBuildRequest& request);
[[nodiscard]] QString formatHexCopy(const QByteArray& adu, base::ModbusMode protocol, bool spaced);
[[nodiscard]] QString formatCArrayCopy(const QByteArray& adu, base::ModbusMode protocol);

} // namespace modbus::analyzer::frame_builder
