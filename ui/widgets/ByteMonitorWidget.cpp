// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ByteMonitorWidget.h"
#include "Config.h"
#include "core/common/AtomicFileWriter.h"
#include "common/HexFormat.h"
#include "common/SettingsKeys.h"
#include "common/ThemeUi.h"
#include "infra/config/ISettingsService.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QTextEdit>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace ui::widgets {

namespace {

constexpr int kUiFlushIntervalMs = 120;
constexpr int kBacklogFlushIntervalMs = 16;
constexpr int kFilterDebounceMs = 120;
constexpr int kMaxBatchSize = 200;
constexpr int kToolbarCollapseWidth = 630;
constexpr int kToolbarExpandWidth = 655;

bool isTextInputFocused() {
    QWidget* focus = QApplication::focusWidget();
    return qobject_cast<QLineEdit*>(focus) != nullptr ||
           qobject_cast<QTextEdit*>(focus) != nullptr ||
           qobject_cast<QPlainTextEdit*>(focus) != nullptr;
}

QString extractUdpPeerTag(const QString& clientLabel) {
    if (!clientLabel.startsWith(QLatin1Char('[')) ||
        !clientLabel.endsWith(QLatin1Char(']')) ||
        clientLabel.startsWith(QStringLiteral("[Client "))) {
        return {};
    }
    const QString inner = clientLabel.mid(1, clientLabel.size() - 2);
    return inner.contains(QLatin1Char(':')) ? inner : QString();
}

int loadFilterPresetValue(infra::config::ISettingsService* settings, const QString& group) {
    using namespace core::common::settings_keys;
    const QString filterPresetKey = makeKey(group, QLatin1StringView(suffixes::kFilterPreset));
    if (settings->contains(filterPresetKey)) {
        return settings->value(filterPresetKey).toInt();
    }
    const QString showTxKey = makeKey(group, QLatin1StringView(suffixes::kLegacyShowTx));
    const QString showRxKey = makeKey(group, QLatin1StringView(suffixes::kLegacyShowRx));
    const QString showSysKey = makeKey(group, QLatin1StringView(suffixes::kLegacyShowSys));
    const bool showTx = settings->contains(showTxKey) ? settings->value(showTxKey).toBool() : true;
    const bool showRx = settings->contains(showRxKey) ? settings->value(showRxKey).toBool() : true;
    const bool showSys = settings->contains(showSysKey) ? settings->value(showSysKey).toBool() : true;
    if (showTx && !showRx && !showSys) return 1;
    if (!showTx && showRx && !showSys) return 2;
    if (showTx && showRx && !showSys) return 3;
    if (!showTx && !showRx && showSys) return 4;
    return 0;
}

} // anonymous namespace

ByteMonitorWidget::ByteMonitorWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent),
      settingsService_(settingsService) {
    elapsedTimer_.start();
    setupUi();

    flushTimer_ = new QTimer(this);
    flushTimer_->setInterval(kUiFlushIntervalMs);
    connect(flushTimer_, &QTimer::timeout, this, &ByteMonitorWidget::onFlushPending);

    filterDebounceTimer_ = new QTimer(this);
    filterDebounceTimer_->setSingleShot(true);
    filterDebounceTimer_->setInterval(kFilterDebounceMs);
    connect(filterDebounceTimer_, &QTimer::timeout, this, &ByteMonitorWidget::applyLogFilter);
}

ByteMonitorWidget::~ByteMonitorWidget() noexcept {
    if (flushTimer_) {
        flushTimer_->stop();
    }
    if (filterDebounceTimer_) {
        filterDebounceTimer_->stop();
    }
    pendingLines_.clear();
}

QSize ByteMonitorWidget::minimumSizeHint() const {
    return QSize(320, QWidget::minimumSizeHint().height());
}

void ByteMonitorWidget::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setSizeConstraint(QLayout::SetNoConstraint);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(2);

    setupToolbar(mainLayout);

    logView_ = new QListView(this);
    logView_->setObjectName(QStringLiteral("byteMonitorLogView"));
    logModel_ = new LogListModel(config::Ui::kByteMonitorMaxBlockCount, this);
    logView_->setModel(logModel_);
    logView_->setUniformItemSizes(true);
    logView_->setAlternatingRowColors(true);
    logView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    logView_->setContextMenuPolicy(Qt::CustomContextMenu);
    logView_->setMinimumHeight(64);
    logView_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    logView_->installEventFilter(this);
    mainLayout->addWidget(logView_, 1);

    setupFooter(mainLayout);
    setupConnections();

    updateRxEncodingVisibility();
    retranslateUi();
    updateStatsDisplay();
    applyThemeStyles();
}

