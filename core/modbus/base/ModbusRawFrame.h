// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QStringView>

namespace modbus::base::raw_frame {

/// Two-value framing selector: core internally dispatches the 3-way rule
/// ("Ascii && ':' prefix -> strict hex; otherwise -> lenient hex").
/// Named Binary (rather than Raw) to avoid colliding with UI manual-frame
/// mode naming (isRawMode_ / rawTextEdit_).
enum class Framing {
    Ascii,
    Binary
};

/// Parses user-entered raw payload text according to framing:
/// - Empty or whitespace-only text -> empty QByteArray.
/// - Ascii with ':' prefix -> delegates to core::common::byte_codec::parseStrictHex
///   (rejects invalid characters and odd digit counts -> empty QByteArray).
/// - Ascii without ':' prefix / Binary -> delegates to data_codec::parseHex (lenient).
[[nodiscard]] QByteArray parsePayload(QStringView text, Framing framing);

/// Encodes binary payload bytes to wire representation:
/// - Empty binary -> always returns empty QByteArray (never produces ":\r\n").
/// - Ascii -> ':' + core::common::hex::hexCompact(binary) + "\r\n".
/// - Binary -> returns binary unchanged.
[[nodiscard]] QByteArray toWirePayload(const QByteArray& binary, Framing framing);

} // namespace modbus::base::raw_frame
