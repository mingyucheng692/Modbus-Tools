// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "modbus/base/ModbusDataCodec.h"

using namespace modbus::base;

TEST(ModbusDataCodecTest, ParseHex) {
    EXPECT_EQ(data_codec::parseHex("01 23 AB"), QByteArray::fromHex("0123AB"));
    EXPECT_EQ(data_codec::parseHex("1 23 AB"), QByteArray::fromHex("0123AB"));
    EXPECT_EQ(data_codec::parseHex("G1 23"), QByteArray::fromHex("0123"));
    EXPECT_TRUE(data_codec::parseHex("   ").isEmpty());
}

TEST(ModbusDataCodecTest, ParseSmartInt) {
    bool ok = false;
    EXPECT_EQ(data_codec::parseSmartInt("0x12", &ok), 0x12);
    EXPECT_TRUE(ok);

    EXPECT_EQ(data_codec::parseSmartInt("12H", &ok), 0x12);
    EXPECT_TRUE(ok);

    EXPECT_EQ(data_codec::parseSmartInt("18", &ok), 18);
    EXPECT_TRUE(ok);

    data_codec::parseSmartInt("0x12H", &ok);
    EXPECT_FALSE(ok);

    // Signed hex literals must be rejected in 0x and H modes.
    data_codec::parseSmartInt("0x-10", &ok);
    EXPECT_FALSE(ok);
    data_codec::parseSmartInt("0x+10", &ok);
    EXPECT_FALSE(ok);
    data_codec::parseSmartInt("-10H", &ok);
    EXPECT_FALSE(ok);
    data_codec::parseSmartInt("+10H", &ok);
    EXPECT_FALSE(ok);
}

TEST(ModbusDataCodecTest, ConvertRadix) {
    // Single values
    EXPECT_EQ(data_codec::convertRadix("1000", 10, 16), "3E8");
    EXPECT_EQ(data_codec::convertRadix("3E8", 16, 10), "1000");
    EXPECT_EQ(data_codec::convertRadix("0x3E8", 16, 10), "1000");
    EXPECT_EQ(data_codec::convertRadix("3E8H", 16, 10), "1000");

    // Multi-value list
    EXPECT_EQ(data_codec::convertRadix("10 20 30", 10, 16), "A 14 1E");
    EXPECT_EQ(data_codec::convertRadix("0A, 14, 1E", 16, 10), "10 20 30");

    // Binary radix conversions (16-bit padded)
    EXPECT_EQ(data_codec::convertRadix("1234", 10, 16), "4D2");
    EXPECT_EQ(data_codec::convertRadix("1234", 10, 2), "0000010011010010");
    EXPECT_EQ(data_codec::convertRadix("0000010011010010", 2, 10), "1234");
    EXPECT_EQ(data_codec::convertRadix("0b0000010011010010", 2, 16), "4D2");

    // Same radix returns trimmed
    EXPECT_EQ(data_codec::convertRadix("  1000  ", 10, 10), "1000");

    // Invalid / overflow preserves original
    EXPECT_EQ(data_codec::convertRadix("70000", 10, 16), "70000");
    EXPECT_EQ(data_codec::convertRadix("ZZZ", 16, 10), "ZZZ");
}

TEST(ModbusDataCodecTest, ApplyCoilTailMask_And_PackCoilBitsLsb) {
    // Tail mask preserves full byte when quantity % 8 == 0
    EXPECT_EQ(data_codec::applyCoilTailMask(QByteArray::fromHex("FF"), 8), QByteArray::fromHex("FF"));
    // Masks bits above quantity % 8
    EXPECT_EQ(data_codec::applyCoilTailMask(QByteArray::fromHex("FF"), 3), QByteArray::fromHex("07"));
    EXPECT_EQ(data_codec::applyCoilTailMask(QByteArray::fromHex("FFFF"), 9), QByteArray::fromHex("FF01"));
    EXPECT_TRUE(data_codec::applyCoilTailMask(QByteArray(), 3).isEmpty());

    // Direct LSB packing
    EXPECT_EQ(data_codec::packCoilBitsLsb(QStringLiteral("110100001"), 9), QByteArray::fromHex("0B01"));
}

