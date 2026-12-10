// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "modbus/base/ModbusRawFrame.h"
#include "modbus/base/ModbusDataCodec.h"
#include "common/ByteCodec.h"

using namespace modbus::base::raw_frame;

TEST(ModbusRawFrameTest, ParsePayload_EmptyAndColonStrictVsLenient) {
    EXPECT_TRUE(parsePayload(QStringLiteral(""), Framing::Ascii).isEmpty());
    EXPECT_TRUE(parsePayload(QStringLiteral("   \t\r\n "), Framing::Ascii).isEmpty());
    EXPECT_TRUE(parsePayload(QStringLiteral("   \t\r\n "), Framing::Binary).isEmpty());
    EXPECT_TRUE(parsePayload(QStringLiteral(":"), Framing::Ascii).isEmpty());
    EXPECT_TRUE(parsePayload(QStringLiteral(":\r\n"), Framing::Ascii).isEmpty());

    // Valid ':' ASCII frame with/without CRLF and mixed whitespace
    EXPECT_EQ(parsePayload(QStringLiteral(":010300000002FA\r\n"), Framing::Ascii),
              QByteArray::fromHex("010300000002FA"));
    EXPECT_EQ(parsePayload(QStringLiteral(" : 01 03\t0000 0002 FA "), Framing::Ascii),
              QByteArray::fromHex("010300000002FA"));

    // Odd digit count and invalid chars rejected on ':' ASCII branch
    EXPECT_TRUE(parsePayload(QStringLiteral(":013"), Framing::Ascii).isEmpty());
    EXPECT_TRUE(parsePayload(QStringLiteral(":01ZZ"), Framing::Ascii).isEmpty());
}

TEST(ModbusRawFrameTest, ParsePayload_ThreeStateStrictnessAndDelegationInvariants) {
    // Three-state regression:
    // 1. Ascii + ":01ZZ" -> empty (strict)
    // 2. Ascii + "01ZZ" (no ':' prefix) -> 0x01 (lenient)
    // 3. Binary + "01ZZ" -> 0x01 (lenient)
    EXPECT_TRUE(parsePayload(QStringLiteral(":01ZZ"), Framing::Ascii).isEmpty());
    EXPECT_EQ(parsePayload(QStringLiteral("01ZZ"), Framing::Ascii), QByteArray::fromHex("01"));
    EXPECT_EQ(parsePayload(QStringLiteral("01ZZ"), Framing::Binary), QByteArray::fromHex("01"));

    // Byte-for-byte parity with byte_codec::parseStrictHex on Ascii ':' branch
    for (const QString& body : {QStringLiteral("01 03 00 10"), QStringLiteral("01G2"), QStringLiteral("123"), QStringLiteral(" ")}) {
        const QString frame = QStringLiteral(":") + body;
        EXPECT_EQ(parsePayload(frame, Framing::Ascii),
                  ::core::common::byte_codec::parseStrictHex(body).valueOr(QByteArray{}));
    }

    // Byte-for-byte parity with data_codec::parseHex on Binary and non-':' Ascii branches
    for (const QString& text : {QStringLiteral("01 23 AB"), QStringLiteral("01ZZ"), QStringLiteral("1 23"), QStringLiteral("ZZZ")}) {
        EXPECT_EQ(parsePayload(text, Framing::Binary), ::modbus::base::data_codec::parseHex(text));
        EXPECT_EQ(parsePayload(text, Framing::Ascii), ::modbus::base::data_codec::parseHex(text));
    }
}

TEST(ModbusRawFrameTest, ToWirePayload_EmptyContractAndRoundTrip) {
    // Blocking contract: empty binary must return empty (never ":\r\n")
    EXPECT_TRUE(toWirePayload(QByteArray(), Framing::Ascii).isEmpty());
    EXPECT_TRUE(toWirePayload(QByteArray(), Framing::Binary).isEmpty());

    const QByteArray payload = QByteArray::fromHex("010300000002fa");
    const QByteArray asciiWire = toWirePayload(payload, Framing::Ascii);
    EXPECT_EQ(asciiWire, QByteArrayLiteral(":010300000002FA\r\n"));
    EXPECT_EQ(parsePayload(QString::fromLatin1(asciiWire), Framing::Ascii), payload);
    EXPECT_EQ(toWirePayload(payload, Framing::Binary), payload);
}