void ByteMonitorWidget::setupToolbar(QVBoxLayout* mainLayout) {
    toolbarGrid_ = new QGridLayout();
    toolbarGrid_->setContentsMargins(0, 0, 0, 0);
    toolbarGrid_->setHorizontalSpacing(4);
    toolbarGrid_->setVerticalSpacing(2);

    toolbarLeft_ = new QWidget(this);
    auto* leftLayout = new QHBoxLayout(toolbarLeft_);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(4);

    displayModeCombo_ = new QComboBox(toolbarLeft_);
    displayModeCombo_->setObjectName(QStringLiteral("byteMonitorDisplayModeCombo"));
    displayModeCombo_->setMinimumWidth(86);
    displayModeCombo_->setMaximumWidth(112);
    leftLayout->addWidget(displayModeCombo_);

    timestampCombo_ = new QComboBox(toolbarLeft_);
    timestampCombo_->setObjectName(QStringLiteral("byteMonitorTimestampCombo"));
    timestampCombo_->setMinimumWidth(94);
    timestampCombo_->setMaximumWidth(116);
    leftLayout->addWidget(timestampCombo_);

    rxEncodingCombo_ = new QComboBox(toolbarLeft_);
    rxEncodingCombo_->setObjectName(QStringLiteral("byteMonitorRxEncodingCombo"));
    rxEncodingCombo_->addItem(QStringLiteral("UTF-8"), static_cast<int>(::core::common::byte_codec::TextEncoding::Utf8));
    rxEncodingCombo_->addItem(QStringLiteral("Latin-1"), static_cast<int>(::core::common::byte_codec::TextEncoding::Latin1));
    rxEncodingCombo_->addItem(QStringLiteral("ASCII"), static_cast<int>(::core::common::byte_codec::TextEncoding::Ascii));
    rxEncodingCombo_->setMinimumWidth(74);
    rxEncodingCombo_->setMaximumWidth(96);
    leftLayout->addWidget(rxEncodingCombo_);

    filterCombo_ = new QComboBox(toolbarLeft_);
    filterCombo_->setObjectName(QStringLiteral("byteMonitorFilterCombo"));
    filterCombo_->setMinimumWidth(74);
    filterCombo_->setMaximumWidth(112);
    leftLayout->addWidget(filterCombo_);

    filterEdit_ = new QLineEdit(toolbarLeft_);
    filterEdit_->setObjectName(QStringLiteral("byteMonitorFilterEdit"));
    filterEdit_->setClearButtonEnabled(true);
    filterEdit_->setMinimumWidth(64);
    filterEdit_->setMaximumWidth(200);
    leftLayout->addWidget(filterEdit_, 1);
    leftLayout->addStretch(1);

    toolbarRight_ = new QWidget(this);
    auto* rightLayout = new QHBoxLayout(toolbarRight_);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(4);

    autoScrollBtn_ = new QPushButton(toolbarRight_);
    autoScrollBtn_->setObjectName(QStringLiteral("byteMonitorAutoScrollBtn"));
    autoScrollBtn_->setCheckable(true);
    autoScrollBtn_->setChecked(true);
    pauseBtn_ = new QPushButton(toolbarRight_);
    pauseBtn_->setObjectName(QStringLiteral("byteMonitorPauseBtn"));
    pauseBtn_->setCheckable(true);
    clearBtn_ = new QPushButton(toolbarRight_);
    clearBtn_->setObjectName(QStringLiteral("byteMonitorClearBtn"));
    saveBtn_ = new QPushButton(toolbarRight_);
    saveBtn_->setObjectName(QStringLiteral("byteMonitorSaveBtn"));
    rightLayout->addWidget(autoScrollBtn_);
    rightLayout->addWidget(pauseBtn_);
    rightLayout->addWidget(clearBtn_);
    rightLayout->addWidget(saveBtn_);

    findShortcut_ = new QShortcut(QKeySequence::Find, this);
    findShortcut_->setContext(Qt::WidgetWithChildrenShortcut);

    applyToolbarLayout(false);
    mainLayout->addLayout(toolbarGrid_);
}

void ByteMonitorWidget::setupFooter(QVBoxLayout* mainLayout) {
    statsBar_ = new QWidget(this);
    statsBar_->setObjectName(QStringLiteral("byteMonitorFooter"));
    auto* statsLayout = new QHBoxLayout(statsBar_);
    statsLayout->setContentsMargins(2, 0, 2, 0);
    statsLayout->setSpacing(10);

    txStatsLabel_ = new QLabel(statsBar_);
    rxStatsLabel_ = new QLabel(statsBar_);
    pausedBadgeLabel_ = new QLabel(statsBar_);
    pausedBadgeLabel_->setObjectName(QStringLiteral("byteMonitorPausedBadge"));
    pausedBadgeLabel_->setVisible(false);
    droppedStatsLabel_ = new QLabel(statsBar_);
    droppedStatsLabel_->setVisible(false);
    resetStatsBtn_ = new QPushButton(statsBar_);
    resetStatsBtn_->setObjectName(QStringLiteral("byteMonitorResetStatsBtn"));
    resetStatsBtn_->setFlat(true);

    statsLayout->addWidget(txStatsLabel_);
    statsLayout->addWidget(rxStatsLabel_);
    statsLayout->addWidget(pausedBadgeLabel_);
    statsLayout->addWidget(droppedStatsLabel_);
    statsLayout->addStretch(1);
    statsLayout->addWidget(resetStatsBtn_);
    mainLayout->addWidget(statsBar_);
}

