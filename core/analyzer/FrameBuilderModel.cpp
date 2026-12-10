// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FrameBuilderModel.h"
#include "modbus/base/ModbusAduBuilder.h"
#include "modbus/base/ModbusEndianCodec.h"
#include "modbus/base/ModbusPduBuilder.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QStringList>
#include <optional>

namespace modbus::analyzer::frame_builder {

namespace {

QString trBld(const char* text) {
    return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", text);
}

int parseSmartInt(const QString& input, bool* ok) {
    if (ok) *ok = false;
    const QString s = input.trimmed();
    if (s.isEmpty()) return 0;

    const bool has0x = s.startsWith(QLatin1String("0x"), Qt::CaseInsensitive);
    const bool hasH = s.endsWith(QLatin1Char('h'), Qt::CaseInsensitive);
    if (has0x && hasH) return 0;

    bool parseOk = false;
    int val = 0;
    if (has0x || hasH) {
        const QString hexBody = (has0x ? s.mid(2) : s.left(s.length() - 1)).trimmed();
        if (hexBody.startsWith(QLatin1Char('+')) || hexBody.startsWith(QLatin1Char('-'))) return 0;
        val = hexBody.toInt(&parseOk, 16);
    } else {
        val = s.toInt(&parseOk, 10);
    }
    if (ok) *ok = parseOk;
    return val;
}

std::optional<QByteArray> parseBuilderHex(const QString& input) {
    const QStringList tokens = input.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) return std::nullopt;
    QString digits;
    for (QString token : tokens) {
        if (token.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) token.remove(0, 2);
        if (!QRegularExpression(QStringLiteral("\\A[0-9a-fA-F]+\\z")).match(token).hasMatch()) {
            return std::nullopt;
        }
        if (token.size() % 2 != 0) token.prepend(QLatin1Char('0'));
        digits += token;
    }
    return QByteArray::fromHex(digits.toLatin1());
}

std::optional<QByteArray> parseDecimalRegisters(const QString& input, int count) {
    const QStringList parts = input.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (parts.size() != count) return std::nullopt;
    QByteArray result;
    for (const QString& part : parts) {
        bool ok = false;
        const uint value = part.toUInt(&ok, 10);
        if (!ok || value > 65535U) return std::nullopt;
        base::appendBigEndian(result, static_cast<uint16_t>(value));
    }
    return result;
}

std::optional<QByteArray> parseBuilderRegisters(const QString& input, int format, int count) {
    if (format == 0) {
        auto bytes = parseBuilderHex(input);
        if (bytes && count == 1 && bytes->size() == 1) bytes->prepend('\0');
        return (bytes && bytes->size() == count * 2) ? bytes : std::nullopt;
    }
    if (format == 1) return parseDecimalRegisters(input, count);
    if (format != 2 || !QRegularExpression(QStringLiteral("\\A[01\\s,;]+\\z")).match(input).hasMatch()) {
        return std::nullopt;
    }
    QString bits = input;
    bits.remove(QRegularExpression(QStringLiteral("[\\s,;]+")));
    if (count == 1 && !bits.isEmpty() && bits.size() <= 16) bits = bits.rightJustified(16, QLatin1Char('0'));
    if (bits.size() != count * 16) return std::nullopt;
    QByteArray bytes;
    for (int i = 0; i < bits.size(); i += 16) {
        base::appendBigEndian(bytes, static_cast<uint16_t>(bits.mid(i, 16).toUInt(nullptr, 2)));
    }
    return bytes;
}

QByteArray packCoilBitsLsb(const QString& bits, int quantity) {
    const int byteCount = (bits.size() + 7) / 8;
    QByteArray payload(byteCount, 0);
    for (int i = 0; i < bits.size(); ++i) {
        if (bits.at(i) == QLatin1Char('1')) {
            payload[i / 8] = static_cast<char>(payload.at(i / 8) | (1 << (i % 8)));
        }
    }
    if (!payload.isEmpty() && quantity % 8 != 0) {
        const auto mask = static_cast<uint8_t>((1U << (quantity % 8)) - 1U);
        payload[payload.size() - 1] = static_cast<char>(static_cast<uint8_t>(payload.back()) & mask);
    }
    return payload;
}

QByteArray parseWriteMultipleCoilsPayload(const QString& rawText, int fmtIdx, int quantity) {
    if (fmtIdx == 0) {
        const auto bytes = parseBuilderHex(rawText);
        if (!bytes || bytes->size() != (quantity + 7) / 8) return {};
        QByteArray payload = *bytes;
        if (quantity % 8 != 0) {
            const auto mask = static_cast<uint8_t>((1U << (quantity % 8)) - 1U);
            payload[payload.size() - 1] = static_cast<char>(static_cast<uint8_t>(payload.back()) & mask);
        }
        return payload;
    }
    QString bits;
    if (fmtIdx == 1) {
        const auto tokens = rawText.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
        for (const QString& token : tokens) {
            if (token != QStringLiteral("0") && token != QStringLiteral("1")) return {};
            bits += token;
        }
    } else if (fmtIdx == 2) {
        if (!QRegularExpression(QStringLiteral("\\A[01\\s,;]+\\z")).match(rawText).hasMatch()) return {};
        bits = rawText;
        bits.remove(QRegularExpression(QStringLiteral("[\\s,;]+")));
    }
    return (bits.size() == quantity) ? packCoilBitsLsb(bits, quantity) : QByteArray();
}

std::optional<QByteArray> resolveWritePayload(const FrameBuildRequest& req, QString* errorMsg) {
    const QString rawText = req.writeDataText.trimmed();
    if (req.functionCode == base::FunctionCode::WriteSingleCoil) {
        const QString lower = rawText.toLower();
        if (lower == QStringLiteral("on") || lower == QStringLiteral("true") || lower == QStringLiteral("1")) {
            return QByteArray::fromHex("FF00");
        }
        if (lower == QStringLiteral("off") || lower == QStringLiteral("false") || lower == QStringLiteral("0")) {
            return QByteArray::fromHex("0000");
        }
        auto bytes = parseBuilderRegisters(rawText, req.dataFormatIndex, 1);
        if (bytes && (*bytes == QByteArray::fromHex("FF00") || *bytes == QByteArray::fromHex("0000"))) {
            return bytes;
        }
        if (errorMsg) *errorMsg = trBld("Invalid coil value. Use ON/OFF, 1/0, or FF00/0000 in the selected format.");
        return std::nullopt;
    }
    if (req.functionCode == base::FunctionCode::WriteSingleRegister ||
        req.functionCode == base::FunctionCode::WriteMultipleRegisters) {
        const int count = (req.functionCode == base::FunctionCode::WriteSingleRegister) ? 1 : req.quantity;
        auto bytes = parseBuilderRegisters(rawText, req.dataFormatIndex, count);
        if (!bytes && errorMsg) {
            *errorMsg = trBld("Invalid register data or count. Use Hex bytes, Decimal values (0-65535), or 16 MSB-first bits per register.");
        }
        return bytes;
    }
    if (req.functionCode == base::FunctionCode::WriteMultipleCoils) {
        QByteArray payload = parseWriteMultipleCoilsPayload(rawText, req.dataFormatIndex, req.quantity);
        if (payload.isEmpty()) {
            if (errorMsg) *errorMsg = trBld("Invalid coil data or count. Use packed Hex bytes or one Decimal/Binary 0 or 1 per coil.");
            return std::nullopt;
        }
        return payload;
    }
    return QByteArray();
}

bool isReadFunction(base::FunctionCode fc) noexcept {
    return fc == base::FunctionCode::ReadCoils ||
           fc == base::FunctionCode::ReadDiscreteInputs ||
           fc == base::FunctionCode::ReadHoldingRegisters ||
           fc == base::FunctionCode::ReadInputRegisters;
}

bool isCoilFunction(base::FunctionCode fc) noexcept {
    return fc == base::FunctionCode::ReadCoils ||
           fc == base::FunctionCode::ReadDiscreteInputs ||
           fc == base::FunctionCode::WriteSingleCoil ||
           fc == base::FunctionCode::WriteMultipleCoils;
}

QString hexUpperSpaced(const QByteArray& bytes) {
    return QString::fromLatin1(bytes.toHex(' ')).toUpper();
}

QString hex4Upper(uint16_t value) {
    return QString::number(value, 16).toUpper().rightJustified(4, QLatin1Char('0'));
}

struct PduRowContext {
    base::FunctionCode fc;
    uint16_t startPduAddr;
    int quantity;
    int pduOffset;
    int trailingBytes;
};

void appendBinaryPduRows(QVector<FrameFieldRow>& rows, const PduRowContext& ctx, const QByteArray& adu) {
    const int p = ctx.pduOffset;
    const bool isCoil = isCoilFunction(ctx.fc);
    if (isReadFunction(ctx.fc)) {
        rows.append({trBld("Start Address"), hexUpperSpaced(adu.mid(p, 2)),
                     trBld("Address %1 (0x%2)").arg(ctx.startPduAddr).arg(hex4Upper(ctx.startPduAddr))});
        rows.append({trBld("Quantity"), hexUpperSpaced(adu.mid(p + 2, 2)),
                     trBld("%1 %2 (0x%3)")
                         .arg(ctx.quantity)
                         .arg(isCoil ? trBld("coils") : trBld("registers"),
                              hex4Upper(static_cast<uint16_t>(ctx.quantity)))});
        return;
    }
    if (ctx.fc == base::FunctionCode::WriteSingleCoil) {
        rows.append({trBld("Coil Address"), hexUpperSpaced(adu.mid(p, 2)),
                     trBld("Address %1 (0x%2)").arg(ctx.startPduAddr).arg(hex4Upper(ctx.startPduAddr))});
        const bool on = (adu.mid(p + 2, 2) == QByteArray::fromHex("FF00"));
        rows.append({trBld("Output Value"), hexUpperSpaced(adu.mid(p + 2, 2)),
                     on ? trBld("Coil ON (0xFF00)") : trBld("Coil OFF (0x0000)")});
        return;
    }
    if (ctx.fc == base::FunctionCode::WriteSingleRegister) {
        rows.append({trBld("Register Address"), hexUpperSpaced(adu.mid(p, 2)),
                     trBld("Address %1 (0x%2)").arg(ctx.startPduAddr).arg(hex4Upper(ctx.startPduAddr))});
        const uint16_t regVal = (static_cast<uint8_t>(adu[p + 2]) << 8) | static_cast<uint8_t>(adu[p + 3]);
        rows.append({trBld("Register Value"), hexUpperSpaced(adu.mid(p + 2, 2)),
                     trBld("Value: %1 (0x%2)").arg(regVal).arg(hex4Upper(regVal))});
        return;
    }
    rows.append({trBld("Start Address"), hexUpperSpaced(adu.mid(p, 2)),
                 trBld("Address %1 (0x%2)").arg(ctx.startPduAddr).arg(hex4Upper(ctx.startPduAddr))});
    rows.append({trBld("Quantity"), hexUpperSpaced(adu.mid(p + 2, 2)),
                 trBld("%1 %2").arg(ctx.quantity).arg(isCoil ? trBld("coils") : trBld("registers"))});
    rows.append({trBld("Byte Count"), hexUpperSpaced(adu.mid(p + 4, 1)),
                 trBld("%1 bytes").arg(static_cast<uint8_t>(adu[p + 4]))});
    const int dataLen = qMax(0, adu.size() - (p + 5) - ctx.trailingBytes);
    rows.append({trBld("Write Payload"), hexUpperSpaced(adu.mid(p + 5, dataLen)),
                 trBld("Packed output data (%1 bytes)").arg(dataLen)});
}

QVector<FrameFieldRow> buildBinaryBreakdown(const FrameBuildRequest& req, uint8_t slaveOrUnitId,
                                            uint16_t startPduAddr, const QByteArray& adu) {
    QVector<FrameFieldRow> rows;
    const QString devHex = QString::number(slaveOrUnitId, 16).toUpper().rightJustified(2, QLatin1Char('0'));
    if (req.protocol == FrameProtocol::Rtu) {
        rows.append({trBld("Slave ID"), hexUpperSpaced(adu.mid(0, 1)),
                     trBld("Device address %1 (0x%2)").arg(slaveOrUnitId).arg(devHex)});
        rows.append({trBld("Function Code"), hexUpperSpaced(adu.mid(1, 1)), formatFunctionCodeName(req.functionCode)});
        appendBinaryPduRows(rows, {req.functionCode, startPduAddr, req.quantity, 2, 2}, adu);
        rows.append({trBld("CRC-16"), hexUpperSpaced(adu.right(2)), trBld("CRC-16/MODBUS (LE: Low byte first)")});
        return rows;
    }
    const uint16_t len = (static_cast<uint8_t>(adu[4]) << 8) | static_cast<uint8_t>(adu[5]);
    rows.append({trBld("Transaction ID"), hexUpperSpaced(adu.mid(0, 2)), trBld("Transaction Identifier (0x0000)")});
    rows.append({trBld("Protocol ID"), hexUpperSpaced(adu.mid(2, 2)), trBld("0x0000 = Modbus Protocol")});
    rows.append({trBld("Length"), hexUpperSpaced(adu.mid(4, 2)), trBld("%1 bytes following").arg(len)});
    rows.append({trBld("Unit ID"), hexUpperSpaced(adu.mid(6, 1)), trBld("Unit identifier %1 (0x%2)").arg(slaveOrUnitId).arg(devHex)});
    rows.append({trBld("Function Code"), hexUpperSpaced(adu.mid(7, 1)), formatFunctionCodeName(req.functionCode)});
    appendBinaryPduRows(rows, {req.functionCode, startPduAddr, req.quantity, 8, 0}, adu);
    return rows;
}

void appendAsciiPduRows(QVector<FrameFieldRow>& rows, const FrameBuildRequest& req,
                        uint16_t startPduAddr, const QByteArray& adu) {
    const bool isCoil = isCoilFunction(req.functionCode);
    const QString addrDesc = trBld("Address %1 (0x%2)").arg(startPduAddr).arg(hex4Upper(startPduAddr));
    if (isReadFunction(req.functionCode)) {
        rows.append({trBld("Start Address"), QString::fromLatin1(adu.mid(5, 4)), addrDesc});
        rows.append({trBld("Quantity"), QString::fromLatin1(adu.mid(9, 4)),
                     trBld("%1 %2 (0x%3)")
                         .arg(req.quantity)
                         .arg(isCoil ? trBld("coils") : trBld("registers"),
                              hex4Upper(static_cast<uint16_t>(req.quantity)))});
        return;
    }
    if (req.functionCode == base::FunctionCode::WriteSingleCoil) {
        rows.append({trBld("Coil Address"), QString::fromLatin1(adu.mid(5, 4)), addrDesc});
        const QByteArray valAscii = adu.mid(9, 4);
        const bool on = (valAscii == QByteArray("FF00"));
        rows.append({trBld("Output Value"), QString::fromLatin1(valAscii),
                     on ? trBld("Coil ON (0xFF00)") : trBld("Coil OFF (0x0000)")});
        return;
    }
    if (req.functionCode == base::FunctionCode::WriteSingleRegister) {
        rows.append({trBld("Register Address"), QString::fromLatin1(adu.mid(5, 4)), addrDesc});
        const QByteArray valAscii = adu.mid(9, 4);
        const uint16_t regVal = static_cast<uint16_t>(valAscii.toUInt(nullptr, 16));
        rows.append({trBld("Register Value"), QString::fromLatin1(valAscii),
                     trBld("Value: %1 (0x%2)").arg(regVal).arg(hex4Upper(regVal))});
        return;
    }
    rows.append({trBld("Start Address"), QString::fromLatin1(adu.mid(5, 4)), addrDesc});
    rows.append({trBld("Quantity"), QString::fromLatin1(adu.mid(9, 4)),
                 trBld("%1 %2").arg(req.quantity).arg(isCoil ? trBld("coils") : trBld("registers"))});
    const QByteArray byteCountAscii = adu.mid(13, 2);
    const int byteCount = byteCountAscii.toInt(nullptr, 16);
    rows.append({trBld("Byte Count"), QString::fromLatin1(byteCountAscii), trBld("%1 bytes").arg(byteCount)});
    const int payloadLen = qMax(0, adu.size() - 19);
    rows.append({trBld("Write Payload"), QString::fromLatin1(adu.mid(15, payloadLen)),
                 trBld("Packed output data (%1 bytes)").arg(byteCount)});
}

QVector<FrameFieldRow> buildAsciiBreakdown(const FrameBuildRequest& req, uint8_t slaveOrUnitId,
                                           uint16_t startPduAddr, const QByteArray& adu) {
    QVector<FrameFieldRow> rows;
    const QString devHex = QString::number(slaveOrUnitId, 16).toUpper().rightJustified(2, QLatin1Char('0'));
    rows.append({trBld("Start Delimiter"), QStringLiteral("3A (':')"), trBld("ASCII Colon delimiter")});
    rows.append({trBld("Slave ID"), QString::fromLatin1(adu.mid(1, 2)),
                 trBld("Device address %1 (0x%2)").arg(slaveOrUnitId).arg(devHex)});
    rows.append({trBld("Function Code"), QString::fromLatin1(adu.mid(3, 2)), formatFunctionCodeName(req.functionCode)});
    appendAsciiPduRows(rows, req, startPduAddr, adu);
    rows.append({trBld("LRC Checksum"), QString::fromLatin1(adu.mid(adu.size() - 4, 2)), trBld("Longitudinal Redundancy Check")});
    rows.append({trBld("End Delimiter"), QStringLiteral("0D 0A (\"\\r\\n\")"), trBld("Carriage Return & Line Feed")});
    return rows;
}

} // namespace

