// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusDataCodec.h"
#include "ModbusEndianCodec.h"
#include "ModbusFunctionTraits.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <limits>
#include <utility>

// NOTE: All QCoreApplication::translate() calls in this file intentionally preserve the
// legacy "ui::common::ModbusDataHelper" context string so the 7 existing zh_CN / zh_TW
// translation entries remain intact without i18n churn.
namespace modbus::base::data_codec {

namespace {
constexpr char kLegacyModbusDataHelperTrContext[] = "ui::common::ModbusDataHelper";
} // namespace

QByteArray parseHex(const QString& input) {
    QString cleaned = input;
    cleaned.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
    if (cleaned.isEmpty()) {
        return {};
    }
    if (cleaned.size() % 2 == 1) {
        cleaned.prepend(QLatin1Char('0'));
    }
    return QByteArray::fromHex(cleaned.toLatin1());
}

int parseSmartInt(const QString& input, bool* ok) {
    if (ok) {
        *ok = false;
    }
    const QString s = input.trimmed();
    if (s.isEmpty()) {
        return 0;
    }

    const bool has0x = s.startsWith(QLatin1String("0x"), Qt::CaseInsensitive);
    const bool hasH = s.endsWith(QLatin1Char('h'), Qt::CaseInsensitive);
    if (has0x && hasH) {
        return 0;
    }

    bool parseOk = false;
    int val = 0;
    if (has0x || hasH) {
        const QString hexBody = (has0x ? s.mid(2) : s.left(s.length() - 1)).trimmed();
        if (hexBody.startsWith(QLatin1Char('+')) || hexBody.startsWith(QLatin1Char('-'))) {
            return 0;
        }
        val = hexBody.toInt(&parseOk, 16);
    } else {
        val = s.toInt(&parseOk, 10);
    }
    if (ok) {
        *ok = parseOk;
    }
    return val;
}

QByteArray applyCoilTailMask(QByteArray bytes, int quantity) {
    if (bytes.isEmpty() || quantity <= 0 || (quantity % 8) == 0) {
        return bytes;
    }
    const auto mask = static_cast<uint8_t>((1U << (quantity % 8)) - 1U);
    bytes[bytes.size() - 1] = static_cast<char>(static_cast<uint8_t>(bytes.back()) & mask);
    return bytes;
}

QByteArray packCoilBitsLsb(QStringView bits, int quantity) {
    if (quantity <= 0) {
        return {};
    }
    const int byteCount = (quantity <= std::numeric_limits<uint16_t>::max())
        ? function_traits::coilByteCount(static_cast<uint16_t>(quantity))
        : ((quantity + 7) >> 3);
    QByteArray payload(byteCount, 0);
    const int bitCount = static_cast<int>(std::min<qsizetype>(bits.size(), quantity));
    for (int i = 0; i < bitCount; ++i) {
        if (bits.at(i) == QLatin1Char('1')) {
            payload[i / 8] = static_cast<char>(payload.at(i / 8) | (1 << (i % 8)));
        }
    }
    return applyCoilTailMask(std::move(payload), quantity);
}

QString convertRadix(const QString& text, int fromRadix, int toRadix) {
    const QString trimmed = text.trimmed();
    const auto isValidRadix = [](int r) noexcept { return r == 10 || r == 16 || r == 2; };
    if (trimmed.isEmpty() || fromRadix == toRadix || !isValidRadix(fromRadix) || !isValidRadix(toRadix)) {
        return trimmed;
    }

    const QStringList parts = trimmed.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return {};
    }

    QStringList resultParts;
    resultParts.reserve(parts.size());

