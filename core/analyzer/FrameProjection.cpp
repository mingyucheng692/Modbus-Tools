// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FrameProjection.h"
#include "AnalyzerExporter.h"
#include "ValueFormatter.h"
#include "common/HexFormat.h"
#include "modbus/base/ModbusEndianCodec.h"
#include "modbus/base/ModbusProtocolChecks.h"
#include "modbus/base/RegisterValueDecoder.h"
#include <QCoreApplication>
#include <cmath>

namespace modbus::analyzer {

namespace {

using modbus::parser::FrameType;
using modbus::parser::ParseResult;
using modbus::parser::ProtocolType;

QString trProj(const char* text) {
    return QCoreApplication::translate("modbus::analyzer::FrameProjection", text);
}

QString formatByteHex(const QByteArray& data) {
    return data.isEmpty() ? QStringLiteral("(empty)")
                          : ::core::common::hex::hexSpaced(data);
}

QString joinUniqueDescriptions(std::initializer_list<QString> parts) {
    QStringList uniqueParts;
    for (const QString& part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty() && !uniqueParts.contains(trimmed)) {
            uniqueParts << trimmed;
        }
    }
    return uniqueParts.join(QStringLiteral(" | "));
}

QString protocolDisplayText(ProtocolType protocol) {
    switch (protocol) {
    case ProtocolType::Tcp:
        return trProj("TCP");
    case ProtocolType::Rtu:
        return trProj("RTU");
    case ProtocolType::Ascii:
        return trProj("ASCII");
    default:
        return trProj("Unknown");
    }
}

QString frameTypeDisplayText(FrameType type) {
    switch (type) {
    case FrameType::Request:
        return trProj("Request");
    case FrameType::Response:
        return trProj("Response");
    case FrameType::Exception:
        return trProj("Exception");
    default:
        return trProj("Unknown");
    }
}

StructureNode makeNode(const QString& field,
                       const QString& value,
                       const QString& description = QString()) {
    return StructureNode{field, value, description, {}};
}

void appendTcpHeaderNodes(StructureNode& root, const ParseResult& result) {
    StructureNode mbap = makeNode(
        trProj("MBAP Header"),
        formatByteHex(result.rawFrame.left(7)),
        trProj("Transaction + Protocol + Length + Unit ID"));
    mbap.children.append(makeNode(
        trProj("Transaction ID"),
        QStringLiteral("%1 (%2)").arg(result.transactionId).arg(formatByteHex(result.rawFrame.mid(0, 2))),
        trProj("Request/response correlation ID")));
    mbap.children.append(makeNode(
        trProj("Protocol ID"),
        QStringLiteral("%1 (%2)").arg(result.protocolId).arg(formatByteHex(result.rawFrame.mid(2, 2))),
        trProj("Modbus TCP protocol identifier")));
    mbap.children.append(makeNode(
        trProj("Length"),
        QStringLiteral("%1 (%2)").arg(result.length).arg(formatByteHex(result.rawFrame.mid(4, 2))),
        trProj("Remaining bytes after this field")));
    mbap.children.append(makeNode(
        trProj("Unit ID"),
        QStringLiteral("%1 (%2)").arg(result.slaveId).arg(formatByteHex(result.rawFrame.mid(6, 1))),
        trProj("Target slave / unit address")));
    root.children.append(std::move(mbap));
}

void appendTransportHeaderNodes(StructureNode& root,
                                const ParseResult& result,
                                const modbus::base::AsciiAduFields& asciiFields) {
    if (result.protocol == ProtocolType::Tcp) {
        appendTcpHeaderNodes(root, result);
        return;
    }
    if (result.protocol == ProtocolType::Ascii) {
        root.children.append(makeNode(
            trProj("Slave ID"),
            QStringLiteral("%1 (%2)").arg(result.slaveId).arg(formatByteHex(asciiFields.binaryAdu.mid(0, 1))),
            trProj("Target slave address")));
        root.children.append(makeNode(
            trProj("ASCII Start"),
            formatByteHex(result.rawFrame.left(1)),
            trProj("Start delimiter ':'")));
        root.children.append(makeNode(
            trProj("ASCII Payload"),
            QString::fromLatin1(result.rawFrame.mid(1, qMax(0, result.rawFrame.size() - 3))),
            trProj("ASCII hex payload before CRLF")));
        return;
    }
    root.children.append(makeNode(
        trProj("Slave ID"),
        QStringLiteral("%1 (%2)").arg(result.slaveId).arg(formatByteHex(result.rawFrame.mid(0, 1))),
        trProj("Target slave address")));
}

void appendTrailerNodes(StructureNode& root,
                        const ParseResult& result,
                        const modbus::base::AsciiAduFields& asciiFields,
                        bool hasAsciiFields) {
    if (result.protocol == ProtocolType::Rtu) {
        QString crcDesc = result.checksumValid ? trProj("CRC valid") : trProj("CRC invalid");
        if (!result.checksumValid) {
            crcDesc = joinUniqueDescriptions({
                crcDesc,
                trProj("Expected 0x%1").arg(QString::number(result.calculatedChecksum, 16).toUpper())
            });
        }
        root.children.append(makeNode(
            trProj("CRC16"),
            QStringLiteral("%1 (%2)")
                .arg(QStringLiteral("0x%1").arg(::core::common::hex::hexPadded(result.checksum, 4)))
                .arg(formatByteHex(result.rawFrame.right(2))),
            crcDesc));
    } else if (result.protocol == ProtocolType::Ascii) {
        const QString rawLrc = hasAsciiFields ? formatByteHex(asciiFields.binaryAdu.right(1))
                                              : QStringLiteral("(n/a)");
        root.children.append(makeNode(
            trProj("LRC"),
            QStringLiteral("%1 (%2)")
                .arg(QStringLiteral("0x%1").arg(::core::common::hex::hexPadded(result.checksum, 2)))
                .arg(rawLrc),
            result.checksumValid ? trProj("LRC valid") : trProj("LRC invalid")));
        root.children.append(makeNode(
            trProj("CRLF"),
            formatByteHex(result.rawFrame.right(2)),
            trProj("ASCII frame terminator")));
    }
}

void appendPduAndTrailerNodes(StructureNode& root,
                              const ParseResult& result,
                              const QString& typeText,
                              const modbus::base::AsciiAduFields& asciiFields,
                              bool hasAsciiFields) {
    const bool isTcp = result.protocol == ProtocolType::Tcp;
    const QByteArray pduBytes = isTcp
        ? result.rawFrame.mid(7, qMax(0, result.rawFrame.size() - 7))
        : (result.protocol == ProtocolType::Ascii && hasAsciiFields
               ? asciiFields.binaryAdu.mid(1, qMax(0, asciiFields.binaryAdu.size() - 2))
               : result.rawFrame.mid(1, qMax(0, result.rawFrame.size() - 3)));
    const QByteArray payloadBytes = pduBytes.size() > 1 ? pduBytes.mid(1) : QByteArray();
    const QByteArray fcBytes = isTcp
        ? result.rawFrame.mid(7, 1)
        : (result.protocol == ProtocolType::Ascii && hasAsciiFields
               ? asciiFields.binaryAdu.mid(1, 1)
               : result.rawFrame.mid(1, 1));

    StructureNode pdu = makeNode(trProj("PDU"), formatByteHex(pduBytes), trProj("Function code + payload"));
    const QString fcHex = QStringLiteral("0x%1").arg(::core::common::hex::hexPadded(static_cast<uint8_t>(result.functionCode), 2));
    pdu.children.append(makeNode(
        trProj("Function Code"),
        QStringLiteral("%1 (%2)").arg(fcHex, formatByteHex(fcBytes)),
        joinUniqueDescriptions({typeText, result.isException ? trProj("Exception response") : trProj("Normal response")})));
    pdu.children.append(makeNode(
        trProj("Payload"),
        formatByteHex(payloadBytes),
        result.isException ? trProj("Exception detail payload") : trProj("Application data payload")));
    if (result.isException) {
        pdu.children.append(makeNode(
            trProj("Exception Code"),
            QStringLiteral("0x%1").arg(::core::common::hex::hexPadded(static_cast<uint8_t>(result.exceptionCode), 2)),
            joinUniqueDescriptions({result.error, trProj("Exception detail payload")})));
    }
    root.children.append(std::move(pdu));
    appendTrailerNodes(root, result, asciiFields, hasAsciiFields);
}

QByteArray combineRowBytes(const QVector<modbus::parser::DataItem>& items, int startIndex, int wordsNeeded) {
    QByteArray combinedBytes;
    const int availableWords = qMin(wordsNeeded, items.size() - startIndex);
    for (int w = 0; w < availableWords; ++w) {
        const auto& wItem = items[startIndex + w];
        if (wItem.rawBytes.size() >= 2) {
            combinedBytes.append(wItem.rawBytes.left(2));
        } else if (wItem.value.isValid()) {
            const uint16_t v = static_cast<uint16_t>(wItem.value.toUInt());
            ::modbus::base::appendBigEndian(combinedBytes, v);
        }
    }
    return combinedBytes;
}

QString formatSubordinateTypeLabel(RegisterDataType parentType, int wordIndex) {
    if (wordIndex == 2 && registerWordsCount(parentType) == 2) {
        return trProj("[%1 Low-Word]").arg(registerDataTypeToString(parentType));
    }
    return trProj("[%1 W%2]").arg(registerDataTypeToString(parentType)).arg(wordIndex);
}

DecodedRegisterRow makeBaseDecodedRow(const modbus::parser::DataItem& itemData,
                                       NumberDisplayMode decMode,
                                       modbus::address::AddressBase addressBase,
                                       const QString& defaultTypeLabel) {
    DecodedRegisterRow row;
    row.address = itemData.address;
    const QString dispAddr = modbus::address::toDisplayAddress(itemData.address, addressBase, false);
    row.displayAddress = QStringLiteral("%1 (0x%2)")
        .arg(dispAddr)
        .arg(::core::common::hex::hexPadded(itemData.address, 4));
    row.hexText = value_formatter::formatHexValue(itemData.rawBytes, itemData.hexString);
    row.decimalText = value_formatter::formatDecimalValue(itemData.value, decMode);
    row.binaryText = value_formatter::formatBinaryValue(itemData.rawBytes, itemData.binaryString);
    row.isBool = (itemData.value.typeId() == QMetaType::Bool);
    row.defaultTypeText = defaultTypeLabel;
    return row;
}

void populateSubordinateRow(DecodedRegisterRow& row,
                            RegisterDataType parentType,
                            int wordIndex,
                            uint16_t parentAddress,
                            modbus::address::AddressBase addressBase,
                            const DataMetadata& meta) {
    row.isSubordinate = true;
    row.typeText = formatSubordinateTypeLabel(parentType, wordIndex);
    row.scaleText = QStringLiteral("-");
    row.valueText = QStringLiteral("-");
    const QString parentDispAddr = modbus::address::toDisplayAddress(parentAddress, addressBase, false);
    row.descriptionText = meta.description.isEmpty()
        ? trProj("(Subordinate word of address %1)").arg(parentDispAddr)
        : meta.description;
}

QString registerOrderLabel(modbus::base::RegisterOrder order) {
    switch (order) {
    case modbus::base::RegisterOrder::ABCD: return QStringLiteral("ABCD");
    case modbus::base::RegisterOrder::BADC: return QStringLiteral("BADC");
    case modbus::base::RegisterOrder::CDAB: return QStringLiteral("CDAB");
    case modbus::base::RegisterOrder::DCBA: return QStringLiteral("DCBA");
    }
    return QStringLiteral("ABCD");
}

QString buildMultiDecodeLines(const QVector<modbus::parser::DataItem>& items,
                              int startIndex,
                              modbus::base::RegisterOrder order) {
    const QByteArray w1 = combineRowBytes(items, startIndex, 1);
    if (w1.size() < 2) {
        return {};
    }
    const QString orderTag = registerOrderLabel(order);
    QStringList lines;
    lines << trProj("Interpretations:");
    auto appendDecoded = [&lines, order](const QString& label, const QByteArray& bytes, RegisterDataType type) {
        const auto decoded = modbus::codec::decodeRegister(bytes, type, order);
        if (decoded.isValid) {
            lines << QStringLiteral("  %1: %2").arg(label, decoded.displayText);
        }
    };
    appendDecoded(QStringLiteral("UInt16"), w1, RegisterDataType::UInt16);
    appendDecoded(QStringLiteral("Int16"), w1, RegisterDataType::Int16);
    const QByteArray w2 = combineRowBytes(items, startIndex, 2);
    if (w2.size() == 4) {
        appendDecoded(QStringLiteral("Float32 (%1)").arg(orderTag), w2, RegisterDataType::Float32);
        appendDecoded(QStringLiteral("Int32 (%1)").arg(orderTag), w2, RegisterDataType::Int32);
        appendDecoded(QStringLiteral("UInt32 (%1)").arg(orderTag), w2, RegisterDataType::UInt32);
    }
    const QByteArray w4 = combineRowBytes(items, startIndex, 4);
    if (w4.size() == 8) {
        appendDecoded(QStringLiteral("Float64 (%1)").arg(orderTag), w4, RegisterDataType::Float64);
    }
    return lines.join(QLatin1Char('\n'));
}

QString combineTooltipSections(const QString& primary, const QString& multiLines) {
    if (primary.isEmpty()) return multiLines;
    if (multiLines.isEmpty()) return primary;
    return primary + QStringLiteral("\n\n") + multiLines;
}

} // namespace

