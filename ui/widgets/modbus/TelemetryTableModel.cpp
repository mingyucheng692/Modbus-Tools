// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "TelemetryTableModel.h"
#include "analyzer/AnalyzerExporter.h"
#include "common/HexFormat.h"
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace ui::widgets::modbus {

namespace {

[[nodiscard]] QColor statusForegroundColor(StatusCategory category, bool dark) noexcept {
    switch (category) {
    case StatusCategory::Error:
        return dark ? QColor(0xF2, 0x8B, 0x82) : QColor(220, 53, 69);
    case StatusCategory::Warning:
        return dark ? QColor(0xFF, 0xC1, 0x07) : QColor(180, 100, 0);
    case StatusCategory::Info:
        return dark ? QColor(0x58, 0xA6, 0xFF) : QColor(13, 110, 253);
    case StatusCategory::Success:
        return dark ? QColor(0x3F, 0xB9, 0x50) : QColor(25, 135, 84);
    case StatusCategory::None:
    default:
        return dark ? QColor(0x9A, 0xA4, 0xB2) : QColor(108, 117, 125);
    }
}

[[nodiscard]] QColor directionForegroundColor(::ui::common::TrafficDirection dir, bool dark) noexcept {
    if (dir == ::ui::common::TrafficDirection::Tx) {
        return dark ? QColor(0x58, 0xA6, 0xFF) : QColor(13, 110, 253);
    }
    if (dir == ::ui::common::TrafficDirection::Rx) {
        return dark ? QColor(0x3F, 0xB9, 0x50) : QColor(25, 135, 84);
    }
    return dark ? QColor(0x9A, 0xA4, 0xB2) : QColor(108, 117, 125);
}

} // namespace

TelemetryTableModel::TelemetryTableModel(QObject* parent)
    : QAbstractTableModel(parent) {
}

int TelemetryTableModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(rows_.size());
}

int TelemetryTableModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return ColumnCount;
}

QVariant TelemetryTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }

    if (role == Qt::TextAlignmentRole && section == ColPayload) {
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }

    if (role == Qt::ToolTipRole) {
        switch (section) {
        case ColTimestamp: return tr("Timestamp (ms)");
        case ColDirection: return tr("Direction (TX / RX / SYS)");
        case ColLength:    return tr("Length (bytes)");
        case ColPayload:
            return protocolType_ == ::modbus::parser::ProtocolType::Ascii
                ? tr("Message ASCII / Summary")
                : tr("Message HEX / Summary");
        case ColStatus:    return tr("Status");
        default:           return QVariant();
        }
    }

    if (role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }

    switch (section) {
    case ColTimestamp: return compactHeaders_ ? tr("Time") : tr("Timestamp (ms)");
    case ColDirection: return compactHeaders_ ? tr("Dir") : tr("Direction");
    case ColLength:    return compactHeaders_ ? tr("Len") : tr("Length");
    case ColPayload:
        if (protocolType_ == ::modbus::parser::ProtocolType::Ascii) {
            return compactHeaders_ ? tr("ASCII / Summary") : tr("Message ASCII / Summary");
        }
        return compactHeaders_ ? tr("HEX / Summary") : tr("Message HEX / Summary");
    case ColStatus:    return tr("Status");
    default:           return QVariant();
    }
}

