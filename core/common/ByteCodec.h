// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

// Basic hex stringification (`hexSpaced`, `hexCompact`, `hexPadded`) lives in
// `common/HexFormat.h` (`core::common::hex`).

#include <QByteArray>
#include <QByteArrayView>
#include <QChar>
#include <QString>
#include <QStringView>
#include "common/Result.h"

namespace core::common::byte_codec {

/// Character encoding options for generic serial/network text payload codecs.
/// Numeric values are persisted in config.ini and sendHistoryV2 and stay fixed
/// for backward compatibility.
enum class TextEncoding {
    Utf8 = 0,
    Latin1 = 1,
    // 2 reserved for removed legacy encoding (persisted in config.ini / sendHistoryV2)
    Ascii = 3
};

/// Failure categories for strict hexadecimal byte-stream parsing.
enum class HexParseError {
    None = 0,
    Empty,
    InvalidCharacter,
    OddDigitCount
};

struct HexParseFailure {
    HexParseError error = HexParseError::Empty;
    QChar invalidChar;
};

/// Maps persisted integer encoding codes to TextEncoding (defaults to Utf8).
[[nodiscard]] TextEncoding textEncodingFromInt(int value) noexcept;

/// Parses whitespace-separated hexadecimal pairs strictly; rejects non-hex characters and odd digit counts.
[[nodiscard]] ::common::Result<QByteArray, HexParseFailure> parseStrictHex(QStringView text);

/// Encodes Unicode text into raw bytes using the selected character encoding.
[[nodiscard]] QByteArray encodeText(QStringView text, TextEncoding encoding);

/// Decodes raw bytes into text using the selected character encoding.
[[nodiscard]] QString decodeText(QByteArrayView data, TextEncoding encoding);

/// Renders bytes as single-line readable text with visible escapes (\r, \n, \t, \xNN) for control characters.
[[nodiscard]] QString formatSingleLineAscii(QByteArrayView data, TextEncoding encoding = TextEncoding::Utf8);

/// Formats the fixed-width ASCII preview column for HEX+ASCII views (non-printable bytes map to '.').
[[nodiscard]] QString formatHexAsciiPreview(QByteArrayView data);

} // namespace core::common::byte_codec