StructureNode buildFrameStructureTree(const ParseResult& result, bool isLiveMode) {
    if (isLiveMode) {
        return makeNode(
            trProj("Structure"),
            trProj("(Unavailable in Live Mode)"),
            trProj("Logical parsing is disabled for high-frequency linkage"));
    }
    if (!result.isValid) {
        return {};
    }

    const QString protocolText = protocolDisplayText(result.protocol);
    const QString typeText = frameTypeDisplayText(result.type);
    modbus::base::AsciiAduFields asciiFields;
    const bool hasAsciiFields =
        result.protocol == ProtocolType::Ascii
        && modbus::base::inspectAsciiAdu(result.rawFrame, &asciiFields) == result.rawFrame.size();

    StructureNode root = makeNode(
        trProj("Frame"),
        trProj("%1 bytes").arg(result.rawFrame.size()),
        joinUniqueDescriptions({protocolText, typeText}));
    root.children.append(makeNode(
        trProj("Frame Bytes"),
        formatByteHex(result.rawFrame),
        trProj("Complete raw frame")));
    appendTransportHeaderNodes(root, result, asciiFields);
    appendPduAndTrailerNodes(root, result, typeText, asciiFields, hasAsciiFields);
    return root;
}

QString buildPayloadSummary(const ParseResult& result) {
    if (result.isException) {
        return trProj("Exception 0x%1")
            .arg(::core::common::hex::hexPadded(static_cast<uint8_t>(result.exceptionCode), 2));
    }
    if (!result.dataItems.isEmpty()) {
        const bool isBoolPayload = result.dataItems.first().value.typeId() == QMetaType::Bool;
        return isBoolPayload
            ? trProj("%1 Bits").arg(result.dataItems.size())
            : trProj("%1 Regs").arg(result.dataItems.size());
    }
    return trProj("%1 Bytes").arg(result.rawFrame.size());
}

