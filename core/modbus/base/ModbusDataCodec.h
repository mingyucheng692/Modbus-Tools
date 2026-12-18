// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringView>
#include "common/Result.h"

// Comparison of the three hex parsers in the codebase (contracts and boundaries):
//   1. data_codec::parseHex (lenient, this header): strips all non-hex characters, prepends '0'
//      if total digit count is odd, and does not fail (empty/non-hex input yields empty QByteArray).
//      Used for raw/lenient frame inputs.
//   2. frame_builder::parseBuilderHex (medium, FrameBuilderModel.cpp): splits on whitespace/comma/
//      semicolon, accepts optional "0x" prefix per token, rejects tokens with non-hex characters,
//      prepends '0' per odd-length token, and returns std::optional<QByteArray>. Used by frame builder.
//   3. byte_codec::parseStrictHex (strict, ByteCodec.h): rejects empty input, non-hex characters
//      beyond whitespace, and odd total digit count, returning Result<QByteArray, HexParseFailure>.
//      Used by strict hex byte-stream inputs and Modbus ASCII ':' frames.

namespace modbus::base::data_codec {

/// Parses HEX string into QByteArray (lenient: ignores non-HEX characters, left-pads odd length).
[[nodiscard]] QByteArray parseHex(const QString& input);

/// Parses string into integer with smart format detection (HEX 0x prefix or H suffix, else DEC).
int parseSmartInt(const QString& input, bool* ok = nullptr);

/// Masks unused high bits of the final coil byte when quantity is not a multiple of 8.
[[nodiscard]] QByteArray applyCoilTailMask(QByteArray bytes, int quantity);

/// Packs bit string ('0'/'1') into LSB-first coil bytes and applies coil tail masking.
[[nodiscard]] QByteArray packCoilBitsLsb(QStringView bits, int quantity);

/// Converts numbers in text between bases (10, 16, and 2).
[[nodiscard]] QString convertRadix(const QString& text, int fromRadix, int toRadix);

/// Validates and packs bit string ('0'/'1') into LSB-first byte array.
[[nodiscard]] ::common::Result<QByteArray, QString> packCoilBits(const QString& bitStr, int expectedQuantity);

/// Validates and parses register values into big-endian byte array.
[[nodiscard]] ::common::Result<QByteArray, QString> parseRegisterWords(const QString& text, int radix, int expectedQuantity);

} // namespace modbus::base::data_codec
