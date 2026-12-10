// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QString>
#include "common/Result.h"

namespace ui::common::data_helper {

// Parsing utilities for HEX and register/coil data across UI views.

// Parses HEX string into QByteArray (ignores non-HEX characters).
QByteArray parseHex(const QString& input);

// Parses string into integer with smart format detection (HEX 0x/H suffix, DEC).
int parseSmartInt(const QString& input, bool* ok = nullptr);

// Converts numbers in text between bases (10, 16, and 2).
[[nodiscard]] QString convertRadix(const QString& text, int fromRadix, int toRadix);

// Validates and packs bit string ('0'/'1') into LSB-first byte array.
[[nodiscard]] ::common::Result<QByteArray, QString> packCoilBits(const QString& bitStr, int expectedQuantity);

// Validates and parses register values into big-endian byte array.
[[nodiscard]] ::common::Result<QByteArray, QString> parseRegisterWords(const QString& text, int radix, int expectedQuantity);

} // namespace ui::common::data_helper
