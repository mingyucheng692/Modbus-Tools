// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ByteCodec.h"

namespace core::common::byte_codec {

namespace {

[[nodiscard]] bool isHexDigit(QChar ch) noexcept {
    const ushort code = ch.unicode();
    return (code >= '0' && code <= '9')
        || (code >= 'a' && code <= 'f')
        || (code >= 'A' && code <= 'F');
}

[[nodiscard]] bool isControlCodePoint(ushort code) noexcept {
    return code < 0x20 || (code >= 0x7F && code <= 0x9F) || code == 0x2028 || code == 0x2029;
}

void appendEscapedControl(QString& out, ushort code) {
    switch (code) {
    case '\r':
        out.append(QStringLiteral("\\r"));
        break;
    case '\n':
        out.append(QStringLiteral("\\n"));
        break;
    case '\t':
        out.append(QStringLiteral("\\t"));
        break;
    default:
        if (code <= 0xFF) {
            out.append(QStringLiteral("\\x"));
            out.append(QString::number(code, 16).rightJustified(2, QLatin1Char('0')).toUpper());
        } else {
            out.append(QStringLiteral("\\u"));
            out.append(QString::number(code, 16).rightJustified(4, QLatin1Char('0')).toUpper());
        }
        break;
    }
}

} // namespace

TextEncoding textEncodingFromInt(int value) noexcept {
    if (value == static_cast<int>(TextEncoding::Latin1)) {
        return TextEncoding::Latin1;
    }
    if (value == static_cast<int>(TextEncoding::Ascii)) {
        return TextEncoding::Ascii;
    }
    return TextEncoding::Utf8;
}

::common::Result<QByteArray, HexParseFailure> parseStrictHex(QStringView text) {
    QByteArray cleanHex;
    cleanHex.reserve(text.size());

    for (const QChar ch : text) {
        if (ch.isSpace()) {
            continue;
        }
        if (!isHexDigit(ch)) {
            return ::common::Result<QByteArray, HexParseFailure>::err(
                HexParseFailure{HexParseError::InvalidCharacter, ch});
        }
        cleanHex.append(static_cast<char>(ch.unicode()));
    }

    if (cleanHex.isEmpty()) {
        return ::common::Result<QByteArray, HexParseFailure>::err(
            HexParseFailure{HexParseError::Empty, {}});
    }
    if ((cleanHex.size() % 2) != 0) {
        return ::common::Result<QByteArray, HexParseFailure>::err(
            HexParseFailure{HexParseError::OddDigitCount, {}});
    }
    return ::common::Result<QByteArray, HexParseFailure>::ok(QByteArray::fromHex(cleanHex));
}

QString formatHex(QByteArrayView data, bool uppercase) {
    if (data.isEmpty()) {
        return {};
    }
    const QByteArray raw = QByteArray::fromRawData(data.data(), data.size());
    const QByteArray hex = raw.toHex(' ');
    return QString::fromLatin1(uppercase ? hex.toUpper() : hex);
}

QByteArray encodeText(QStringView text, TextEncoding encoding) {
    if (encoding == TextEncoding::Utf8) {
        return text.toUtf8();
    }
    const ushort maxCode = (encoding == TextEncoding::Ascii) ? 0x7F : 0xFF;
    QByteArray data;
    data.reserve(text.size());
    for (const QChar ch : text) {
        data.append(ch.unicode() <= maxCode ? static_cast<char>(ch.unicode()) : '?');
    }
    return data;
}

QString decodeText(QByteArrayView data, TextEncoding encoding) {
    if (encoding == TextEncoding::Latin1) {
        return QString::fromLatin1(data.data(), data.size());
    }
    if (encoding == TextEncoding::Ascii) {
        QString decoded;
        decoded.reserve(data.size());
        for (const char ch : data) {
            const auto byte = static_cast<unsigned char>(ch);
            decoded.append(byte <= 0x7F ? QChar::fromLatin1(ch) : QLatin1Char('?'));
        }
        return decoded;
    }
    return QString::fromUtf8(data.data(), data.size());
}

QString formatSingleLineAscii(QByteArrayView data, TextEncoding encoding) {
    if (data.isEmpty()) {
        return {};
    }
    const QString decoded = decodeText(data, encoding);
    QString out;
    out.reserve(decoded.size());
    for (const QChar ch : decoded) {
        const ushort code = ch.unicode();
        if (isControlCodePoint(code)) {
            appendEscapedControl(out, code);
        } else {
            out.append(ch);
        }
    }
    return out;
}

QString formatHexAsciiPreview(QByteArrayView data) {
    if (data.isEmpty()) {
        return {};
    }
    QString out;
    out.reserve(data.size());
    for (const char ch : data) {
        const auto byte = static_cast<unsigned char>(ch);
        out.append((byte >= 0x20 && byte <= 0x7E) ? QChar::fromLatin1(ch) : QLatin1Char('.'));
    }
    return out;
}

} // namespace core::common::byte_codec