FunctionFormRules evaluateFormRules(base::FunctionCode fc) noexcept {
    if (fc == base::FunctionCode::ReadCoils || fc == base::FunctionCode::ReadDiscreteInputs) {
        return {true, 1, 2000, false};
    }
    if (fc == base::FunctionCode::ReadHoldingRegisters || fc == base::FunctionCode::ReadInputRegisters) {
        return {true, 1, 125, false};
    }
    if (fc == base::FunctionCode::WriteSingleCoil || fc == base::FunctionCode::WriteSingleRegister) {
        return {false, 1, 1, true};
    }
    if (fc == base::FunctionCode::WriteMultipleCoils) {
        return {true, 1, 1968, true};
    }
    return {true, 1, 123, true};
}

// Display-layer i18n function code name with " (0xXX)" suffix via trBld().
// Intentionally separate from modbus::base::function_traits::functionCodeName (raw
// logic-layer literals) and ModbusFrameParser.cpp getExceptionString (localized
// exception text) — different contracts; do not merge.
QString formatFunctionCodeName(base::FunctionCode fc) {
    switch (fc) {
    case base::FunctionCode::ReadCoils: return trBld("Read Coils (0x01)");
    case base::FunctionCode::ReadDiscreteInputs: return trBld("Read Discrete Inputs (0x02)");
    case base::FunctionCode::ReadHoldingRegisters: return trBld("Read Holding Registers (0x03)");
    case base::FunctionCode::ReadInputRegisters: return trBld("Read Input Registers (0x04)");
    case base::FunctionCode::WriteSingleCoil: return trBld("Write Single Coil (0x05)");
    case base::FunctionCode::WriteSingleRegister: return trBld("Write Single Register (0x06)");
    case base::FunctionCode::WriteMultipleCoils: return trBld("Write Multiple Coils (0x0F)");
    case base::FunctionCode::WriteMultipleRegisters: return trBld("Write Multiple Registers (0x10)");
    default: return QStringLiteral("0x%1").arg(static_cast<int>(fc), 2, 16, QLatin1Char('0')).toUpper();
    }
}

