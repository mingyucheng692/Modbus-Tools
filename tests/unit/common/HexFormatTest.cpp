// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "common/HexFormat.h"

namespace core::common::hex {

TEST(HexFormatTest, HexSpaced_MatchesLegacyToHexSpacedUpper) {
    EXPECT_TRUE(hexSpaced(QByteArray()).isEmpty());
    const QByteArray sample = QByteArray::fromHex("00010fabff");
    EXPECT_EQ(hexSpaced(sample), QString::fromLatin1(sample.toHex(' ').toUpper()));
    EXPECT_EQ(hexSpaced(sample), QStringLiteral("00 01 0F AB FF"));
}

TEST(HexFormatTest, HexCompact_MatchesLegacyToHexUpper) {
    EXPECT_TRUE(hexCompact(QByteArray()).isEmpty());
    const QByteArray sample = QByteArray::fromHex("00010fabff");
    EXPECT_EQ(hexCompact(sample), QString::fromLatin1(sample.toHex().toUpper()));
    EXPECT_EQ(hexCompact(sample), QStringLiteral("00010FABFF"));
}

TEST(HexFormatTest, HexPadded_MatchesLegacyNumberUpperRightJustified) {
    EXPECT_EQ(hexPadded(0, 4), QStringLiteral("0000"));
    EXPECT_EQ(hexPadded(0x0A, 2), QString::number(0x0A, 16).toUpper().rightJustified(2, QLatin1Char('0')));
    EXPECT_EQ(hexPadded(0x12AB, 4), QStringLiteral("12AB"));
    // Width smaller than actual digit count must not truncate
    EXPECT_EQ(hexPadded(0x12345, 2), QStringLiteral("12345"));
    EXPECT_EQ(hexPadded(0x12345, 2), QString::number(0x12345, 16).toUpper().rightJustified(2, QLatin1Char('0')));
    // 64-bit value
    EXPECT_EQ(hexPadded(0xDEADBEEFCAFEBABEULL, 16), QStringLiteral("DEADBEEFCAFEBABE"));
}

} // namespace core::common::hex