QString buildSummaryStatusLine(const ParseResult& result, const QString& protocolText, bool isLiveMode) {
    if (isLiveMode) {
        return trProj("Live Data Received at %1")
            .arg(result.timestamp.toLocalTime().toString(QStringLiteral("HH:mm:ss.zzz")));
    }
    QString status = trProj("Success (%1)").arg(protocolText);
    if (result.isForced) status += QStringLiteral(" [") + trProj("Forced Parsing") + QStringLiteral("]");
    if (!result.warnings.isEmpty()) status += QStringLiteral(" (") + trProj("Warnings") + QStringLiteral(")");
    return status;
}

FrameSummaryData buildFrameSummary(const ParseResult& result, bool isLiveMode) {
    FrameSummaryData summary;
    summary.valid = result.isValid;
    summary.isLive = isLiveMode;
    summary.isException = result.isException;
    summary.hasWarnings = !result.warnings.isEmpty();
    summary.protocolText = protocolDisplayText(result.protocol);
    summary.typeText = frameTypeDisplayText(result.type);
    summary.unitText = QString::number(result.slaveId);
    summary.functionText = QStringLiteral("0x%1")
        .arg(::core::common::hex::hexPadded(static_cast<uint8_t>(result.functionCode), 2));

    if (!result.isValid) {
        summary.statusLineText = trProj("Parse Failed: %1").arg(result.error);
        return summary;
    }

    summary.addressFromPdu = result.type == FrameType::Request
        || result.functionCode == modbus::base::FunctionCode::WriteSingleCoil
        || result.functionCode == modbus::base::FunctionCode::WriteSingleRegister
        || result.functionCode == modbus::base::FunctionCode::WriteMultipleCoils
        || result.functionCode == modbus::base::FunctionCode::WriteMultipleRegisters;
    summary.payloadSummaryText = buildPayloadSummary(result);
    if (result.protocol == ProtocolType::Rtu || result.protocol == ProtocolType::Ascii) {
        summary.checksumText = result.checksumValid ? trProj("Checksum OK") : trProj("Checksum Invalid");
    }
    summary.statusLineText = buildSummaryStatusLine(result, summary.protocolText, isLiveMode);
    return summary;
}

