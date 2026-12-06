// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "analyzer/Ieee754ConverterModel.h"
#include <limits>

using namespace modbus::analyzer::ieee754;

TEST(Ieee754ConverterModelTest, Float32FourWayParseAndEndianPermutations) {
    const auto parsed = parseInput(InputField::FloatText, QStringLiteral("100.0"), Precision::Float32);
    ASSERT_TRUE(parsed.isValid);
    EXPECT_EQ(parsed.rawData, 0x42C80000ULL);

    const auto snap = buildSnapshot(parsed.rawData, Precision::Float32);
    EXPECT_EQ(snap.inputs.hexText, QStringLiteral("42 C8 00 00"));
    EXPECT_EQ(snap.inputs.signedText, QStringLiteral("1120403456"));
    EXPECT_EQ(snap.inputs.unsignedText, QStringLiteral("1120403456"));

    ASSERT_EQ(snap.matrixRows.size(), 4);
    EXPECT_EQ(snap.matrixRows[0].rawHex, QStringLiteral("42 C8 00 00"));
    EXPECT_EQ(snap.matrixRows[0].registerWords, QStringLiteral("R0: 42C8, R1: 0000"));
    EXPECT_EQ(snap.matrixRows[0].rawRegisterWords, QStringLiteral("42C8 0000"));
    EXPECT_EQ(snap.bitfield.valueClass, ValueClass::Normal);
    EXPECT_EQ(snap.bitfield.cLiteralText, QStringLiteral("100.0f"));
    EXPECT_EQ(snap.matrixRows[1].rawHex, QStringLiteral("00 00 42 C8"));
    EXPECT_EQ(snap.matrixRows[2].rawHex, QStringLiteral("C8 42 00 00"));
    EXPECT_EQ(snap.matrixRows[3].rawHex, QStringLiteral("00 00 C8 42"));
}

TEST(Ieee754ConverterModelTest, Float64SignedHexUnsignedRoundTrip) {
    const auto fromHex = parseInput(InputField::HexText, QStringLiteral("3F F0 00 00 00 00 00 00"), Precision::Float64);
    ASSERT_TRUE(fromHex.isValid);
    EXPECT_EQ(fromHex.rawData, 0x3FF0000000000000ULL);

    const auto snap = buildSnapshot(fromHex.rawData, Precision::Float64);
    EXPECT_EQ(snap.inputs.floatText, QStringLiteral("1"));
    ASSERT_EQ(snap.matrixRows.size(), 4);
    EXPECT_EQ(snap.matrixRows[1].registerWords, QStringLiteral("R0: 0000, R1: 0000, R2: 0000, R3: 3FF0"));

    const auto negZero = rawFromDouble(-0.0, Precision::Float64);
    const auto negSnap = buildSnapshot(negZero, Precision::Float64);
    EXPECT_EQ(negSnap.bitfield.signBits, QStringLiteral("1"));
    EXPECT_TRUE(negSnap.bitfield.formulaText.contains(QStringLiteral("-0")));
}

TEST(Ieee754ConverterModelTest, SubnormalSpecialValuesAndInvalidRejections) {
    const auto subnormal32 = parseInput(InputField::HexText, QStringLiteral("00000001"), Precision::Float32);
    ASSERT_TRUE(subnormal32.isValid);
    const auto subSnap = buildSnapshot(subnormal32.rawData, Precision::Float32);
    EXPECT_TRUE(subSnap.bitfield.expText.contains(QStringLiteral("Subnormal")));
    EXPECT_TRUE(subSnap.bitfield.formulaText.contains(QStringLiteral("2^(-126)")));

    const auto inf64 = parseInput(InputField::FloatText, QStringLiteral("-inf"), Precision::Float64);
    ASSERT_TRUE(inf64.isValid);
    const auto infSnap = buildSnapshot(inf64.rawData, Precision::Float64);
    EXPECT_EQ(infSnap.inputs.floatText, QStringLiteral("-Infinity"));
    EXPECT_TRUE(infSnap.bitfield.expText.contains(QStringLiteral("0x7FF")));

    const auto nan32 = parseInput(InputField::FloatText, QStringLiteral("nan"), Precision::Float32);
    ASSERT_TRUE(nan32.isValid);
    EXPECT_EQ(buildSnapshot(nan32.rawData, Precision::Float32).inputs.floatText, QStringLiteral("NaN"));

    EXPECT_FALSE(parseInput(InputField::FloatText, QStringLiteral("not-a-num"), Precision::Float32).isValid);
    EXPECT_FALSE(parseInput(InputField::HexText, QStringLiteral("ZZZZ"), Precision::Float32).isValid);
    EXPECT_FALSE(parseInput(InputField::SignedIntText, QStringLiteral("99999999999999"), Precision::Float32).isValid);
    EXPECT_FALSE(parseInput(InputField::UnsignedIntText, QStringLiteral("-1"), Precision::Float64).isValid);
}