void ByteMonitorWidget::setupConnections() {
    connect(displayModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ByteMonitorWidget::onDisplayModeChanged);
    connect(timestampCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ByteMonitorWidget::onTimestampFormatChanged);
    connect(rxEncodingCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ByteMonitorWidget::onRxEncodingChanged);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ByteMonitorWidget::onFilterPresetChanged);

    connect(filterEdit_, &QLineEdit::textChanged, this, [this]() {
        if (filterDebounceTimer_) {
            filterDebounceTimer_->start();
        }
    });
    connect(findShortcut_, &QShortcut::activated, this, [this]() {
        if (filterEdit_) {
            filterEdit_->setFocus();
            filterEdit_->selectAll();
        }
    });

    connect(autoScrollBtn_, &QPushButton::toggled, this, &ByteMonitorWidget::onAutoScrollToggled);
    if (logView_ && logView_->verticalScrollBar()) {
        connect(logView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
            if (autoScrollSyncing_ || !autoScrollBtn_ || !autoScrollBtn_->isChecked()) {
                return;
            }
            const int maxVal = logView_->verticalScrollBar()->maximum();
            if (maxVal > 0 && (maxVal - value) > 2) {
                autoScrollSyncing_ = true;
                autoScrollBtn_->setChecked(false);
                autoScrollSyncing_ = false;
            }
        });
    }

    connect(pauseBtn_, &QPushButton::toggled, this, &ByteMonitorWidget::onPauseToggled);
    connect(clearBtn_, &QPushButton::clicked, this, &ByteMonitorWidget::onClearClicked);
    connect(saveBtn_, &QPushButton::clicked, this, &ByteMonitorWidget::onSaveClicked);
    connect(resetStatsBtn_, &QPushButton::clicked, this, &ByteMonitorWidget::resetStats);
    connect(logView_, &QListView::customContextMenuRequested,
            this, &ByteMonitorWidget::onContextMenuRequested);
}

void ByteMonitorWidget::applyToolbarLayout(bool twoRow) {
    toolbarTwoRow_ = twoRow;
    if (!toolbarGrid_ || !toolbarLeft_ || !toolbarRight_) {
        return;
    }
    toolbarGrid_->removeWidget(toolbarLeft_);
    toolbarGrid_->removeWidget(toolbarRight_);
    toolbarGrid_->addWidget(toolbarLeft_, 0, 0);
    if (twoRow) {
        toolbarGrid_->addWidget(toolbarRight_, 1, 0, Qt::AlignLeft);
    } else {
        toolbarGrid_->addWidget(toolbarRight_, 0, 1, Qt::AlignRight);
    }
    toolbarGrid_->setColumnStretch(0, 1);
    toolbarGrid_->setColumnStretch(1, 0);
}

void ByteMonitorWidget::updateToolbarLayout(int availableWidth) {
    if (availableWidth <= 0) {
        return;
    }
    const int encodingReserve = (displayMode_ != DisplayMode::Hex) ? 76 : 0;
    if (!toolbarTwoRow_ && availableWidth < (kToolbarCollapseWidth + encodingReserve)) {
        applyToolbarLayout(true);
    } else if (toolbarTwoRow_ && availableWidth >= (kToolbarExpandWidth + encodingReserve)) {
        applyToolbarLayout(false);
    }
}

void ByteMonitorWidget::updateRxEncodingVisibility() {
    if (rxEncodingCombo_) {
        rxEncodingCombo_->setVisible(displayMode_ != DisplayMode::Hex);
    }
    if (isVisible()) {
        updateToolbarLayout(width());
    }
}

void ByteMonitorWidget::applyLogFilter() {
    if (!logModel_) {
        return;
    }
    bool showTx = true;
    bool showRx = true;
    bool showSys = true;
    bool warnErrorOnly = false;
    switch (filterPreset_) {
    case FilterPreset::All:
        break;
    case FilterPreset::Tx:
        showRx = false;
        showSys = false;
        break;
    case FilterPreset::Rx:
        showTx = false;
        showSys = false;
        break;
    case FilterPreset::TxRx:
        showSys = false;
        break;
    case FilterPreset::Sys:
        showTx = false;
        showRx = false;
        break;
    case FilterPreset::WarnErr:
        showTx = false;
        showRx = false;
        warnErrorOnly = true;
        break;
    }
    const QString keyword = filterEdit_ ? filterEdit_->text().trimmed() : QString();
    logModel_->setFilter(showTx, showRx, showSys, keyword, warnErrorOnly);
}

void ByteMonitorWidget::appendTx(const QByteArray& data) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, data]() { onTxData(data); }, Qt::QueuedConnection);
        return;
    }
    onTxData(data);
}

void ByteMonitorWidget::appendRx(const QByteArray& data) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, data]() { onRxData(data); }, Qt::QueuedConnection);
        return;
    }
    onRxData(data);
}

void ByteMonitorWidget::appendMessage(bool isTx, const QByteArray& data) {
    if (isTx) {
        appendTx(data);
    } else {
        appendRx(data);
    }
}

void ByteMonitorWidget::appendMessageWithClient(bool isTx, const QByteArray& data, int clientId) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, isTx, data, clientId]() {
            onClientTrafficData(isTx, data, clientId);
        }, Qt::QueuedConnection);
        return;
    }
    onClientTrafficData(isTx, data, clientId);
}

