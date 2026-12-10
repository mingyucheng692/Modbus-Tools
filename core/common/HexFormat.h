// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArrayView>
#include <QString>
#include <QtGlobal>

namespace core::common::hex {

/// Formats bytes as space-separated uppercase hex ("01 AB 0F").
/// Output is byte-for-byte identical to bytes.toHex(' ').toUpper().
[[nodiscard]] QString hexSpaced(QByteArrayView data);

/// Formats bytes as compact uppercase hex without spaces ("01AB0F").
/// Required for Modbus ASCII ':' frame payloads (do not substitute hexSpaced).
[[nodiscard]] QString hexCompact(QByteArrayView data);

/// Formats an unsigned integer as fixed-width zero-padded uppercase hex.
/// Output is byte-for-byte identical to QString::number(value, 16).toUpper().rightJustified(width, '0').
[[nodiscard]] QString hexPadded(quint64 value, int width);

} // namespace core::common::hex