    for (const QString& part : parts) {
        QString s = part;
        if (fromRadix == 16) {
            if (s.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) {
                s = s.mid(2);
            } else if (s.endsWith(QLatin1Char('h'), Qt::CaseInsensitive) ||
                       s.endsWith(QLatin1Char('H'), Qt::CaseInsensitive)) {
                s = s.left(s.length() - 1);
            }
        } else if (fromRadix == 2) {
            if (s.startsWith(QLatin1String("0b"), Qt::CaseInsensitive)) {
                s = s.mid(2);
            }
        }
        bool ok = false;
        const uint32_t val = s.toUInt(&ok, fromRadix);
        if (!ok || val > std::numeric_limits<uint16_t>::max()) {
            return trimmed;
        }
        if (toRadix == 16) {
            resultParts.append(QString::number(val, 16).toUpper());
        } else if (toRadix == 2) {
            resultParts.append(QString::number(val, 2).rightJustified(16, QLatin1Char('0')));
        } else {
            resultParts.append(QString::number(val, 10));
        }
    }

    return resultParts.join(QLatin1Char(' '));
}

::common::Result<QByteArray, QString> packCoilBits(const QString& bitStr, int expectedQuantity) {
    if (expectedQuantity <= 0) {
        return ::common::Result<QByteArray, QString>::err(
            QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Expected quantity must be greater than zero"));
    }

    QString cleaned = bitStr;
    cleaned.remove(QRegularExpression(QStringLiteral("[\\s,;]+")));

    for (const QChar& ch : cleaned) {
        if (ch != QLatin1Char('0') && ch != QLatin1Char('1')) {
            return ::common::Result<QByteArray, QString>::err(
                QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Invalid bit character: only '0' and '1' are allowed"));
        }
    }

    if (cleaned.length() != expectedQuantity) {
        return ::common::Result<QByteArray, QString>::err(
            QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Bit count (%1) does not match expected quantity (%2)")
                .arg(cleaned.length())
                .arg(expectedQuantity));
    }

    // UI path previously zero-filled byteCount = coilByteCount(qty) and only set bits 0..qty-1,
    // which is implicitly equivalent to packCoilBitsLsb's explicit applyCoilTailMask.
    return ::common::Result<QByteArray, QString>::ok(packCoilBitsLsb(cleaned, expectedQuantity));
}

::common::Result<QByteArray, QString> parseRegisterWords(
    const QString& text, int radix, int expectedQuantity) {
    if (expectedQuantity <= 0) {
        return ::common::Result<QByteArray, QString>::err(
            QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Expected quantity must be greater than zero"));
    }
    if (radix != 10 && radix != 16 && radix != 2) {
        return ::common::Result<QByteArray, QString>::err(
            QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Unsupported radix (only 10, 16, and 2 supported)"));
    }

    const QStringList parts = text.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (parts.size() != expectedQuantity) {
        return ::common::Result<QByteArray, QString>::err(
            QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Word count (%1) does not match expected quantity (%2)")
                .arg(parts.size())
                .arg(expectedQuantity));
    }

    QByteArray result;
    result.reserve(expectedQuantity * 2);

    for (const QString& part : parts) {
        QString s = part;
        if (radix == 16) {
            if (s.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) {
                s = s.mid(2);
            } else if (s.endsWith(QLatin1Char('h'), Qt::CaseInsensitive) ||
                       s.endsWith(QLatin1Char('H'), Qt::CaseInsensitive)) {
                s = s.left(s.length() - 1);
            }
        } else if (radix == 2) {
            if (s.startsWith(QLatin1String("0b"), Qt::CaseInsensitive)) {
                s = s.mid(2);
            }
        }
        bool ok = false;
        const uint32_t val = s.toUInt(&ok, radix);
        if (!ok || val > std::numeric_limits<uint16_t>::max()) {
            return ::common::Result<QByteArray, QString>::err(
                QCoreApplication::translate(kLegacyModbusDataHelperTrContext, "Invalid register value: '%1'").arg(part));
        }
        appendBigEndian(result, static_cast<uint16_t>(val));
    }

    return ::common::Result<QByteArray, QString>::ok(result);
}

} // namespace modbus::base::data_codec