void ByteMonitorWidget::appendMessageWithPeer(bool isTx, const QByteArray& data, const QString& peerLabel) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, isTx, data, peerLabel]() {
            onPeerTrafficData(isTx, data, peerLabel);
        }, Qt::QueuedConnection);
        return;
    }
    onPeerTrafficData(isTx, data, peerLabel);
}

void ByteMonitorWidget::appendInfo(const QString& message) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, message]() { onInfoMessage(message); }, Qt::QueuedConnection);
        return;
    }
    onInfoMessage(message);
}

void ByteMonitorWidget::appendError(const QString& message) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, message]() { onErrorMessage(message); }, Qt::QueuedConnection);
        return;
    }
    onErrorMessage(message);
}

void ByteMonitorWidget::appendWarn(const QString& message) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, message]() { onWarnMessage(message); }, Qt::QueuedConnection);
        return;
    }
    onWarnMessage(message);
}

void ByteMonitorWidget::clear() {
    if (flushTimer_) {
        flushTimer_->stop();
    }
    pendingLines_.clear();
    if (logModel_) {
        logModel_->clearAll();
    }
    resetStats();
}

void ByteMonitorWidget::resetStats() {
    stats_.reset();
    droppedPendingCount_ = 0;
    lastAppendTimeMs_ = 0;
    updateStatsDisplay();
}

bool ByteMonitorWidget::hasEntries() const {
    return !pendingLines_.empty() || (logModel_ && logModel_->totalCount() > 0);
}

void ByteMonitorWidget::enqueuePendingLine(PendingLine&& line) {
    constexpr size_t kMaxPendingLines = static_cast<size_t>(config::Ui::kTrafficMonitorMaxBlockCount);
    while (pendingLines_.size() >= kMaxPendingLines) {
        pendingLines_.pop_front();
        ++droppedPendingCount_;
    }
    pendingLines_.push_back(std::move(line));
    if (paused_) {
        if (droppedPendingCount_ > 0) {
            updateStatsDisplay();
        }
        return;
    }
    if (flushTimer_ && !flushTimer_->isActive()) {
        flushTimer_->start(kUiFlushIntervalMs);
    }
}

void ByteMonitorWidget::enqueueTraffic(bool isTx, QByteArray data, const QString& clientLabel) {
    if (data.isEmpty()) {
        return;
    }
    stats_.update(isTx ? TrafficStats::Direction::Tx : TrafficStats::Direction::Rx, data.size());
    PendingLine line;
    line.kind = isTx ? PendingLine::Kind::Tx : PendingLine::Kind::Rx;
    line.payload = std::move(data);
    line.elapsedMs = elapsedTimer_.elapsed();
    line.timestampUtc = QDateTime::currentDateTimeUtc();
    line.clientLabel = clientLabel;
    enqueuePendingLine(std::move(line));
}

void ByteMonitorWidget::enqueueStatusMessage(PendingLine::Kind kind, QString message) {
    PendingLine line;
    line.kind = kind;
    line.message = std::move(message);
    line.elapsedMs = elapsedTimer_.elapsed();
    line.timestampUtc = QDateTime::currentDateTimeUtc();
    enqueuePendingLine(std::move(line));
}

void ByteMonitorWidget::onTxData(QByteArray data) {
    enqueueTraffic(true, std::move(data), QString());
}

void ByteMonitorWidget::onRxData(QByteArray data) {
    enqueueTraffic(false, std::move(data), QString());
}

void ByteMonitorWidget::onClientTrafficData(bool isTx, QByteArray data, int clientId) {
    enqueueTraffic(isTx, std::move(data), QStringLiteral("[Client %1]").arg(clientId));
}

void ByteMonitorWidget::onPeerTrafficData(bool isTx, QByteArray data, const QString& peerLabel) {
    const QString tag = peerLabel.isEmpty() ? QString() : QStringLiteral("[%1]").arg(peerLabel);
    enqueueTraffic(isTx, std::move(data), tag);
}

void ByteMonitorWidget::onInfoMessage(QString message) {
    enqueueStatusMessage(PendingLine::Kind::Info, std::move(message));
}

void ByteMonitorWidget::onErrorMessage(QString message) {
    enqueueStatusMessage(PendingLine::Kind::Error, std::move(message));
}

void ByteMonitorWidget::onWarnMessage(QString message) {
    enqueueStatusMessage(PendingLine::Kind::Warn, std::move(message));
}

void ByteMonitorWidget::onFlushPending() {
    flushPending();
    updateStatsDisplay();
}

void ByteMonitorWidget::onDisplayModeChanged(int index) {
    if (!displayModeCombo_ || index < 0) {
        return;
    }
    displayMode_ = static_cast<DisplayMode>(qBound(0, displayModeCombo_->itemData(index).toInt(), 2));
    updateRxEncodingVisibility();
    rebuildDisplay();
    saveSettings();
}

void ByteMonitorWidget::onRxEncodingChanged(int index) {
    if (!rxEncodingCombo_ || index < 0) {
        return;
    }
    rxEncoding_ = ::core::common::byte_codec::textEncodingFromInt(
        rxEncodingCombo_->itemData(index).toInt());
    rebuildDisplay();
    saveSettings();
}

