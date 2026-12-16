// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "AnalyzerExporter.h"
#include "Config.h"
#include "infra/io/AtomicFileWriter.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSet>
#include <cmath>

namespace modbus::analyzer {

namespace {

// Appends "<what>: a, b, c" to warnings when names is not empty.
void addNamedWarning(QStringList& warnings, const QString& what, const QStringList& names) {
    if (!names.isEmpty()) {
        warnings.append(QStringLiteral("%1: %2").arg(what, names.join(QStringLiteral(", "))));
    }
}

QString mbmapRegisterLabel(const QJsonObject& reg) {
    const QString name = reg.value(QStringLiteral("name")).toString();
    return name.isEmpty() ? QStringLiteral("@%1").arg(reg.value(QStringLiteral("address")).toInt()) : name;
}

// Role: Reads an mbmap v2 register map into the analyzer's per-address metadata.
// A register this model cannot hold is left out and named in ImportResult::warnings.
ImportResult importMbmap(const QJsonObject& root) {
    ImportResult result;
    if (root.value(QStringLiteral("mbmap")).toInt() != 2) {
        result.error = QStringLiteral("Unsupported mbmap version (only version 2 is read)");
        return result;
    }
    const QJsonValue registersVal = root.value(QStringLiteral("registers"));
    if (!registersVal.isArray()) {
        result.error = QStringLiteral("Not a valid mbmap file: \"registers\" is missing");
        return result;
    }

    const int addressBase = root.value(QStringLiteral("address_base")).toInt(0) == 1 ? 1 : 0;
    const QString byteOrder = root.value(QStringLiteral("byte_order")).toString(QStringLiteral("big"));
    const QString wordOrder = root.value(QStringLiteral("word_order")).toString(QStringLiteral("big"));

    QStringList unsupportedType;
    QStringList bitFields;
    QStringList scaleFactor;
    QStringList outOfRange;
    QStringList duplicates;
    QStringList withOffset;
    bool otherOrder = byteOrder != QStringLiteral("big") || wordOrder != QStringLiteral("big");
    QSet<uint16_t> seen;

    for (const QJsonValue& value : registersVal.toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject reg = value.toObject();
        const QString label = mbmapRegisterLabel(reg);
        const QString typeName = reg.value(QStringLiteral("type")).toString(QStringLiteral("uint16")).toLower();

        const int rawAddress = reg.value(QStringLiteral("address")).toInt(-1) - addressBase;
        if (rawAddress < 0 || rawAddress > config::Modbus::kMaxAddress) {
            outOfRange.append(label);
            continue;
        }
        if (reg.contains(QStringLiteral("scale_factor"))) {
            scaleFactor.append(label);
            continue;
        }
        if (reg.contains(QStringLiteral("bits")) ||
            (reg.contains(QStringLiteral("bit")) && typeName != QStringLiteral("bool"))) {
            bitFields.append(label);
            continue;
        }

        DataMetadata meta;
        if (typeName == QStringLiteral("bool")) {
            // A bit or coil has no word type; only the description applies.
        } else if (const auto type = stringToRegisterDataType(typeName); type.has_value()) {
            meta.customType = type;
        } else {
            unsupportedType.append(label);
            continue;
        }

        const uint16_t address = static_cast<uint16_t>(rawAddress);
        if (seen.contains(address)) {
            duplicates.append(label);
            continue;
        }
        seen.insert(address);

        const QString name = reg.value(QStringLiteral("name")).toString();
        const QString description = reg.value(QStringLiteral("description")).toString();
        meta.description =
            description.isEmpty() ? name : (name.isEmpty() ? description : name + QStringLiteral(" - ") + description);
        const double scale = reg.value(QStringLiteral("scale")).toDouble(1.0);
        meta.scale = (std::isfinite(scale) && scale != 0.0) ? scale : 1.0;
        if (reg.value(QStringLiteral("offset")).toDouble(0.0) != 0.0) {
            withOffset.append(label);
        }
        result.metadata.insert(address, meta);
    }

    addNamedWarning(result.warnings, QStringLiteral("Left out, type not supported (int64, uint64, string)"),
                    unsupportedType);
    addNamedWarning(result.warnings, QStringLiteral("Left out, bit field"), bitFields);
    addNamedWarning(result.warnings, QStringLiteral("Left out, scaled by another register"), scaleFactor);
    addNamedWarning(result.warnings, QStringLiteral("Left out, address outside 0-65535"), outOfRange);
    addNamedWarning(result.warnings, QStringLiteral("Left out, address already used by an earlier register"),
                    duplicates);
    addNamedWarning(result.warnings, QStringLiteral("Imported without its offset"), withOffset);
    if (otherOrder) {
        result.warnings.append(
            QStringLiteral(
                "The file uses byte order %1 and word order %2; choose the matching register order in the analyzer")
                .arg(byteOrder, wordOrder));
    }

    result.success = true;
    return result;
}

} // namespace

bool exporter::saveMetadataJson(const QString& filePath,
                                        const QString& startAddress,
                                        const QString& displayMode,
                                        const QMap<uint16_t, DataMetadata>& metadata,
                                        QString* error) {
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("startAddress"), startAddress);
    root.insert(QStringLiteral("displayMode"), displayMode);