QVector<DecodedRegisterRow> buildDecodedRegisterRows(
    const ParseResult& result,
    RegisterDataType globalType,
    modbus::base::RegisterOrder order,
    modbus::address::AddressBase addressBase,
    const QMap<uint16_t, DataMetadata>& metadata) {
    QVector<DecodedRegisterRow> rows;
    if (!result.isValid || result.dataItems.isEmpty()) {
        return rows;
    }

    rows.reserve(result.dataItems.size());
    const NumberDisplayMode decMode = (globalType == RegisterDataType::Int16)
        ? NumberDisplayMode::Signed : NumberDisplayMode::Unsigned;
    const QString defaultTypeLabel = trProj("Default (%1)").arg(registerDataTypeToString(globalType));

    int subordinateRemaining = 0;
    RegisterDataType subordinateParentType = globalType;
    int subordinateWordIndex = 0;
    uint16_t parentAddress = 0;

    for (int i = 0; i < result.dataItems.size(); ++i) {
        const auto& itemData = result.dataItems[i];
        const DataMetadata meta = metadata.value(itemData.address);
        DecodedRegisterRow row = makeBaseDecodedRow(itemData, decMode, addressBase, defaultTypeLabel);

        if (subordinateRemaining > 0) {
            ++subordinateWordIndex;
            --subordinateRemaining;
            populateSubordinateRow(row, subordinateParentType, subordinateWordIndex, parentAddress, addressBase, meta);
            rows.append(std::move(row));
            continue;
        }

        const RegisterDataType effectiveType = meta.customType.value_or(globalType);
        const int wordsNeeded = row.isBool ? 1 : registerWordsCount(effectiveType);
        const int availableWords = qMin(wordsNeeded, result.dataItems.size() - i);
        const QByteArray combinedBytes = row.isBool ? QByteArray() : combineRowBytes(result.dataItems, i, wordsNeeded);

        if (row.isBool) {
            row.valueText = itemData.value.toBool() ? QStringLiteral("1") : QStringLiteral("0");
            row.tooltipText = meta.description;
        } else if (availableWords < wordsNeeded) {
            row.valueText = trProj("<Incomplete>");
            const QString incompleteTip = trProj("Incomplete register bytes for %1").arg(registerDataTypeToString(effectiveType));
            row.tooltipText = combineTooltipSections(incompleteTip, buildMultiDecodeLines(result.dataItems, i, order));
        } else {
            subordinateRemaining = wordsNeeded - 1;
            subordinateParentType = effectiveType;
            subordinateWordIndex = 1;
            parentAddress = itemData.address;
            row.valueText = value_formatter::formatScaledValue(combinedBytes, meta, effectiveType, order);
            const QString baseTip = value_formatter::buildDescriptionTooltip(combinedBytes, meta, effectiveType, order);
            row.tooltipText = combineTooltipSections(baseTip, buildMultiDecodeLines(result.dataItems, i, order));
        }

        row.hasCustomType = meta.customType.has_value();
        row.hasCustomScale = std::abs(meta.scale - 1.0) > 1e-12;
        row.typeText = row.hasCustomType ? registerDataTypeToString(*meta.customType) : defaultTypeLabel;
        row.typeUserRole = row.hasCustomType ? static_cast<int>(*meta.customType) : -1;
        row.scaleText = QString::number(meta.scale, 'g', 12);
        row.descriptionText = meta.description;
        rows.append(std::move(row));
    }
    return rows;
}