void ByteMonitorWidget::onTimestampFormatChanged(int index) {
    timestampFormat_ = static_cast<TimestampFormat>(qBound(0, index, 2));
    rebuildDisplay();
    saveSettings();
}

void ByteMonitorWidget::onFilterPresetChanged(int index) {
    if (!filterCombo_ || index < 0) {
        return;
    }
    filterPreset_ = static_cast<FilterPreset>(qBound(0, filterCombo_->itemData(index).toInt(), 5));
    applyLogFilter();
    saveSettings();
}

void ByteMonitorWidget::onAutoScrollToggled(bool enabled) {
    if (enabled && logView_ && !autoScrollSyncing_) {
        logView_->scrollToBottom();
    }
    saveSettings();
}

void ByteMonitorWidget::onPauseToggled(bool checked) {
    paused_ = checked;
    if (pauseBtn_) {
        pauseBtn_->setText(paused_ ? tr("Resume") : tr("Pause"));
    }
    if (pausedBadgeLabel_) {
        pausedBadgeLabel_->setVisible(paused_);
    }
    if (paused_) {
        if (flushTimer_) {
            flushTimer_->stop();
        }
        return;
    }
    flushPending();
    updateStatsDisplay();
}

void ByteMonitorWidget::onClearClicked() {
    clear();
}

bool ByteMonitorWidget::exportToFile(const QString& filePath, QString* errorOut, bool filteredOnly) {
    if (!paused_) {
        flushPending();
    }
    if (!logModel_) {
        if (errorOut) {
            *errorOut = tr("Log model unavailable");
        }
        return false;
    }
    ::core::common::AtomicWriteError writeErr = ::core::common::AtomicWriteError::None;
    if (::core::common::writeLinesAtomic(filePath, logModel_->exportLines(filteredOnly), false, errorOut, &writeErr)) {
        return true;
    }
    if (errorOut && writeErr == ::core::common::AtomicWriteError::WriteFailed) {
        *errorOut = tr("Failed while writing text stream");
    }
    return false;
}

void ByteMonitorWidget::onSaveClicked() {
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Log"), QString(),
        tr("Text Files (*.txt);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!exportToFile(path, &error, true)) {
        appendError(tr("Cannot write file: %1 (%2)").arg(path, error));
    }
}

void ByteMonitorWidget::onCopyClicked() {
    flushPending();
    if (!logView_ || !logModel_) {
        return;
    }
    QStringList selectedText;
    const auto indexes = logView_->selectionModel()
        ? logView_->selectionModel()->selectedRows()
        : QModelIndexList{};
    for (const auto& index : indexes) {
        selectedText << logModel_->lineAt(index.row());
    }
    if (!selectedText.isEmpty()) {
        const QString text = selectedText.join(QStringLiteral("\n"));
        QApplication::clipboard()->setText(text);
        emit logCopied(text);
    }
}

void ByteMonitorWidget::onContextMenuRequested(const QPoint& pos) {
    if (!logView_ || !logModel_) {
        return;
    }
    const QModelIndexList selected = logView_->selectionModel()
        ? logView_->selectionModel()->selectedRows()
        : QModelIndexList{};
    const bool hasSelection = !selected.isEmpty();
    const bool singleRow = selected.size() == 1;
    const LogEntry entry = singleRow ? logModel_->entryAt(selected.first().row()) : LogEntry{};
    const bool hasPayload = singleRow && !entry.rawBytes.isEmpty() &&
        (entry.kind == LogEntry::Kind::Tx || entry.kind == LogEntry::Kind::Rx);
    const QString udpPeer = singleRow ? extractUdpPeerTag(entry.clientLabel) : QString();

    QMenu menu(this);
    QAction* copyAction = menu.addAction(tr("Copy"), this, &ByteMonitorWidget::onCopyClicked);
    copyAction->setEnabled(hasSelection);

    QAction* copyPayloadAction = menu.addAction(tr("Copy Payload"), this, [this, entry]() {
        const QString payloadText = (displayMode_ == DisplayMode::Ascii)
            ? ::core::common::byte_codec::decodeText(entry.rawBytes, rxEncoding_)
            : ::core::common::hex::hexSpaced(entry.rawBytes);
        QApplication::clipboard()->setText(payloadText);
        emit logCopied(payloadText);
    });
    copyPayloadAction->setEnabled(hasPayload);

    QAction* fillAction = menu.addAction(tr("Fill to Send"), this, [this, entry]() {
        emit fillToSendRequested(entry.rawBytes, displayMode_ != DisplayMode::Ascii);
    });
    fillAction->setEnabled(hasPayload);

    QAction* resendAction = menu.addAction(tr("Resend"), this, [this, entry]() {
        emit resendRequested(entry.rawBytes);
    });
    resendAction->setEnabled(hasPayload);

    if (!udpPeer.isEmpty()) {
        menu.addSeparator();
        menu.addAction(tr("Reply to Peer"), this, [this, udpPeer]() {
            emit replyToPeerRequested(udpPeer);
        });
    }
    menu.exec(logView_->mapToGlobal(pos));
}

