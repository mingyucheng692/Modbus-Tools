// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "LogListModel.h"
#include "Config.h"

namespace ui::widgets {

LogListModel::LogListModel(int maxBlockCount, QObject* parent)
    : QAbstractListModel(parent),
      maxBlockCount_(qMax(1, maxBlockCount)) {}

LogListModel::LogListModel(QObject* parent)
    : LogListModel(config::Ui::kTrafficMonitorMaxBlockCount, parent) {}

bool LogListModel::isFilterActive() const noexcept {
    return !showTx_ || !showRx_ || !showSys_ || warnErrorOnly_ || !filterKeyword_.isEmpty();
}

bool LogListModel::matchesFilter(const LogEntry& entry) const {
    if (warnErrorOnly_) {
        if (entry.kind != LogEntry::Kind::Warn && entry.kind != LogEntry::Kind::Error) {
            return false;
        }
    } else {
        switch (entry.kind) {
        case LogEntry::Kind::Tx:
            if (!showTx_) return false;
            break;
        case LogEntry::Kind::Rx:
            if (!showRx_) return false;
            break;
        case LogEntry::Kind::Info:
        case LogEntry::Kind::Warn:
        case LogEntry::Kind::Error:
            if (!showSys_) return false;
            break;
        }
    }
    if (!filterKeyword_.isEmpty() && !entry.text.contains(filterKeyword_, Qt::CaseInsensitive)) {
        return false;
    }
    return true;
}

const LogEntry& LogListModel::visibleEntryAt(int row) const {
    if (!isFilterActive()) {
        return entries_[static_cast<size_t>(row)];
    }
    const quint64 seq = visibleSeqs_[static_cast<size_t>(row)];
    return entries_[static_cast<size_t>(seq - baseSeq_)];
}

void LogListModel::rebuildFilterIndex() {
    visibleSeqs_.clear();
    if (!isFilterActive()) {
        return;
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (matchesFilter(entries_[i])) {
            visibleSeqs_.push_back(baseSeq_ + static_cast<quint64>(i));
        }
    }
}

void LogListModel::evictFront(int count) {
    if (count <= 0) {
        return;
    }
    const int clamped = qMin(count, static_cast<int>(entries_.size()));
    const quint64 newBaseSeq = baseSeq_ + static_cast<quint64>(clamped);
    if (!isFilterActive()) {
        beginRemoveRows(QModelIndex(), 0, clamped - 1);
        for (int i = 0; i < clamped; ++i) {
            entries_.pop_front();
        }
        baseSeq_ = newBaseSeq;
        endRemoveRows();
        return;
    }

    int visibleEvict = 0;
    while (static_cast<size_t>(visibleEvict) < visibleSeqs_.size() &&
           visibleSeqs_[static_cast<size_t>(visibleEvict)] < newBaseSeq) {
        ++visibleEvict;
    }
    if (visibleEvict > 0) {
        beginRemoveRows(QModelIndex(), 0, visibleEvict - 1);
        for (int i = 0; i < visibleEvict; ++i) {
            visibleSeqs_.pop_front();
        }
        endRemoveRows();
    }
    for (int i = 0; i < clamped; ++i) {
        entries_.pop_front();
    }
    baseSeq_ = newBaseSeq;
}

int LogListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return isFilterActive()
        ? static_cast<int>(visibleSeqs_.size())
        : static_cast<int>(entries_.size());
}

QVariant LogListModel::data(const QModelIndex& index, int role) const {
    const int count = rowCount();
    if (!index.isValid() || index.row() < 0 || index.row() >= count) {
        return {};
    }
    const auto& entry = visibleEntryAt(index.row());
    if (role == Qt::DisplayRole) {
        return entry.text;
    }
    if (role == Qt::ForegroundRole) {
        return entry.color;
    }
    return {};
}