QVariant TelemetryTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(rows_.size())) {
        return QVariant();
    }

    const auto& row = rows_[static_cast<size_t>(index.row())];

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTimestamp:
            return row.event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz"));
        case ColDirection:
            if (row.event.direction == ::ui::common::TrafficDirection::Tx) return QStringLiteral("TX");
            if (row.event.direction == ::ui::common::TrafficDirection::Rx) return QStringLiteral("RX");
            return QStringLiteral("SYS");
        case ColLength:
            if (row.event.direction == ::ui::common::TrafficDirection::None) return QStringLiteral("-");
            return QString::number(row.event.payload.size());
        case ColPayload:
            if (row.event.direction == ::ui::common::TrafficDirection::None) {
                return row.event.summary;
            }
            if (!row.event.payload.isEmpty()) {
                return formatPayloadForDisplay(row.event.payload, protocolType_);
            }
            return row.event.summary;
        case ColStatus:
            return displayStatusText(row);
        default:
            return QVariant();
        }
    }

    if (role == Qt::TextAlignmentRole) {
        if (index.column() == ColPayload) {
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignCenter);
    }

    if (role == Qt::ForegroundRole) {
        if (index.column() == ColStatus) {
            if (row.statusKind != RowStatusKind::Custom) {
                return statusForegroundColor(row.statusCategory, darkMode_);
            }
            return row.statusColor;
        }
        if (index.column() == ColDirection) {
            return directionForegroundColor(row.event.direction, darkMode_);
        }
    }

    if (role == Qt::UserRole) {
        return static_cast<qulonglong>(row.rowId);
    }

    if (role == StatusCategoryRole) {
        switch (row.statusCategory) {
        case StatusCategory::Error:
            return QStringLiteral("Error");
        case StatusCategory::Warning:
            return QStringLiteral("Warning");
        case StatusCategory::Info:
            return QStringLiteral("Info");
        case StatusCategory::Success:
            return QStringLiteral("Success");
        default:
            return QString();
        }
    }

    return QVariant();
}

void TelemetryTableModel::appendRows(const QList<TelemetryRowView>& rows) {
    if (rows.isEmpty()) {
        return;
    }

    const int toAdd = rows.size();
    if (toAdd >= maxRows_) {
        beginResetModel();
        rows_.clear();
        const int startIndex = toAdd - maxRows_;
        for (int i = startIndex; i < toAdd; ++i) {
            rows_.push_back(rows[i]);
        }
        endResetModel();
        return;
    }

    const int currentCount = static_cast<int>(rows_.size());
    if (currentCount + toAdd > maxRows_) {
        const int dropCount = (currentCount + toAdd) - maxRows_;
        beginRemoveRows(QModelIndex(), 0, dropCount - 1);
        rows_.erase(rows_.begin(), rows_.begin() + dropCount);
        endRemoveRows();
    }

    const int insertStart = static_cast<int>(rows_.size());
    beginInsertRows(QModelIndex(), insertStart, insertStart + toAdd - 1);
    for (const auto& r : rows) {
        rows_.push_back(r);
    }
    endInsertRows();
}

void TelemetryTableModel::clear() {
    beginResetModel();
    rows_.clear();
    endResetModel();
}

const TelemetryRowView* TelemetryTableModel::rowAt(int row) const noexcept {
    if (row < 0 || row >= static_cast<int>(rows_.size())) {
        return nullptr;
    }
    return &rows_[static_cast<size_t>(row)];
}

int TelemetryTableModel::findRowById(uint64_t rowId) const noexcept {
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].rowId == rowId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void TelemetryTableModel::setMaxRows(int maxRows) noexcept {
    if (maxRows < 1) {
        maxRows = 1;
    }
    maxRows_ = maxRows;
    if (static_cast<int>(rows_.size()) > maxRows_) {
        const int dropCount = static_cast<int>(rows_.size()) - maxRows_;
        beginRemoveRows(QModelIndex(), 0, dropCount - 1);
        rows_.erase(rows_.begin(), rows_.begin() + dropCount);
        endRemoveRows();
    }
}

void TelemetryTableModel::setProtocolType(::modbus::parser::ProtocolType protocol) noexcept {
    if (protocolType_ == protocol) {
        return;
    }
    protocolType_ = protocol;
    emit headerDataChanged(Qt::Horizontal, ColPayload, ColPayload);
    if (!rows_.empty()) {
        emit dataChanged(index(0, ColPayload), index(rowCount() - 1, ColPayload), {Qt::DisplayRole});
    }
}

void TelemetryTableModel::setCompactHeaders(bool compact) {
    if (compactHeaders_ == compact) {
        return;
    }
    compactHeaders_ = compact;
    emit headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
}