QString ByteMonitorWidget::formatEntryTimestamp(const LogEntry& entry) const {
    switch (timestampFormat_) {
    case TimestampFormat::Absolute:
        return entry.timestampUtc.isValid()
            ? entry.timestampUtc.toLocalTime().toString(QStringLiteral("HH:mm:ss.zzz"))
            : entry.timestampText;
    case TimestampFormat::Relative:
        return QStringLiteral("+%1ms").arg(entry.deltaMs);
    case TimestampFormat::None:
        return {};
    }
    return {};
}

void ByteMonitorWidget::reformatLogEntry(LogEntry& entry) const {
    const QString ts = formatEntryTimestamp(entry);
    entry.timestampText = ts;
    const QPalette& pal = palette();
    const auto formatTraffic = [&entry, this]() {
        const QString formatted = formatData(entry.rawBytes);
        const QString sizeTag = QStringLiteral("[%1 B]").arg(entry.rawBytes.size());
        return entry.clientLabel.isEmpty()
            ? QStringLiteral("%1 %2").arg(sizeTag, formatted)
            : QStringLiteral("%1 %2 %3").arg(sizeTag, entry.clientLabel, formatted);
    };

    switch (entry.kind) {
    case LogEntry::Kind::Tx: {
        const QString body = formatTraffic();
        entry.text = ts.isEmpty() ? tr("[TX] %1").arg(body) : tr("[%1] [TX] %2").arg(ts, body);
        entry.color = ui::common::theme_ui::infoTextColor(pal);
        break;
    }
    case LogEntry::Kind::Rx: {
        const QString body = formatTraffic();
        entry.text = ts.isEmpty() ? tr("[RX] %1").arg(body) : tr("[%1] [RX] %2").arg(ts, body);
        entry.color = ui::common::theme_ui::successTextColor(pal);
        break;
    }
    case LogEntry::Kind::Info:
        entry.text = ts.isEmpty() ? tr("[INFO] %1").arg(entry.message) : tr("[%1] [INFO] %2").arg(ts, entry.message);
        entry.color = ui::common::theme_ui::mutedTextColor(pal);
        break;
    case LogEntry::Kind::Warn:
        entry.text = ts.isEmpty() ? tr("[WARN] %1").arg(entry.message) : tr("[%1] [WARN] %2").arg(ts, entry.message);
        entry.color = ui::common::theme_ui::warningTextColor(pal);
        break;
    case LogEntry::Kind::Error:
        entry.text = ts.isEmpty() ? tr("[ERROR] %1").arg(entry.message) : tr("[%1] [ERROR] %2").arg(ts, entry.message);
        entry.color = ui::common::theme_ui::errorTextColor(pal);
        break;
    }
}

LogEntry ByteMonitorWidget::buildLogEntry(const PendingLine& line) {
    const qint64 delta = (lastAppendTimeMs_ == 0) ? 0 : qMax<qint64>(0, line.elapsedMs - lastAppendTimeMs_);
    lastAppendTimeMs_ = line.elapsedMs;

    LogEntry entry;
    entry.kind = line.kind;
    entry.rawBytes = line.payload;
    entry.message = line.message;
    entry.timestampUtc = line.timestampUtc;
    entry.deltaMs = delta;
    entry.clientLabel = line.clientLabel;
    reformatLogEntry(entry);
    return entry;
}

void ByteMonitorWidget::flushPending() {
    if (paused_ || (pendingLines_.empty() && droppedPendingCount_ == 0) || !logModel_) {
        if (flushTimer_) {
            flushTimer_->stop();
        }
        return;
    }

    QList<LogEntry> batch;
    const int takeCount = qMin(kMaxBatchSize, static_cast<int>(pendingLines_.size()));
    batch.reserve(takeCount + (droppedPendingCount_ > 0 ? 1 : 0));
    if (droppedPendingCount_ > 0) {
        PendingLine notice;
        notice.kind = PendingLine::Kind::Warn;
        notice.message = tr("Paused overflow: dropped %1 buffered log entries").arg(droppedPendingCount_);
        notice.elapsedMs = elapsedTimer_.elapsed();
        notice.timestampUtc = QDateTime::currentDateTimeUtc();
        batch.append(buildLogEntry(notice));
        droppedPendingCount_ = 0;
    }
    for (int i = 0; i < takeCount; ++i) {
        batch.append(buildLogEntry(pendingLines_.front()));
        pendingLines_.pop_front();
    }
    logModel_->appendEntries(batch);

    if (flushTimer_) {
        if (pendingLines_.empty()) {
            flushTimer_->stop();
        } else {
            flushTimer_->start(kBacklogFlushIntervalMs);
        }
    }
    if (autoScrollBtn_ && autoScrollBtn_->isChecked() && logView_) {
        autoScrollSyncing_ = true;
        logView_->scrollToBottom();
        autoScrollSyncing_ = false;
    }
}

QString ByteMonitorWidget::formatData(const QByteArray& data) const {
    if (displayMode_ == DisplayMode::Ascii) {
        return ::core::common::byte_codec::formatSingleLineAscii(data, rxEncoding_);
    }
    if (displayMode_ == DisplayMode::HexAscii) {
        return QStringLiteral("%1 | %2").arg(
            ::core::common::hex::hexSpaced(data),
            ::core::common::byte_codec::formatHexAsciiPreview(data));
    }
    return ::core::common::hex::hexSpaced(data);
}

