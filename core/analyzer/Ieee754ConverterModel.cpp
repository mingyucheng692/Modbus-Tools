// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "Ieee754ConverterModel.h"
#include "common/HexFormat.h"
#include "modbus/base/ModbusByteOrder.h"
#include "modbus/base/ModbusEndianCodec.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/base/RegisterValueDecoder.h"

#include <QCoreApplication>
#include <QStringList>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace modbus::analyzer::ieee754 {

namespace {

QString trConv(const char* text) {
    return QCoreApplication::translate("ui::views::converter::Ieee754ConverterWidget", text);
}

QString formatDouble(double val, int sigDigits) {
    if (std::isnan(val)) return QStringLiteral("NaN");
    if (std::isinf(val)) return std::signbit(val) ? QStringLiteral("-Infinity") : QStringLiteral("+Infinity");
    return codec::formatFloatScientific(val, sigDigits);
}

// Variable-width (4B Float32 / 8B Float64) IEEE-754 wire helpers; kept local rather than
// routing through fixed-width ModbusEndianCodec templates.
void writeBigEndianBytes(uint64_t rawData, Precision precision, uint8_t* dst) noexcept {
    const int count = (precision == Precision::Float32) ? 4 : 8;
    for (int i = 0; i < count; ++i) {
        dst[i] = static_cast<uint8_t>((rawData >> ((count - 1 - i) * 8)) & 0xFF);
    }
}

uint64_t readBigEndianBytes(const uint8_t* src, int count) noexcept {
    uint64_t val = 0;
    for (int i = 0; i < count; ++i) {
        val = (val << 8) | static_cast<uint64_t>(src[i]);
    }
    return val;
}

template <typename FloatT>
bool parseSpecialFloatText(const QString& trimmed, FloatT* valueOut) {
    if (trimmed.compare(QStringLiteral("nan"), Qt::CaseInsensitive) == 0) {
        *valueOut = std::numeric_limits<FloatT>::quiet_NaN();
        return true;
    }
    if (trimmed.compare(QStringLiteral("+inf"), Qt::CaseInsensitive) == 0 ||
        trimmed.compare(QStringLiteral("inf"), Qt::CaseInsensitive) == 0) {
        *valueOut = std::numeric_limits<FloatT>::infinity();
        return true;
    }
    if (trimmed.compare(QStringLiteral("-inf"), Qt::CaseInsensitive) == 0) {
        *valueOut = -std::numeric_limits<FloatT>::infinity();
        return true;
    }
    return false;
}

InputParseResult parseFloatText(const QString& text, Precision precision) {
    const QString trimmed = text.trimmed();
    bool ok = false;
    uint64_t raw = 0;
    if (precision == Precision::Float32) {
        float fVal = 0.0f;
        ok = parseSpecialFloatText(trimmed, &fVal);
        if (!ok) fVal = trimmed.toFloat(&ok);
        uint32_t u32 = 0;
        std::memcpy(&u32, &fVal, 4);
        raw = u32;
    } else {
        double dVal = 0.0;
        ok = parseSpecialFloatText(trimmed, &dVal);
        if (!ok) dVal = trimmed.toDouble(&ok);
        std::memcpy(&raw, &dVal, 8);
    }
    if (!ok) {
        return {false, 0, trConv("Invalid floating-point value (use finite number, nan, inf, or -inf).")};
    }
    return {true, raw, {}};
}

InputParseResult parseHexText(const QString& text, Precision precision) {
    QString clean = text;
    clean.remove(QLatin1Char(' ')).remove(QStringLiteral("0x"), Qt::CaseInsensitive);
    bool ok = false;
    uint64_t raw = 0;
    if (precision == Precision::Float32) {
        raw = clean.toUInt(&ok, 16);
    } else {
        raw = clean.toULongLong(&ok, 16);
    }
    if (!ok) {
        return {false, 0, precision == Precision::Float32
                    ? trConv("Invalid hex value (expected up to 8 hex digits).")
                    : trConv("Invalid hex value (expected up to 16 hex digits).")};
    }
    return {true, raw, {}};
}

InputParseResult parseSignedText(const QString& text, Precision precision) {
    const QString trimmed = text.trimmed();
    bool ok = false;
    uint64_t raw = 0;
    if (precision == Precision::Float32) {
        const int32_t s32 = trimmed.toInt(&ok);
        uint32_t u32 = 0;
        std::memcpy(&u32, &s32, 4);
        raw = u32;
    } else {
        const int64_t s64 = trimmed.toLongLong(&ok);
        std::memcpy(&raw, &s64, 8);
    }
    if (!ok) {
        return {false, 0, precision == Precision::Float32
                    ? trConv("Invalid signed 32-bit integer.")
                    : trConv("Invalid signed 64-bit integer.")};
    }
    return {true, raw, {}};
}

InputParseResult parseUnsignedText(const QString& text, Precision precision) {
    const QString trimmed = text.trimmed();
    bool ok = false;
    const uint64_t raw = (precision == Precision::Float32)
        ? static_cast<uint64_t>(trimmed.toUInt(&ok))
        : trimmed.toULongLong(&ok);
    if (!ok) {
        return {false, 0, precision == Precision::Float32
                    ? trConv("Invalid unsigned 32-bit integer.")
                    : trConv("Invalid unsigned 64-bit integer.")};
    }
    return {true, raw, {}};
}

InputFieldsProjection buildInputFields(uint64_t rawData, Precision precision) {
    uint8_t bytes[8]{};
    writeBigEndianBytes(rawData, precision, bytes);
    InputFieldsProjection out;
    if (precision == Precision::Float32) {
        float fVal = 0.0f;
        int32_t s32 = 0;
        std::memcpy(&fVal, &rawData, 4);
        std::memcpy(&s32, &rawData, 4);
        out.floatText = formatDouble(fVal, 7);
        out.hexText = ::core::common::hex::hexSpaced(QByteArrayView(reinterpret_cast<const char*>(bytes), 4));
        out.signedText = QString::number(s32);
        out.unsignedText = QString::number(static_cast<uint32_t>(rawData));
        return out;
    }
    double dVal = 0.0;
    int64_t s64 = 0;
    std::memcpy(&dVal, &rawData, 8);
    std::memcpy(&s64, &rawData, 8);
    out.floatText = formatDouble(dVal, 15);
    out.hexText = ::core::common::hex::hexSpaced(QByteArrayView(reinterpret_cast<const char*>(bytes), 8));
    out.signedText = QString::number(s64);
    out.unsignedText = QString::number(rawData);
    return out;
}

EndianMatrixRow buildMatrixRow(const uint8_t* src,
                               Precision precision,
                               base::RegisterOrder order,
                               const QString& label,
                               const QString& fullDesc) {
    uint8_t buf[8]{};
    const int count = (precision == Precision::Float32) ? 4 : 8;
    if (precision == Precision::Float32) {
        base::rearrangeBytes32(src, buf, order);
    } else {
        base::rearrangeBytes64(src, buf, order);
    }

    QStringList wordsList;
    QStringList rawWordsList;
    for (int i = 0; i < count / 2; ++i) {
        uint16_t w = 0;
        if (!::modbus::base::readBigEndian(QByteArrayView(buf + i * 2, 2), 0, w)) {
            continue;
        }
        const QString wordHex = ::core::common::hex::hexPadded(w, 4);
        wordsList << QStringLiteral("R%1: %2").arg(i).arg(wordHex);
        rawWordsList << wordHex;
    }

    EndianMatrixRow row{
        label,
        fullDesc,
        ::core::common::hex::hexSpaced(QByteArrayView(reinterpret_cast<const char*>(buf), count)),
        wordsList.join(QStringLiteral(", ")),
        rawWordsList.join(QLatin1Char(' ')),
        {},
        {},
        {}
    };
    const uint64_t uVal = readBigEndianBytes(buf, count);
    if (precision == Precision::Float32) {
        float f = 0.0f;
        int32_t s = 0;
        std::memcpy(&f, &uVal, 4);
        std::memcpy(&s, &uVal, 4);
        row.floatValue = formatDouble(f, 7);
        row.signedValue = QString::number(s);
        row.unsignedValue = QString::number(static_cast<uint32_t>(uVal));
    } else {
        double d = 0.0;
        int64_t s = 0;
        std::memcpy(&d, &uVal, 8);
        std::memcpy(&s, &uVal, 8);
        row.floatValue = formatDouble(d, 15);
        row.signedValue = QString::number(s);
        row.unsignedValue = QString::number(uVal);
    }
    return row;
}

QVector<EndianMatrixRow> buildMatrixRows(uint64_t rawData, Precision precision) {
    struct OrderSpec {
        base::RegisterOrder order;
        QString label;
        QString fullDesc;
    };
    const std::array<OrderSpec, 4> specs = {{
        {base::RegisterOrder::ABCD, QStringLiteral("ABCD (%1)").arg(trConv("Big-Endian")),
         QStringLiteral("ABCD (%1)").arg(trConv("Big-Endian (Standard / High-Word First)"))},
        {base::RegisterOrder::CDAB, QStringLiteral("CDAB (%1)").arg(trConv("Word Swap")),
         QStringLiteral("CDAB (%1)").arg(trConv("Word Swap (Little-Endian Words / Middle-Endian)"))},
        {base::RegisterOrder::BADC, QStringLiteral("BADC (%1)").arg(trConv("Byte Swap")),
         QStringLiteral("BADC (%1)").arg(trConv("Byte Swap (Word-Level Endian Inversion)"))},
        {base::RegisterOrder::DCBA, QStringLiteral("DCBA (%1)").arg(trConv("Little-Endian")),
         QStringLiteral("DCBA (%1)").arg(trConv("Little-Endian (True Little-Endian / Low-Word First)"))}
    }};

    uint8_t src[8]{};
    writeBigEndianBytes(rawData, precision, src);
    QVector<EndianMatrixRow> rows;
    rows.reserve(4);
    for (const auto& spec : specs) {
        rows.append(buildMatrixRow(src, precision, spec.order, spec.label, spec.fullDesc));
    }
    return rows;
}

struct BitfieldSpec {
    int totalBits;
    int expBits;
    int fracBits;
    int bias;
    int fracHexDigits;
    int sigDigits;
    uint64_t maxExp;
};

QString buildExpText(Precision precision, uint64_t exp, uint64_t frac, const BitfieldSpec& spec) {
    if (exp == spec.maxExp) {
        const QString kind = (frac == 0) ? trConv("Infinity") : trConv("NaN");
        return (precision == Precision::Float32)
            ? trConv("Exp [Bits 30-23]: 0xFF (Special: %1)").arg(kind)
            : trConv("Exp [Bits 62-52]: 0x7FF (Special: %1)").arg(kind);
    }
    if (exp == 0) {
        return (precision == Precision::Float32)
            ? trConv("Exp [Bits 30-23]: 0 (Subnormal, 2^-126)")
            : trConv("Exp [Bits 62-52]: 0 (Subnormal, 2^-1022)");
    }
    const int actual = static_cast<int>(exp) - spec.bias;
    return (precision == Precision::Float32)
        ? trConv("Exp [Bits 30-23]: %1 (Actual: %1 - 127 = %2, 2^%2)").arg(exp).arg(actual)
        : trConv("Exp [Bits 62-52]: %1 (Actual: %1 - 1023 = %2, 2^%2)").arg(exp).arg(actual);
}

QString buildFormulaText(Precision precision, uint64_t sign, uint64_t exp, uint64_t frac,
                         const QString& fracHex, const QString& valStr, const BitfieldSpec& spec) {
    if (exp == spec.maxExp) {
        if (frac == 0) return trConv("Formula: (-1)^%1 × ∞ = %2").arg(sign).arg(valStr);
        return (precision == Precision::Float32)
            ? trConv("Formula: NaN (Exp = 0xFF, Frac = 0x%1 ≠ 0)").arg(fracHex)
            : trConv("Formula: NaN (Exp = 0x7FF, Frac = 0x%1 ≠ 0)").arg(fracHex);
    }
    if (exp == 0) {
        if (frac == 0) {
            return trConv("Formula: (-1)^%1 × 0 = %2").arg(sign).arg(sign == 0 ? QStringLiteral("0") : QStringLiteral("-0"));
        }
        return (precision == Precision::Float32)
            ? trConv("Formula: (-1)^%1 × 2^(-126) × (0 + 0x%2/2^23) = %3").arg(sign).arg(fracHex, valStr)
            : trConv("Formula: (-1)^%1 × 2^(-1022) × (0 + 0x%2/2^52) = %3").arg(sign).arg(fracHex, valStr);
    }
    return (precision == Precision::Float32)
        ? trConv("Formula: (-1)^%1 × 2^(%2 - 127) × (1 + 0x%3/2^23) = %4").arg(sign).arg(exp).arg(fracHex, valStr)
        : trConv("Formula: (-1)^%1 × 2^(%2 - 1023) × (1 + Frac) = %3").arg(sign).arg(exp).arg(valStr);
}

BitfieldProjection buildBitfield(uint64_t rawData, Precision precision) {
    const BitfieldSpec spec = (precision == Precision::Float32)
        ? BitfieldSpec{32, 8, 23, 127, 6, 7, 0xFFULL}
        : BitfieldSpec{64, 11, 52, 1023, 13, 15, 0x7FFULL};
    const uint64_t sign = (rawData >> (spec.totalBits - 1)) & 0x01ULL;
    const uint64_t exp = (rawData >> spec.fracBits) & spec.maxExp;
    const uint64_t frac = rawData & ((1ULL << spec.fracBits) - 1ULL);

    double fracVal = 0.0;
    for (int i = 0; i < spec.fracBits; ++i) {
        if ((frac >> (spec.fracBits - 1 - i)) & 1ULL) fracVal += std::pow(2.0, -(i + 1));
    }
    const double significand = (exp == 0) ? fracVal : (1.0 + fracVal);
    const QString fracHex = QString::number(frac, 16).toUpper();
    const QString fracHexPadded = fracHex.rightJustified(spec.fracHexDigits, QLatin1Char('0'));

    double val = 0.0;
    if (precision == Precision::Float32) {
        float fVal = 0.0f;
        std::memcpy(&fVal, &rawData, 4);
        val = fVal;
    } else {
        std::memcpy(&val, &rawData, 8);
    }

    const QString signSign = (sign == 0) ? trConv("Positive +") : trConv("Negative -");
    BitfieldProjection out;
    out.signBits = QString::number(sign, 2);
    out.expBits = QString::number(exp, 2).rightJustified(spec.expBits, QLatin1Char('0'));
    out.fracBits = QString::number(frac, 2).rightJustified(spec.fracBits, QLatin1Char('0'));
    out.signText = (precision == Precision::Float32)
        ? trConv("Sign [Bit 31]: %1 (%2)").arg(sign).arg(signSign)
        : trConv("Sign [Bit 63]: %1 (%2)").arg(sign).arg(signSign);
    out.expText = buildExpText(precision, exp, frac, spec);
    out.fracText = (precision == Precision::Float32)
        ? trConv("Mantissa [Bits 22-0]: %1 (Significand: %2)").arg(fracHexPadded).arg(significand, 0, 'g', 8)
        : trConv("Mantissa [Bits 51-0]: %1 (Significand: %2)").arg(fracHexPadded).arg(significand, 0, 'g', 15);
    const QString formattedVal = formatDouble(val, spec.sigDigits);
    out.formulaText = buildFormulaText(precision, sign, exp, frac, fracHex, formattedVal, spec);
    if (exp == spec.maxExp) {
        out.valueClass = (frac == 0) ? ValueClass::Infinity : ValueClass::NaN;
        out.classLabel = (frac == 0) ? trConv("Infinity") : trConv("NaN");
        out.cLiteralText = (frac == 0)
            ? (sign == 0 ? QStringLiteral("INFINITY") : QStringLiteral("-INFINITY"))
            : QStringLiteral("NAN");
    } else if (exp == 0) {
        out.valueClass = (frac == 0) ? ValueClass::Zero : ValueClass::Subnormal;
        out.classLabel = (frac == 0) ? trConv("Zero") : trConv("Subnormal");
        const QString zeroLit = (sign == 0) ? QStringLiteral("0.0") : QStringLiteral("-0.0");
        const QString baseLit = (frac == 0) ? zeroLit : formattedVal;
        out.cLiteralText = (precision == Precision::Float32) ? (baseLit + QLatin1Char('f')) : baseLit;
    } else {
        out.valueClass = ValueClass::Normal;
        out.classLabel = trConv("Normal");
        const QString baseLit = formattedVal.contains(QLatin1Char('.')) || formattedVal.contains(QLatin1Char('e')) ||
                                formattedVal.contains(QLatin1Char('E'))
            ? formattedVal
            : (formattedVal + QStringLiteral(".0"));
        out.cLiteralText = (precision == Precision::Float32) ? (baseLit + QLatin1Char('f')) : baseLit;
    }
    return out;
}

} // namespace

uint64_t defaultRawData(Precision precision) noexcept {
    return rawFromDouble(123.456, precision);
}

uint64_t rawFromDouble(double value, Precision precision) noexcept {
    if (precision == Precision::Float32) {
        const float fVal = static_cast<float>(value);
        uint32_t u32 = 0;
        std::memcpy(&u32, &fVal, 4);
        return u32;
    }
    uint64_t u64 = 0;
    std::memcpy(&u64, &value, 8);
    return u64;
}

InputParseResult parseInput(InputField field, const QString& text, Precision precision) {
    switch (field) {
    case InputField::FloatText:
        return parseFloatText(text, precision);
    case InputField::HexText:
        return parseHexText(text, precision);
    case InputField::SignedIntText:
        return parseSignedText(text, precision);
    case InputField::UnsignedIntText:
        return parseUnsignedText(text, precision);
    }
    return {};
}

ConversionSnapshot buildSnapshot(uint64_t rawData, Precision precision) {
    return {
        buildInputFields(rawData, precision),
        buildMatrixRows(rawData, precision),
        buildBitfield(rawData, precision)
    };
}

} // namespace modbus::analyzer::ieee754
