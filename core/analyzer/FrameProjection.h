// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>
#include "analyzer/AnalyzerCommon.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/parser/ModbusFrameParser.h"

namespace modbus::analyzer {

// Role: Pure POD tree node for protocol structure dissection rendering.
// Thread-safety: Value semantics; thread-safe per instance.
// Ownership: Value type.
struct StructureNode {
    QString field;
    QString value;
    QString description;
    QVector<StructureNode> children;
};

// Role: Pure POD projection of a decoded register or coil row.
// Thread-safety: Value semantics; thread-safe per instance.
// Ownership: Value type.
struct DecodedRegisterRow {
    uint16_t address = 0;
    QString displayAddress;
    QString hexText;
    QString decimalText;
    QString binaryText;
    bool isBool = false;
    bool isSubordinate = false;
    QString typeText;
    int typeUserRole = -1;
    QString defaultTypeText;
    QString scaleText;
    QString valueText;
    QString descriptionText;
    QString tooltipText;
    bool hasCustomType = false;
    bool hasCustomScale = false;
};

// Role: Pure POD summary projection for a parsed Modbus frame.
// Thread-safety: Value semantics; thread-safe per instance.
// Ownership: Value type.
struct FrameSummaryData {
    bool valid = false;
    bool isLive = false;
    bool isException = false;
    bool hasWarnings = false;
    bool addressFromPdu = false;
    QString protocolText;
    QString unitText;
    QString functionText;
    QString typeText;
    QString payloadSummaryText;
    QString checksumText;
    QString statusLineText;
};

[[nodiscard]] StructureNode buildFrameStructureTree(const modbus::parser::ParseResult& result,
                                                    bool isLiveMode);

[[nodiscard]] FrameSummaryData buildFrameSummary(const modbus::parser::ParseResult& result,
                                                 bool isLiveMode);

[[nodiscard]] QVector<DecodedRegisterRow> buildDecodedRegisterRows(
    const modbus::parser::ParseResult& result,
    RegisterDataType globalType,
    modbus::base::RegisterOrder order,
    modbus::address::AddressBase addressBase,
    const QMap<uint16_t, DataMetadata>& metadata);

[[nodiscard]] QMap<uint16_t, DataMetadata> applyBatchRegisterType(
    QMap<uint16_t, DataMetadata> metadata,
    const QVector<uint16_t>& rowAddresses,
    const QVector<int>& selectedRowsSorted,
    RegisterDataType targetType);

[[nodiscard]] QMap<uint16_t, DataMetadata> resetSelectedRegisterTypes(
    QMap<uint16_t, DataMetadata> metadata,
    const QVector<uint16_t>& rowAddresses,
    const QVector<int>& selectedRowsSorted,
    const QVector<bool>& rowEditable);

[[nodiscard]] QStringList buildDecodedCsvLines(const QStringList& headers,
                                               const QVector<QStringList>& cellRows);

} // namespace modbus::analyzer
