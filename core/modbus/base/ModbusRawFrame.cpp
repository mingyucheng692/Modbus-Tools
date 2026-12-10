// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusRawFrame.h"
#include "ModbusDataCodec.h"
#include "common/ByteCodec.h"
#include "common/HexFormat.h"

namespace modbus::base::raw_frame {

QByteArray parsePayload(QStringView text, Framing framing) {
    const QStringView trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (framing == Framing::Ascii && trimmed.startsWith(QLatin1Char(':'))) {
        return ::core::common::byte_codec::parseStrictHex(trimmed.sliced(1)).valueOr(QByteArray{});
    }
    return data_codec::parseHex(trimmed.toString());
}

QByteArray toWirePayload(const QByteArray& binary, Framing framing) {
    if (binary.isEmpty()) {
        return {};
    }
    if (framing == Framing::Ascii) {
        QByteArray wire;
        wire.reserve(1 + binary.size() * 2 + 2);
        wire.append(':');
        wire.append(::core::common::hex::hexCompact(binary).toLatin1());
        wire.append("\r\n");
        return wire;
    }
    return binary;
}

} // namespace modbus::base::raw_frame
