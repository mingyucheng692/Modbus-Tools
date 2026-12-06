// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QList>
#include <QString>
#include <QWidget>
#include <deque>
#include "LogListModel.h"
#include "common/ByteCodec.h"
#include "common/TrafficStats.h"

class QButtonGroup;
class QComboBox;
class QEvent;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListView;
class QPoint;
class QPushButton;
class QResizeEvent;
class QShortcut;
class QTimer;
class QVBoxLayout;

namespace infra::config {
class ISettingsService;
}

namespace ui::widgets {

using TrafficStats = ::core::common::TrafficStats;

struct PendingLine {
    using Kind = LogEntry::Kind;
    Kind kind = Kind::Info;
    QByteArray payload;
    QString message;
    qint64 elapsedMs = 0;
    QDateTime timestampUtc;
    QString clientLabel;
};

class ByteMonitorWidget : public QWidget {
    Q_OBJECT

public:
    explicit ByteMonitorWidget(infra::config::ISettingsService* settingsService, QWidget* parent = nullptr);
    ~ByteMonitorWidget() noexcept override;

    [[nodiscard]] QSize minimumSizeHint() const override;

    void appendTx(const QByteArray& data);
    void appendRx(const QByteArray& data);
    void appendInfo(const QString& message);
    void appendError(const QString& message);
    void appendWarn(const QString& message);
    void clear();
    void resetStats();
    [[nodiscard]] bool hasEntries() const;
    void appendMessage(bool isTx, const QByteArray& data);
    void appendMessageWithClient(bool isTx, const QByteArray& data, int clientId);
    void appendMessageWithPeer(bool isTx, const QByteArray& data, const QString& peerLabel);
    void setSettingsGroup(const QString& group);
    [[nodiscard]] bool exportToFile(const QString& filePath,
                                    QString* errorOut = nullptr,
                                    bool filteredOnly = true);

signals:
    void logCopied(const QString& text);
    void fillToSendRequested(const QByteArray& data, bool asHex);
    void resendRequested(const QByteArray& data);
    void replyToPeerRequested(const QString& peerLabel);

private slots:
    void onTxData(QByteArray data);
    void onRxData(QByteArray data);
    void onClientTrafficData(bool isTx, QByteArray data, int clientId);
    void onPeerTrafficData(bool isTx, QByteArray data, const QString& peerLabel);
    void onInfoMessage(QString message);
    void onErrorMessage(QString message);
    void onWarnMessage(QString message);
    void onFlushPending();
    void onDisplayModeChanged(int id);
    void onRxEncodingChanged(int index);
    void onTimestampFormatChanged(int index);
    void onFilterPresetChanged(int index);
    void onAutoScrollToggled(bool enabled);
    void onPauseToggled(bool checked);
    void onClearClicked();
    void onSaveClicked();
    void onCopyClicked();
    void onContextMenuRequested(const QPoint& pos);

private:
    enum class DisplayMode {
        Hex = 0,
        Ascii = 1,
        HexAscii = 2
    };

    enum class TimestampFormat {
        Absolute = 0,
        Relative = 1,
        None = 2
    };

    enum class FilterPreset {
        All = 0,
        Tx = 1,
        Rx = 2,
        TxRx = 3,
        Sys = 4,
        WarnErr = 5
    };

    void setupUi();
    void setupToolbar(QVBoxLayout* mainLayout);
    void setupFooter(QVBoxLayout* mainLayout);
    void setupConnections();
    void applyThemeStyles();
    void applyToolbarLayout(bool twoRow);
    void updateToolbarLayout(int availableWidth);
    void updateRxEncodingVisibility();
    void applyLogFilter();
    void enqueueTraffic(bool isTx, QByteArray data, const QString& clientLabel);
    void enqueueStatusMessage(PendingLine::Kind kind, QString message);
    void enqueuePendingLine(PendingLine&& line);
    LogEntry buildLogEntry(const PendingLine& line);
    void reformatLogEntry(LogEntry& entry) const;
    void flushPending();
    [[nodiscard]] QString formatData(const QByteArray& data) const;
    [[nodiscard]] QString formatEntryTimestamp(const LogEntry& entry) const;
    void updateStatsDisplay();
    void updateStatsStyles();
    void rebuildDisplay();
    [[nodiscard]] bool isPaused() const;
    void loadSettings();
    void saveSettings();
    void retranslateUi();
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

    LogListModel* logModel_ = nullptr;
    TrafficStats stats_;
    QElapsedTimer elapsedTimer_;
    qint64 lastAppendTimeMs_ = 0;

    QListView* logView_ = nullptr;
    QGridLayout* toolbarGrid_ = nullptr;
    QWidget* toolbarLeft_ = nullptr;
    QWidget* toolbarRight_ = nullptr;
    bool toolbarTwoRow_ = false;
    QButtonGroup* displayGroup_ = nullptr;
    QComboBox* timestampCombo_ = nullptr;
    QComboBox* rxEncodingCombo_ = nullptr;
    QComboBox* filterCombo_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QTimer* filterDebounceTimer_ = nullptr;
    QShortcut* findShortcut_ = nullptr;
    QPushButton* autoScrollBtn_ = nullptr;
    QPushButton* pauseBtn_ = nullptr;
    QPushButton* clearBtn_ = nullptr;
    QPushButton* saveBtn_ = nullptr;
    QLabel* txStatsLabel_ = nullptr;
    QLabel* rxStatsLabel_ = nullptr;
    QLabel* pausedBadgeLabel_ = nullptr;
    QLabel* droppedStatsLabel_ = nullptr;
    QPushButton* resetStatsBtn_ = nullptr;
    QWidget* statsBar_ = nullptr;
    QTimer* flushTimer_ = nullptr;
    std::deque<PendingLine> pendingLines_;
    int droppedPendingCount_ = 0;
    bool autoScrollSyncing_ = false;

    DisplayMode displayMode_ = DisplayMode::Hex;
    TimestampFormat timestampFormat_ = TimestampFormat::Absolute;
    FilterPreset filterPreset_ = FilterPreset::All;
    ui::common::byte_codec::TextEncoding rxEncoding_ = ui::common::byte_codec::TextEncoding::Utf8;
    bool paused_ = false;
    QString settingsGroup_;
    infra::config::ISettingsService* settingsService_ = nullptr;
};

} // namespace ui::widgets
