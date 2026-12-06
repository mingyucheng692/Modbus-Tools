// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QString>
#include <QVector>
#include <cstdint>

namespace modbus::analyzer::ieee754 {

enum class Precision {
    Float32,
    Float64
};

enum class InputField {
    FloatText,
    HexText,
    SignedIntText,
    UnsignedIntText
};

struct InputFieldsProjection {
    QString floatText;
    QString hexText;
    QString signedText;
    QString unsignedText;
};

enum class ValueClass {
    Normal,
    Subnormal,
    Zero,
    Infinity,
    NaN
};

struct EndianMatrixRow {
    QString orderLabel;
    QString fullDesc;
    QString rawHex;
    QString registerWords;
    QString rawRegisterWords;
    QString floatValue;
    QString signedValue;
    QString unsignedValue;
};

struct BitfieldProjection {
    QString signBits;
    QString expBits;
    QString fracBits;
    QString signText;
    QString expText;
    QString fracText;
    QString formulaText;
    ValueClass valueClass = ValueClass::Normal;
    QString classLabel;
    QString cLiteralText;
};

struct ConversionSnapshot {
    InputFieldsProjection inputs;
    QVector<EndianMatrixRow> matrixRows;
    BitfieldProjection bitfield;
};

struct InputParseResult {
    bool isValid = false;
    uint64_t rawData = 0;
    QString errorMessage;
};

[[nodiscard]] uint64_t defaultRawData(Precision precision) noexcept;
[[nodiscard]] uint64_t rawFromDouble(double value, Precision precision) noexcept;
[[nodiscard]] InputParseResult parseInput(InputField field, const QString& text, Precision precision);
[[nodiscard]] ConversionSnapshot buildSnapshot(uint64_t rawData, Precision precision);

} // namespace modbus::analyzer::ieee754