FrameBuildOutput buildFrame(const FrameBuildRequest& request) {
    const bool isTcp = (request.protocol == FrameProtocol::Tcp);
    bool idOk = false;
    const int parsedId = parseSmartInt(request.slaveIdText.trimmed(), &idOk);
    const int maxId = isTcp ? 255 : 247;
    if (!idOk || parsedId < 1 || parsedId > maxId) {
        return {false, trBld("Invalid %1 (%2). Valid range: 1 - %3.")
                .arg(isTcp ? trBld("Unit ID") : trBld("Slave ID"), request.slaveIdText.trimmed()).arg(maxId), {}, {}, {}};
    }

    const auto addrResult = address::toPduAddress(request.startAddressText.trimmed(), request.addressBase);
    if (!addrResult.isValid) {
        const QString err = addrResult.errorMessage.isEmpty()
            ? trBld("Invalid start address: %1").arg(request.startAddressText.trimmed()) : addrResult.errorMessage;
        return {false, err, {}, {}, {}};
    }

    QString errorMsg;
    std::optional<base::Pdu> pduOpt = isReadFunction(request.functionCode)
        ? base::pdu_builder::buildReadRequest(request.functionCode, addrResult.pduAddress, request.quantity, &errorMsg)
        : std::nullopt;
    if (!isReadFunction(request.functionCode)) {
        if (const auto raw = resolveWritePayload(request, &errorMsg)) {
            pduOpt = base::pdu_builder::buildWriteRequest(request.functionCode, addrResult.pduAddress, request.quantity, *raw, &errorMsg);
        }
    }
    if (!pduOpt || !errorMsg.isEmpty()) {
        return {false, errorMsg.isEmpty() ? trBld("Failed to build Modbus PDU.") : errorMsg, {}, {}, {}};
    }

    const bool isSingleWrite = (request.functionCode == base::FunctionCode::WriteSingleCoil ||
                                request.functionCode == base::FunctionCode::WriteSingleRegister);
    if (static_cast<int>(addrResult.pduAddress) + (isSingleWrite ? 1 : request.quantity) > 65536) {
        return {false, trBld("Address range exceeds 65535."), {}, {}, {}};
    }

    const uint8_t slaveOrUnit = static_cast<uint8_t>(parsedId);
    const QByteArray adu = (request.protocol == FrameProtocol::Rtu)
        ? base::buildRtuAdu(slaveOrUnit, *pduOpt)
        : (request.protocol == FrameProtocol::Tcp ? base::buildTcpAdu(slaveOrUnit, *pduOpt, 0x0000)
                                                  : base::buildAsciiAdu(slaveOrUnit, *pduOpt));
    const QString spacedHex = (request.protocol == FrameProtocol::Ascii)
        ? QString::fromLatin1(adu).trimmed()
        : hexUpperSpaced(adu);
    const QVector<FrameFieldRow> rows = (request.protocol == FrameProtocol::Ascii)
        ? buildAsciiBreakdown(request, slaveOrUnit, addrResult.pduAddress, adu)
        : buildBinaryBreakdown(request, slaveOrUnit, addrResult.pduAddress, adu);
    return {true, {}, adu, spacedHex, rows};
}