    QJsonArray items;
    for (auto it = metadata.cbegin(); it != metadata.cend(); ++it) {
        QJsonObject item;
        item.insert(QStringLiteral("address"), static_cast<int>(it.key()));
        item.insert(QStringLiteral("description"), it.value().description);
        item.insert(QStringLiteral("scale"), it.value().scale);
        if (it.value().customType.has_value()) {
            item.insert(QStringLiteral("type"), registerDataTypeToString(*it.value().customType));
        }
        items.append(item);
    }
    root.insert(QStringLiteral("items"), items);

    const QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    return ::infra::io::writeBytesAtomic(filePath, jsonBytes, /*textMode=*/false, error);
}

ImportResult exporter::loadMetadataJson(const QString& filePath) {
    ImportResult result;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.success = false;
        result.error = file.errorString();
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (doc.isNull()) {
        result.success = false;
        result.error = parseError.errorString();
        return result;
    }

    const QJsonObject root = doc.object();
    if (root.contains(QStringLiteral("mbmap"))) {
        return importMbmap(root);
    }

    // Parse startAddress (string or double for backward compatibility)
    const QJsonValue addrVal = root.value(QStringLiteral("startAddress"));
    if (addrVal.isString()) {
        result.startAddress = addrVal.toString();
    } else if (addrVal.isDouble()) {
        result.startAddress = QString::number(addrVal.toInt());
    }

    // Parse displayMode
    result.displayMode = root.value(QStringLiteral("displayMode")).toString().trimmed().toLower();

    // Parse items
    const QJsonArray items = root.value(QStringLiteral("items")).toArray();
    for (const QJsonValue& value : items) {
        if (!value.isObject()) continue;
        const QJsonObject itemObj = value.toObject();
        const int addressValue = itemObj.value(QStringLiteral("address")).toInt(-1);
        if (addressValue < 0 || addressValue > config::Modbus::kMaxAddress) continue;

        DataMetadata meta;
        meta.description = itemObj.value(QStringLiteral("description")).toString();
        meta.scale = itemObj.value(QStringLiteral("scale")).toDouble(1.0);
        if (itemObj.contains(QStringLiteral("type"))) {
            meta.customType = stringToRegisterDataType(itemObj.value(QStringLiteral("type")).toString());
        }
        result.metadata.insert(static_cast<uint16_t>(addressValue), meta);
    }

    result.success = true;
    return result;
}

bool exporter::writeCsvFile(const QString& filePath,
                                    const QStringList& lines,
                                    QString* error) {
    return ::infra::io::writeLinesAtomic(filePath, lines, /*withUtf8Bom=*/true, error);
}

QString exporter::escapeCsvValue(const QString& value) {
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), QLatin1String("\"\""));
    // CSV formula injection (CWE-1236): spreadsheet applications interpret
    // cells starting with these characters as formulas. Prefix a tick to
    // keep the value literal; a leading +/- followed by a digit or dot is a
    // plain number and stays untouched.
    const QString trimmed = escaped.trimmed();
    if (!trimmed.isEmpty()) {
        const QChar first = trimmed.at(0);
        const bool plainNumber = (first == QLatin1Char('-') || first == QLatin1Char('+'))
            && trimmed.size() > 1
            && (trimmed.at(1).isDigit() || trimmed.at(1) == QLatin1Char('.'));
        if (!plainNumber
            && (first == QLatin1Char('=') || first == QLatin1Char('+')
                || first == QLatin1Char('-') || first == QLatin1Char('@'))) {
            escaped.prepend(QLatin1Char('\''));
        }
    }
    return QStringLiteral("\"%1\"").arg(escaped);
}

} // namespace modbus::analyzer