QMap<uint16_t, DataMetadata> applyBatchRegisterType(
    QMap<uint16_t, DataMetadata> metadata,
    const QVector<uint16_t>& rowAddresses,
    const QVector<int>& selectedRowsSorted,
    RegisterDataType targetType) {
    if (selectedRowsSorted.isEmpty()) {
        return metadata;
    }

    const int wordsNeeded = registerWordsCount(targetType);
    for (int i = 0; i < selectedRowsSorted.size();) {
        const int curRow = selectedRowsSorted[i];
        if (curRow < 0 || curRow >= rowAddresses.size()) {
            ++i;
            continue;
        }
        const uint16_t primaryAddr = rowAddresses[curRow];
        DataMetadata meta = metadata.value(primaryAddr);
        meta.customType = targetType;
        metadata.insert(primaryAddr, meta);

        for (int w = 1; w < wordsNeeded; ++w) {
            if (i + w < selectedRowsSorted.size() && selectedRowsSorted[i + w] == curRow + w
                && (curRow + w) < rowAddresses.size()) {
                const uint16_t subAddr = rowAddresses[curRow + w];
                if (metadata.contains(subAddr)) {
                    DataMetadata subMeta = metadata.value(subAddr);
                    subMeta.customType = std::nullopt;
                    metadata.insert(subAddr, subMeta);
                }
            }
        }

        if (wordsNeeded > 1 && i + 1 < selectedRowsSorted.size() && selectedRowsSorted[i + 1] == curRow + 1) {
            int advance = 0;
            while (advance < wordsNeeded && (i + advance) < selectedRowsSorted.size()
                   && selectedRowsSorted[i + advance] == curRow + advance) {
                ++advance;
            }
            i += advance;
        } else {
            ++i;
        }
    }
    return metadata;
}