QString formatHexCopy(const QByteArray& adu, FrameProtocol protocol, bool spaced) {
    if (adu.isEmpty()) return {};
    if (spaced) {
        return (protocol == FrameProtocol::Ascii)
            ? QString::fromLatin1(adu.toHex(' ')).toUpper()
            : hexUpperSpaced(adu);
    }
    return (protocol == FrameProtocol::Ascii)
        ? QString::fromLatin1(adu).trimmed()
        : QString::fromLatin1(adu.toHex()).toUpper();
}

QString formatCArrayCopy(const QByteArray& adu, FrameProtocol protocol) {
    if (adu.isEmpty()) return {};
    if (protocol == FrameProtocol::Ascii) {
        return QStringLiteral("const char frame[] = \"%1\\r\\n\";").arg(QString::fromLatin1(adu).trimmed());
    }
    QStringList hexBytes;
    hexBytes.reserve(adu.size());
    for (int i = 0; i < adu.size(); ++i) {
        hexBytes.append(QStringLiteral("0x%1")
                            .arg(QString::number(static_cast<uint8_t>(adu.at(i)), 16).rightJustified(2, QLatin1Char('0')).toUpper()));
    }
    return QStringLiteral("const uint8_t frame[%1] = { %2 };").arg(adu.size()).arg(hexBytes.join(QStringLiteral(", ")));
}

} // namespace modbus::analyzer::frame_builder