TEST(ModbusDataCodecTest, PackCoilBits_GoldenVectorAndInvariants) {
    // Golden vector: 110100001 (9 bits) -> 0x0B, 0x01 per IEC 61158 LSB-first
    auto res = data_codec::packCoilBits("110100001", 9);
    ASSERT_TRUE(res.isOk());
    ASSERT_EQ(res.value().size(), 2);
    EXPECT_EQ(static_cast<uint8_t>(res.value()[0]), 0x0B);
    EXPECT_EQ(static_cast<uint8_t>(res.value()[1]), 0x01);

    // With delimiters
    auto resDelim = data_codec::packCoilBits("1 1 0 1 0 0 0 0 1", 9);
    ASSERT_TRUE(resDelim.isOk());
    EXPECT_EQ(resDelim.value(), res.value());

    // Single bit
    auto res1 = data_codec::packCoilBits("1", 1);
    ASSERT_TRUE(res1.isOk());
    ASSERT_EQ(res1.value().size(), 1);
    EXPECT_EQ(static_cast<uint8_t>(res1.value()[0]), 0x01);

    // Full 8 bits
    auto res8 = data_codec::packCoilBits("10000001", 8);
    ASSERT_TRUE(res8.isOk());
    ASSERT_EQ(res8.value().size(), 1);
    EXPECT_EQ(static_cast<uint8_t>(res8.value()[0]), 0x81);

    // Errors
    EXPECT_TRUE(data_codec::packCoilBits("110100001", 8).isErr()); // Quantity mismatch
    EXPECT_TRUE(data_codec::packCoilBits("10120000", 8).isErr());  // Non-bit character
    EXPECT_TRUE(data_codec::packCoilBits("1", 0).isErr());         // Invalid quantity
}

TEST(ModbusDataCodecTest, ParseRegisterWords) {
    // Decimal parsing
    auto resDec = data_codec::parseRegisterWords("1000 2000", 10, 2);
    ASSERT_TRUE(resDec.isOk());
    ASSERT_EQ(resDec.value().size(), 4);
    EXPECT_EQ(static_cast<uint8_t>(resDec.value()[0]), 0x03);
    EXPECT_EQ(static_cast<uint8_t>(resDec.value()[1]), 0xE8);
    EXPECT_EQ(static_cast<uint8_t>(resDec.value()[2]), 0x07);
    EXPECT_EQ(static_cast<uint8_t>(resDec.value()[3]), 0xD0);

    // Hex parsing
    auto resHex = data_codec::parseRegisterWords("0x0102, 0x0304", 16, 2);
    ASSERT_TRUE(resHex.isOk());
    ASSERT_EQ(resHex.value().size(), 4);
    EXPECT_EQ(static_cast<uint8_t>(resHex.value()[0]), 0x01);
    EXPECT_EQ(static_cast<uint8_t>(resHex.value()[1]), 0x02);
    EXPECT_EQ(static_cast<uint8_t>(resHex.value()[2]), 0x03);
    EXPECT_EQ(static_cast<uint8_t>(resHex.value()[3]), 0x04);

    // Binary parsing (radix 2)
    auto resBin = data_codec::parseRegisterWords("0000010011010010 0b0000000000000001", 2, 2);
    ASSERT_TRUE(resBin.isOk());
    ASSERT_EQ(resBin.value().size(), 4);
    EXPECT_EQ(static_cast<uint8_t>(resBin.value()[0]), 0x04);
    EXPECT_EQ(static_cast<uint8_t>(resBin.value()[1]), 0xD2);
    EXPECT_EQ(static_cast<uint8_t>(resBin.value()[2]), 0x00);
    EXPECT_EQ(static_cast<uint8_t>(resBin.value()[3]), 0x01);

    // Errors
    EXPECT_TRUE(data_codec::parseRegisterWords("1000", 10, 2).isErr());       // Quantity mismatch
    EXPECT_TRUE(data_codec::parseRegisterWords("70000", 10, 1).isErr());      // 16-bit Overflow
    EXPECT_TRUE(data_codec::parseRegisterWords("invalid", 10, 1).isErr());    // Invalid text
    EXPECT_TRUE(data_codec::parseRegisterWords("100", 8, 1).isErr());         // Unsupported radix
}