void LogListModel::appendEntries(const QList<LogEntry>& newEntries) {
    if (newEntries.isEmpty()) {
        return;
    }
    QList<LogEntry> entriesToAppend = newEntries;
    if (entriesToAppend.size() > maxBlockCount_) {
        entriesToAppend.erase(entriesToAppend.begin(),
                              entriesToAppend.begin() + (entriesToAppend.size() - maxBlockCount_));
    }
    const int overflow = qMax(0, static_cast<int>(entries_.size()) +
                                     static_cast<int>(entriesToAppend.size()) - maxBlockCount_);
    evictFront(overflow);

    if (!isFilterActive()) {
        const int beginRow = static_cast<int>(entries_.size());
        const int endRow = beginRow + static_cast<int>(entriesToAppend.size()) - 1;
        beginInsertRows(QModelIndex(), beginRow, endRow);
        for (auto&& entry : entriesToAppend) {
            entries_.push_back(std::move(entry));
        }
        endInsertRows();
        return;
    }

    QList<quint64> matchingSeqs;
    matchingSeqs.reserve(entriesToAppend.size());
    const quint64 startSeq = baseSeq_ + static_cast<quint64>(entries_.size());
    for (qsizetype i = 0; i < entriesToAppend.size(); ++i) {
        if (matchesFilter(entriesToAppend[i])) {
            matchingSeqs.append(startSeq + static_cast<quint64>(i));
        }
    }
    for (auto&& entry : entriesToAppend) {
        entries_.push_back(std::move(entry));
    }
    if (!matchingSeqs.isEmpty()) {
        const int beginRow = static_cast<int>(visibleSeqs_.size());
        const int endRow = beginRow + static_cast<int>(matchingSeqs.size()) - 1;
        beginInsertRows(QModelIndex(), beginRow, endRow);
        for (quint64 seq : matchingSeqs) {
            visibleSeqs_.push_back(seq);
        }
        endInsertRows();
    }
}

void LogListModel::clearAll() {
    if (entries_.empty()) {
        return;
    }
    beginResetModel();
    entries_.clear();
    visibleSeqs_.clear();
    baseSeq_ = 0;
    endResetModel();
}

void LogListModel::replaceEntries(const QList<LogEntry>& newEntries) {
    beginResetModel();
    entries_.clear();
    visibleSeqs_.clear();
    baseSeq_ = 0;
    const qsizetype maxRows = qMax(1, maxBlockCount_);
    const qsizetype startIdx = qMax<qsizetype>(0, newEntries.size() - maxRows);
    for (qsizetype i = startIdx; i < newEntries.size(); ++i) {
        entries_.push_back(newEntries[i]);
    }
    rebuildFilterIndex();
    endResetModel();
}

void LogListModel::setFilter(bool showTx, bool showRx, bool showSys, const QString& keyword, bool warnErrorOnly) {
    if (showTx_ == showTx && showRx_ == showRx && showSys_ == showSys &&
        warnErrorOnly_ == warnErrorOnly && filterKeyword_ == keyword) {
        return;
    }
    beginResetModel();
    showTx_ = showTx;
    showRx_ = showRx;
    showSys_ = showSys;
    warnErrorOnly_ = warnErrorOnly;
    filterKeyword_ = keyword;
    rebuildFilterIndex();
    endResetModel();
}

void LogListModel::reformatAll(const std::function<void(LogEntry&)>& formatter) {
    if (entries_.empty() || !formatter) {
        return;
    }
    if (!filterKeyword_.isEmpty()) {
        beginResetModel();
        for (auto& entry : entries_) {
            formatter(entry);
        }
        rebuildFilterIndex();
        endResetModel();
        return;
    }
    for (auto& entry : entries_) {
        formatter(entry);
    }
    const int rows = rowCount();
    if (rows > 0) {
        emit dataChanged(index(0, 0), index(rows - 1, 0), {Qt::DisplayRole, Qt::ForegroundRole});
    }
}

QString LogListModel::lineAt(int row) const {
    if (row < 0 || row >= rowCount()) {
        return {};
    }
    return visibleEntryAt(row).text;
}

LogEntry LogListModel::entryAt(int row) const {
    if (row < 0 || row >= rowCount()) {
        return {};
    }
    return visibleEntryAt(row);
}

QStringList LogListModel::exportLines(bool filteredOnly) const {
    QStringList lines;
    if (filteredOnly && isFilterActive()) {
        lines.reserve(static_cast<qsizetype>(visibleSeqs_.size()));
        for (quint64 seq : visibleSeqs_) {
            lines.append(entries_[static_cast<size_t>(seq - baseSeq_)].text);
        }
        return lines;
    }
    lines.reserve(static_cast<qsizetype>(entries_.size()));
    for (const auto& entry : entries_) {
        lines.append(entry.text);
    }
    return lines;
}

int LogListModel::totalCount() const noexcept {
    return static_cast<int>(entries_.size());
}

void LogListModel::setMaxBlockCount(int count) {
    if (count < 1) {
        return;
    }
    maxBlockCount_ = count;
    const int currentSize = static_cast<int>(entries_.size());
    if (currentSize > maxBlockCount_) {
        evictFront(currentSize - maxBlockCount_);
    }
}

} // namespace ui::widgets