void ByteMonitorWidget::applyThemeStyles() {
    const QPalette& pal = palette();
    const QString infoToggle = ui::common::theme_ui::checkableToggleStyleSheet(
        pal, ui::common::theme_ui::ToggleTone::Info);
    const QString neutralBtn = ui::common::theme_ui::neutralActionStyleSheet(pal);
    if (autoScrollBtn_) {
        autoScrollBtn_->setStyleSheet(infoToggle);
    }
    if (pauseBtn_) {
        pauseBtn_->setStyleSheet(ui::common::theme_ui::checkableToggleStyleSheet(
            pal, ui::common::theme_ui::ToggleTone::Warning));
    }
    if (clearBtn_) {
        clearBtn_->setStyleSheet(neutralBtn);
    }
    if (saveBtn_) {
        saveBtn_->setStyleSheet(neutralBtn);
    }
    updateStatsStyles();
}

void ByteMonitorWidget::updateStatsStyles() {
    const QPalette& pal = palette();
    if (txStatsLabel_) {
        txStatsLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::infoTextColor(pal), true));
    }
    if (rxStatsLabel_) {
        rxStatsLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::successTextColor(pal), true));
    }
    if (pausedBadgeLabel_) {
        pausedBadgeLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::warningTextColor(pal), true));
    }
    if (droppedStatsLabel_) {
        droppedStatsLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::errorTextColor(pal), true));
    }
}

void ByteMonitorWidget::updateStatsDisplay() {
    if (txStatsLabel_) {
        txStatsLabel_->setText(
            tr("TX: %1 (%2)").arg(TrafficStats::formatBytes(stats_.txBytes)).arg(stats_.txFrames));
    }
    if (rxStatsLabel_) {
        rxStatsLabel_->setText(
            tr("RX: %1 (%2)").arg(TrafficStats::formatBytes(stats_.rxBytes)).arg(stats_.rxFrames));
    }
    if (droppedStatsLabel_) {
        droppedStatsLabel_->setVisible(droppedPendingCount_ > 0);
        if (droppedPendingCount_ > 0) {
            droppedStatsLabel_->setText(tr("Dropped: %1").arg(droppedPendingCount_));
        }
    }
}

void ByteMonitorWidget::rebuildDisplay() {
    if (!paused_) {
        flushPending();
    }
    if (!logModel_) {
        return;
    }
    logModel_->reformatAll([this](LogEntry& entry) { reformatLogEntry(entry); });
    if (autoScrollBtn_ && autoScrollBtn_->isChecked() && logView_ && !paused_) {
        autoScrollSyncing_ = true;
        logView_->scrollToBottom();
        autoScrollSyncing_ = false;
    }
}

bool ByteMonitorWidget::isPaused() const {
    return paused_;
}

void ByteMonitorWidget::setSettingsGroup(const QString& group) {
    settingsGroup_ = group;
    loadSettings();
    applyLogFilter();
    rebuildDisplay();
}

void ByteMonitorWidget::loadSettings() {
    if (settingsGroup_.isEmpty() || !settingsService_) {
        return;
    }
    using namespace core::common::settings_keys;
    const int displayMode = settingsService_->value(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kDisplayMode))).toInt();
    const int timestampFormat = settingsService_->value(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kTimestampFormat))).toInt();
    const QString rxEncKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kRxEncoding));
    const int rxEncoding = settingsService_->contains(rxEncKey)
        ? settingsService_->value(rxEncKey).toInt() : 0;
    const QString autoScrollKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kAutoScroll));
    const bool autoScroll = settingsService_->contains(autoScrollKey)
        ? settingsService_->value(autoScrollKey).toBool() : true;

    const int presetVal = loadFilterPresetValue(settingsService_, settingsGroup_);

    QSignalBlocker b1(displayModeCombo_);
    QSignalBlocker b2(timestampCombo_);
    QSignalBlocker b3(rxEncodingCombo_);
    QSignalBlocker b4(filterCombo_);
    QSignalBlocker b5(autoScrollBtn_);

    const int mode = qBound(0, displayMode, 2);
    displayMode_ = static_cast<DisplayMode>(mode);
    const int modeIdx = displayModeCombo_->findData(mode);
    displayModeCombo_->setCurrentIndex(modeIdx >= 0 ? modeIdx : 0);
    timestampFormat_ = static_cast<TimestampFormat>(qBound(0, timestampFormat, 2));
    timestampCombo_->setCurrentIndex(static_cast<int>(timestampFormat_));
    rxEncoding_ = ::core::common::byte_codec::textEncodingFromInt(rxEncoding);
    const int encIdx = rxEncodingCombo_->findData(static_cast<int>(rxEncoding_));
    rxEncodingCombo_->setCurrentIndex(encIdx >= 0 ? encIdx : 0);
    filterPreset_ = static_cast<FilterPreset>(qBound(0, presetVal, 5));
    const int filterIdx = filterCombo_->findData(static_cast<int>(filterPreset_));
    filterCombo_->setCurrentIndex(filterIdx >= 0 ? filterIdx : 0);
    autoScrollBtn_->setChecked(autoScroll);
    updateRxEncodingVisibility();
}

