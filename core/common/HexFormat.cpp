// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "HexFormat.h"
#include <QByteArray>

namespace core::common::hex {

QString hexSpaced(QByteArrayView data) {
    if (data.isEmpty()) {
        return {};
    }
    const QByteArray raw = QByteArray::fromRawData(data.data(), data.size());
    return QString::fromLatin1(raw.toHex(' ').toUpper());
}

QString hexCompact(QByteArrayView data) {
    if (data.isEmpty()) {
        return {};
    }
    const QByteArray raw = QByteArray::fromRawData(data.data(), data.size());
    return QString::fromLatin1(raw.toHex().toUpper());
}

QString hexPadded(quint64 value, int width) {
    return QString::number(value, 16).toUpper().rightJustified(width, QLatin1Char('0'));
}

} // namespace core::common::hex