QMap<uint16_t, DataMetadata> resetSelectedRegisterTypes(
    QMap<uint16_t, DataMetadata> metadata,
    const QVector<uint16_t>& rowAddresses,
    const QVector<int>& selectedRowsSorted,
    const QVector<bool>& rowEditable) {
    for (int r : selectedRowsSorted) {
        if (r < 0 || r >= rowAddresses.size()) {
            continue;
        }
        const uint16_t addr = rowAddresses[r];
        if (metadata.contains(addr)) {
            DataMetadata meta = metadata.value(addr);
            meta.customType = std::nullopt;
            metadata.insert(addr, meta);
        }

        if (r < rowEditable.size() && !rowEditable[r]) {
            for (int p = r - 1; p >= 0; --p) {
                if (p < rowEditable.size() && rowEditable[p]) {
                    const uint16_t pAddr = rowAddresses[p];
                    if (metadata.contains(pAddr)) {
                        DataMetadata pMeta = metadata.value(pAddr);
                        pMeta.customType = std::nullopt;
                        metadata.insert(pAddr, pMeta);
                    }
                    break;
                }
            }
        }
    }
    return metadata;
}

bool wouldChangeMetadataType(
    const QMap<uint16_t, DataMetadata>& map,
    uint16_t addr,
    std::optional<RegisterDataType> type) {
    return map.value(addr).customType != type;
}

QMap<uint16_t, DataMetadata> setMetadataType(
    QMap<uint16_t, DataMetadata> map,
    uint16_t addr,
    std::optional<RegisterDataType> type) {
    DataMetadata meta = map.value(addr);
    meta.customType = type;
    map.insert(addr, meta);
    return map;
}

QMap<uint16_t, DataMetadata> setMetadataScale(
    QMap<uint16_t, DataMetadata> map,
    uint16_t addr,
    double scale) {
    if (!std::isfinite(scale) || std::fpclassify(scale) == FP_ZERO) {
        return map;
    }
    DataMetadata meta = map.value(addr);
    meta.scale = scale;
    map.insert(addr, meta);
    return map;
}

QMap<uint16_t, DataMetadata> setMetadataDescription(
    QMap<uint16_t, DataMetadata> map,
    uint16_t addr,
    const QString& text) {
    DataMetadata meta = map.value(addr);
    meta.description = text;
    map.insert(addr, meta);
    return map;
}

QMap<uint16_t, DataMetadata> resetAllRegisterTypes(QMap<uint16_t, DataMetadata> map) {
    for (auto it = map.begin(); it != map.end(); ++it) {
        it.value().customType = std::nullopt;
    }
    return map;
}

QStringList buildDecodedCsvLines(const QStringList& headers, const QVector<QStringList>& cellRows) {
    QStringList lines;
    lines.reserve(cellRows.size() + 1);

    QStringList escapedHeaders;
    escapedHeaders.reserve(headers.size());
    for (const QString& header : headers) {
        escapedHeaders << exporter::escapeCsvValue(header);
    }
    lines << escapedHeaders.join(QLatin1Char(','));

    for (const QStringList& row : cellRows) {
        QStringList escapedRow;
        escapedRow.reserve(row.size());
        for (const QString& cell : row) {
            escapedRow << exporter::escapeCsvValue(cell);
        }
        lines << escapedRow.join(QLatin1Char(','));
    }
    return lines;
}

} // namespace modbus::analyzer