void ByteMonitorWidget::saveSettings() {
    if (settingsGroup_.isEmpty() || !settingsService_) {
        return;
    }
    using namespace core::common::settings_keys;
    settingsService_->setValue(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kDisplayMode)), static_cast<int>(displayMode_));
    settingsService_->setValue(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kTimestampFormat)), static_cast<int>(timestampFormat_));
    settingsService_->setValue(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kRxEncoding)), static_cast<int>(rxEncoding_));
    settingsService_->setValue(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kFilterPreset)), static_cast<int>(filterPreset_));
    settingsService_->setValue(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kAutoScroll)), autoScrollBtn_->isChecked());
}

void ByteMonitorWidget::retranslateUi() {
    if (displayModeCombo_) {
        QSignalBlocker b(displayModeCombo_);
        displayModeCombo_->clear();
        displayModeCombo_->addItem(tr("HEX"), static_cast<int>(DisplayMode::Hex));
        displayModeCombo_->addItem(tr("ASCII"), static_cast<int>(DisplayMode::Ascii));
        displayModeCombo_->addItem(tr("HEX+ASCII"), static_cast<int>(DisplayMode::HexAscii));
        const int idx = displayModeCombo_->findData(static_cast<int>(displayMode_));
        displayModeCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
        displayModeCombo_->setToolTip(tr("Display format"));
    }
    if (timestampCombo_) {
        QSignalBlocker b(timestampCombo_);
        timestampCombo_->clear();
        timestampCombo_->addItem(tr("Absolute"));
        timestampCombo_->addItem(tr("Relative"));
        timestampCombo_->addItem(tr("None"));
        timestampCombo_->setCurrentIndex(static_cast<int>(timestampFormat_));
    }
    if (rxEncodingCombo_) {
        rxEncodingCombo_->setToolTip(tr("Receive text decoding"));
    }
    if (filterCombo_) {
        QSignalBlocker b(filterCombo_);
        filterCombo_->clear();
        filterCombo_->addItem(tr("All"), static_cast<int>(FilterPreset::All));
        filterCombo_->addItem(tr("TX"), static_cast<int>(FilterPreset::Tx));
        filterCombo_->addItem(tr("RX"), static_cast<int>(FilterPreset::Rx));
        filterCombo_->addItem(tr("TX + RX"), static_cast<int>(FilterPreset::TxRx));
        filterCombo_->addItem(tr("SYS"), static_cast<int>(FilterPreset::Sys));
        filterCombo_->addItem(tr("Warn & Err"), static_cast<int>(FilterPreset::WarnErr));
        const int idx = filterCombo_->findData(static_cast<int>(filterPreset_));
        filterCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
        filterCombo_->setToolTip(tr("Filter log entries by direction or severity"));
    }
    if (filterEdit_) filterEdit_->setPlaceholderText(tr("Filter..."));
    if (autoScrollBtn_) {
        autoScrollBtn_->setText(tr("Auto Scroll"));
        QFont boldFont = autoScrollBtn_->font();
        boldFont.setWeight(QFont::DemiBold);
        autoScrollBtn_->setMinimumWidth(QFontMetrics(boldFont).horizontalAdvance(autoScrollBtn_->text()) + 22);
    }
    if (pauseBtn_) {
        pauseBtn_->setText(paused_ ? tr("Resume") : tr("Pause"));
        QFont boldFont = pauseBtn_->font();
        boldFont.setWeight(QFont::DemiBold);
        const int maxPauseW = qMax(QFontMetrics(boldFont).horizontalAdvance(tr("Pause")),
                                   QFontMetrics(boldFont).horizontalAdvance(tr("Resume")));
        pauseBtn_->setMinimumWidth(maxPauseW + 22);
    }
    if (pausedBadgeLabel_) pausedBadgeLabel_->setText(tr("[PAUSED]"));
    if (clearBtn_) clearBtn_->setText(tr("Clear"));
    if (saveBtn_) saveBtn_->setText(tr("Save"));
    if (resetStatsBtn_) resetStatsBtn_->setText(tr("Reset"));
    updateStatsDisplay();
}

bool ByteMonitorWidget::eventFilter(QObject* watched, QEvent* event) {
    if (watched == logView_ && event && event->type() == QEvent::KeyPress) {
        if (isTextInputFocused()) {
            return false;
        }
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Space && keyEvent->modifiers() == Qt::NoModifier) {
            if (pauseBtn_) pauseBtn_->toggle();
            return true;
        }
        if (keyEvent->modifiers() == Qt::ControlModifier && keyEvent->key() == Qt::Key_C) {
            onCopyClicked();
            return true;
        }
        if (keyEvent->modifiers() == Qt::ControlModifier && keyEvent->key() == Qt::Key_L) {
            onClearClicked();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ByteMonitorWidget::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
        rebuildDisplay();
    }
    QWidget::changeEvent(event);
}

void ByteMonitorWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (event) {
        updateToolbarLayout(event->size().width());
    }
}

} // namespace ui::widgets
