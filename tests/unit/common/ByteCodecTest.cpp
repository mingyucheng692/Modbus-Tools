// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "common/ByteCodec.h"

namespace core::common::byte_codec {

TEST(ByteCodecTest, ParseStrictHex_ValidAndErrorCases) {
    const auto emptyRes = parseStrictHex(QStringLiteral("   \t\r\n "));
    ASSERT_TRUE(emptyRes.isErr());
    EXPECT_EQ(emptyRes.error().error, HexParseError::Empty);

    const auto badCharRes = parseStrictHex(QStringLiteral("01 2G"));
    ASSERT_TRUE(badCharRes.isErr());
    EXPECT_EQ(badCharRes.error().error, HexParseError::InvalidCharacter);
    EXPECT_EQ(badCharRes.error().invalidChar, QLatin1Char('G'));

    const auto oddRes = parseStrictHex(QStringLiteral("01 2"));
    ASSERT_TRUE(oddRes.isErr());
    EXPECT_EQ(oddRes.error().error, HexParseError::OddDigitCount);

    const auto okRes = parseStrictHex(QStringLiteral("01 03\t00\n0a ff"));
    ASSERT_TRUE(okRes.isOk());
    EXPECT_EQ(okRes.value(), QByteArray::fromHex("0103000AFF"));
}

TEST(ByteCodecTest, FormatHex_FormatsSpacingAndCase) {
    EXPECT_TRUE(formatHex(QByteArray()).isEmpty());
    const QByteArray payload = QByteArray::fromHex("01ab0f");
    EXPECT_EQ(formatHex(payload, true), QStringLiteral("01 AB 0F"));
    EXPECT_EQ(formatHex(payload, false), QStringLiteral("01 ab 0f"));
}

TEST(ByteCodecTest, EncodeDecodeText_RespectsEncodingBoundaries) {
    EXPECT_EQ(textEncodingFromInt(0), TextEncoding::Utf8);
    EXPECT_EQ(textEncodingFromInt(1), TextEncoding::Latin1);
    EXPECT_EQ(textEncodingFromInt(3), TextEncoding::Ascii);
    EXPECT_EQ(textEncodingFromInt(99), TextEncoding::Utf8);

    const QString utf8Text = QStringLiteral("温度: 25C");
    const QByteArray utf8Bytes = encodeText(utf8Text, TextEncoding::Utf8);
    EXPECT_EQ(decodeText(utf8Bytes, TextEncoding::Utf8), utf8Text);

    const QString latin1Text = QString(QChar(0xE9)) + QStringLiteral("中");
    const QByteArray latin1Bytes = encodeText(latin1Text, TextEncoding::Latin1);
    EXPECT_EQ(latin1Bytes, QByteArray::fromHex("E93F"));
    EXPECT_EQ(decodeText(QByteArray::fromHex("E9"), TextEncoding::Latin1), QString(QChar(0xE9)));

    const QByteArray asciiBytes = encodeText(latin1Text, TextEncoding::Ascii);
    EXPECT_EQ(asciiBytes, QByteArrayLiteral("??"));
    EXPECT_EQ(decodeText(QByteArray::fromHex("41E9"), TextEncoding::Ascii), QStringLiteral("A?"));
}

TEST(ByteCodecTest, FormatSingleLineAscii_EscapesControlsAndPreservesUtf8) {
    EXPECT_TRUE(formatSingleLineAscii(QByteArray()).isEmpty());

    const QByteArray ctrlPayload = QByteArrayLiteral("OK\r\n\t") + QByteArray::fromHex("001B7F");
    EXPECT_EQ(formatSingleLineAscii(ctrlPayload, TextEncoding::Ascii),
              QStringLiteral("OK\\r\\n\\t\\x00\\x1B\\x7F"));

    const QString utf8Msg = QStringLiteral("状态OK\r\n");
    EXPECT_EQ(formatSingleLineAscii(utf8Msg.toUtf8(), TextEncoding::Utf8),
              QStringLiteral("状态OK\\r\\n"));

    // Latin-1 C1 control character (0x85) must be escaped while 0xE9 stays printable.
    EXPECT_EQ(formatSingleLineAscii(QByteArray::fromHex("85E9"), TextEncoding::Latin1),
              QStringLiteral("\\x85") + QString(QChar(0xE9)));

    // Unicode line separator U+2028 in UTF-8 must be escaped to preserve single-line layout.
    EXPECT_EQ(formatSingleLineAscii(QString(QChar(0x2028)).toUtf8(), TextEncoding::Utf8),
              QStringLiteral("\\u2028"));
}

TEST(ByteCodecTest, FormatHexAsciiPreview_MapsNonPrintableToDots) {
    EXPECT_TRUE(formatHexAsciiPreview(QByteArray()).isEmpty());
    const QByteArray raw = QByteArrayLiteral("AB\r\n") + QByteArray::fromHex("00807E7F");
    EXPECT_EQ(formatHexAsciiPreview(raw), QStringLiteral("AB....~."));
}

} // namespace core::common::byte_codec