void TelemetryTableModel::setDarkMode(bool dark) {
    if (darkMode_ == dark) {
        return;
    }
    darkMode_ = dark;
    if (!rows_.empty()) {
        emit dataChanged(index(0, ColDirection), index(rowCount() - 1, ColDirection), {Qt::ForegroundRole});
        emit dataChanged(index(0, ColStatus), index(rowCount() - 1, ColStatus), {Qt::ForegroundRole});
    }
}

void TelemetryTableModel::retranslate() {
    emit headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
    if (rows_.empty()) {
        return;
    }
    for (auto& row : rows_) {
        if (row.statusKind != RowStatusKind::Custom) {
            row.statusText = translateRowStatus(row.statusKind, row.exceptionCode);
        }
    }
    emit dataChanged(index(0, ColStatus), index(rowCount() - 1, ColStatus), {Qt::DisplayRole});
}

QString TelemetryTableModel::directionLabel(::ui::common::TrafficDirection dir) {
    switch (dir) {
    case ::ui::common::TrafficDirection::Tx:
        return QStringLiteral("TX");
    case ::ui::common::TrafficDirection::Rx:
        return QStringLiteral("RX");
    case ::ui::common::TrafficDirection::None:
        return QStringLiteral("SYS");
    }
    return QStringLiteral("SYS");
}

QString TelemetryTableModel::displayStatusText(const TelemetryRowView& row) {
    if (row.statusKind != RowStatusKind::Custom) {
        return translateRowStatus(row.statusKind, row.exceptionCode);
    }
    return row.statusText;
}

QString TelemetryTableModel::formatPayloadForDisplay(
    const QByteArray& payload, ::modbus::parser::ProtocolType protocol) {
    if (payload.isEmpty()) {
        return {};
    }
    if (protocol == ::modbus::parser::ProtocolType::Ascii) {
        bool printableAscii = true;
        for (const unsigned char b : std::as_const(payload)) {
            if (!(b == '\r' || b == '\n' || (b >= 0x20 && b <= 0x7E))) {
                printableAscii = false;
                break;
            }
        }
        if (printableAscii) {
            return QString::fromLatin1(payload).trimmed();
        }
    }
    return ::core::common::hex::hexSpaced(payload);
}

QStringList TelemetryTableModel::buildCsvLines() const {
    using ::modbus::analyzer::exporter::escapeCsvValue;
    QStringList lines;
    lines.reserve(static_cast<qsizetype>(rows_.size()) + 1);
    lines.append(QStringLiteral("RowId,Timestamp,Direction,Length,PayloadHex,Status"));
    for (const auto& r : rows_) {
        const QString payloadOrSummary =
            (r.event.direction == ::ui::common::TrafficDirection::None || r.event.payload.isEmpty())
                ? r.event.summary
                : formatPayloadForDisplay(r.event.payload, protocolType_);
        lines.append(QStringLiteral("%1,%2,%3,%4,%5,%6")
                         .arg(r.rowId)
                         .arg(escapeCsvValue(r.event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz"))))
                         .arg(directionLabel(r.event.direction))
                         .arg(r.event.payload.size())
                         .arg(escapeCsvValue(payloadOrSummary))
                         .arg(escapeCsvValue(displayStatusText(r))));
    }
    return lines;
}

QByteArray TelemetryTableModel::buildJsonBytes() const {
    QJsonArray arr;
    for (const auto& r : rows_) {
        QJsonObject obj;
        obj[QStringLiteral("id")] = static_cast<qint64>(r.rowId);
        obj[QStringLiteral("timestamp")] = r.event.timestamp.toLocalTime().toString(Qt::ISODateWithMs);
        obj[QStringLiteral("direction")] = directionLabel(r.event.direction);
        obj[QStringLiteral("payloadHex")] = QString::fromLatin1(r.event.payload.toHex());
        if (protocolType_ == ::modbus::parser::ProtocolType::Ascii && !r.event.payload.isEmpty()) {
            obj[QStringLiteral("payloadAscii")] = formatPayloadForDisplay(r.event.payload, protocolType_);
        }
        obj[QStringLiteral("status")] = displayStatusText(r);
        arr.append(obj);
    }
    return QJsonDocument(arr).toJson();
}

} // namespace ui::widgets::modbus

