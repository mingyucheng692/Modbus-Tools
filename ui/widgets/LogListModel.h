// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <deque>
#include <functional>

namespace ui::widgets {

struct LogEntry {
    enum class Kind {
        Info,
        Tx,
        Rx,
        Warn,
        Error,
    };

    QString text;
    QColor color = Qt::gray;
    Kind kind = Kind::Info;
    QByteArray rawBytes;
    QString message;
    QString timestampText;
    QDateTime timestampUtc;
    qint64 deltaMs = 0;
    QString clientLabel;
};

/// Bounded ring-buffer list model with O(evicted) monotonic-sequence filtering.
class LogListModel final : public QAbstractListModel {
    Q_OBJECT

public:
    explicit LogListModel(int maxBlockCount, QObject* parent = nullptr);
    explicit LogListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;

    void appendEntries(const QList<LogEntry>& newEntries);
    void clearAll();
    void replaceEntries(const QList<LogEntry>& newEntries);
    void setFilter(bool showTx, bool showRx, bool showSys, const QString& keyword, bool warnErrorOnly = false);
    void reformatAll(const std::function<void(LogEntry&)>& formatter);
    [[nodiscard]] QString lineAt(int row) const;
    [[nodiscard]] LogEntry entryAt(int row) const;
    [[nodiscard]] QStringList exportLines(bool filteredOnly = true) const;
    [[nodiscard]] int totalCount() const noexcept;
    void setMaxBlockCount(int count);

private:
    [[nodiscard]] bool isFilterActive() const noexcept;
    [[nodiscard]] bool matchesFilter(const LogEntry& entry) const;
    [[nodiscard]] const LogEntry& visibleEntryAt(int row) const;
    void rebuildFilterIndex();
    void evictFront(int count);

    std::deque<LogEntry> entries_;
    std::deque<quint64> visibleSeqs_;
    quint64 baseSeq_ = 0;
    int maxBlockCount_;
    bool showTx_ = true;
    bool showRx_ = true;
    bool showSys_ = true;
    bool warnErrorOnly_ = false;
    QString filterKeyword_;
};

} // namespace ui::widgets
