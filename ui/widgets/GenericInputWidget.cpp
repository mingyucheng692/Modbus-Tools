// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "GenericInputWidget.h"
#include "Config.h"
#include "common/ByteCodec.h"
#include "common/HexFormat.h"
#include "common/SettingsKeys.h"
#include "common/ThemeUi.h"
#include "infra/config/ISettingsService.h"
#include <QButtonGroup>
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QVariant>
#include <QVariantMap>

namespace ui::widgets {

namespace {

constexpr int kMaxHistoryEntries = 20;
constexpr int kControlHexCollapseWidth = 580;
constexpr int kControlHexExpandWidth = 605;
constexpr int kControlAsciiExtraWidth = 140;

QString formatHexParseError(const ::core::common::byte_codec::HexParseFailure& failure) {
    switch (failure.error) {
    case ::core::common::byte_codec::HexParseError::Empty:
        return GenericInputWidget::tr("Payload cannot be empty");
    case ::core::common::byte_codec::HexParseError::InvalidCharacter:
        return GenericInputWidget::tr("Invalid HEX character '%1' detected").arg(failure.invalidChar);
    case ::core::common::byte_codec::HexParseError::OddDigitCount:
        return GenericInputWidget::tr("HEX payload must contain an even number of digits");
    case ::core::common::byte_codec::HexParseError::None:
        return {};
    }
    return {};
}

QString historyPreviewText(const GenericInputWidget::HistoryEntry& entry) {
    QString oneLine = entry.text;
    oneLine.replace(QLatin1Char('\r'), QLatin1Char(' '));
    oneLine.replace(QLatin1Char('\n'), QLatin1Char(' '));
    oneLine = oneLine.trimmed();
    if (oneLine.size() > 36) {
        oneLine = oneLine.left(33) + QStringLiteral("...");
    }
    const QString tag = entry.isHex ? QStringLiteral("[HEX]") : QStringLiteral("[ASCII]");
    return QStringLiteral("%1 %2").arg(tag, oneLine);
}

} // namespace

GenericInputWidget::GenericInputWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent),
      settingsService_(settingsService) {
    setupUi();
    setupConnections();
    updateFormatControlState();
    retranslateUi();
    applyThemeStyles();
    updateStatusHint();
}

GenericInputWidget::~GenericInputWidget() = default;

void GenericInputWidget::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(4);

    inputEdit_ = new QTextEdit(this);
    inputEdit_->setObjectName(QStringLiteral("genericInputEdit"));
    inputEdit_->setLineWrapMode(QTextEdit::WidgetWidth);
    inputEdit_->setMinimumHeight(48);
    inputEdit_->installEventFilter(this);
    mainLayout->addWidget(inputEdit_, 1);

    setupControlBar(mainLayout);

    stopShortcut_ = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    stopShortcut_->setContext(Qt::WidgetWithChildrenShortcut);
    stopShortcut_->setEnabled(false);
}

void GenericInputWidget::setupControlBar(QVBoxLayout* mainLayout) {
    controlGrid_ = new QGridLayout();
    controlGrid_->setContentsMargins(0, 0, 0, 0);
    controlGrid_->setHorizontalSpacing(4);
    controlGrid_->setVerticalSpacing(2);

    controlLeft_ = new QWidget(this);
    auto* leftLayout = new QHBoxLayout(controlLeft_);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(4);

    hexBtn_ = new QPushButton(controlLeft_);
    hexBtn_->setObjectName(QStringLiteral("genericInputHexBtn"));
    hexBtn_->setCheckable(true);
    hexBtn_->setChecked(true);
    asciiBtn_ = new QPushButton(controlLeft_);
    asciiBtn_->setObjectName(QStringLiteral("genericInputAsciiBtn"));
    asciiBtn_->setCheckable(true);

    formatGroup_ = new QButtonGroup(this);
    formatGroup_->addButton(hexBtn_, 0);
    formatGroup_->addButton(asciiBtn_, 1);
    leftLayout->addWidget(hexBtn_);
    leftLayout->addWidget(asciiBtn_);

    formatBtn_ = new QPushButton(controlLeft_);
    formatBtn_->setObjectName(QStringLiteral("genericInputFormatBtn"));
    leftLayout->addWidget(formatBtn_);

    lineEndingCombo_ = new QComboBox(controlLeft_);
    lineEndingCombo_->setObjectName(QStringLiteral("genericInputLineEndingCombo"));
    lineEndingCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    lineEndingCombo_->setMinimumWidth(86);
    lineEndingCombo_->addItem(tr("No LF"), QVariant(0));
    lineEndingCombo_->addItem(tr("CR (\\r)"), QVariant(1));
    lineEndingCombo_->addItem(tr("LF (\\n)"), QVariant(2));
    lineEndingCombo_->addItem(tr("CRLF (\\r\\n)"), QVariant(3));
    leftLayout->addWidget(lineEndingCombo_);

    encodingCombo_ = new QComboBox(controlLeft_);
    encodingCombo_->setObjectName(QStringLiteral("genericInputEncodingCombo"));
    encodingCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    encodingCombo_->setMinimumWidth(82);
    encodingCombo_->addItem(QStringLiteral("UTF-8"), QVariant(0));
    encodingCombo_->addItem(QStringLiteral("Latin-1"), QVariant(1));
    encodingCombo_->addItem(QStringLiteral("ASCII"), QVariant(3));
    leftLayout->addWidget(encodingCombo_);

    autoSendBtn_ = new QPushButton(controlLeft_);
    autoSendBtn_->setObjectName(QStringLiteral("genericInputAutoSendBtn"));
    autoSendBtn_->setCheckable(true);
    leftLayout->addWidget(autoSendBtn_);

    intervalSpin_ = new QSpinBox(controlLeft_);
    intervalSpin_->setObjectName(QStringLiteral("genericInputIntervalSpin"));
    intervalSpin_->setRange(config::GenericIo::kMinInputIntervalMs,
                            config::GenericIo::kMaxInputIntervalMs);
    intervalSpin_->setValue(config::GenericIo::kDefaultInputIntervalMs);
    intervalSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    intervalSpin_->setAlignment(Qt::AlignCenter);
    intervalSpin_->setFixedWidth(64);
    intervalSpin_->setEnabled(false);
    leftLayout->addWidget(intervalSpin_);

    historyBtn_ = new QPushButton(controlLeft_);
    historyBtn_->setObjectName(QStringLiteral("genericInputHistoryBtn"));
    historyMenu_ = new QMenu(historyBtn_);
    historyBtn_->setMenu(historyMenu_);
    historyBtn_->setEnabled(false);
    leftLayout->addWidget(historyBtn_);

    controlRight_ = new QWidget(this);
    auto* rightLayout = new QHBoxLayout(controlRight_);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(4);

    statusHintLabel_ = new QLabel(controlRight_);
    statusHintLabel_->setObjectName(QStringLiteral("genericInputStatusHintLabel"));
    statusHintLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    statusHintLabel_->setMinimumWidth(48);
    rightLayout->addWidget(statusHintLabel_, 1);

    clearBtn_ = new QPushButton(controlRight_);
    clearBtn_->setObjectName(QStringLiteral("genericInputClearBtn"));
    rightLayout->addWidget(clearBtn_);

    sendBtn_ = new QPushButton(controlRight_);
    sendBtn_->setObjectName(QStringLiteral("genericInputSendBtn"));
    sendBtn_->setMinimumWidth(68);
    rightLayout->addWidget(sendBtn_);

    applyControlLayout(false);
    mainLayout->addLayout(controlGrid_);
}

void GenericInputWidget::applyControlLayout(bool twoRow) {
    controlTwoRow_ = twoRow;
    if (!controlGrid_ || !controlLeft_ || !controlRight_) {
        return;
    }
    controlGrid_->removeWidget(controlLeft_);
    controlGrid_->removeWidget(controlRight_);
    if (twoRow) {
        controlGrid_->addWidget(controlLeft_, 0, 0, Qt::AlignLeft);
        controlGrid_->addWidget(controlRight_, 1, 0);
        controlGrid_->setColumnStretch(0, 1);
        controlGrid_->setColumnStretch(1, 0);
    } else {
        controlGrid_->addWidget(controlLeft_, 0, 0);
        controlGrid_->addWidget(controlRight_, 0, 1);
        controlGrid_->setColumnStretch(0, 0);
        controlGrid_->setColumnStretch(1, 1);
    }
}

void GenericInputWidget::updateControlLayout(int availableWidth) {
    if (availableWidth <= 0) {
        return;
    }
    const bool isAscii = asciiBtn_ && asciiBtn_->isChecked();
    const int extra = isAscii ? kControlAsciiExtraWidth : 0;
    if (!controlTwoRow_ && availableWidth < (kControlHexCollapseWidth + extra)) {
        applyControlLayout(true);
    } else if (controlTwoRow_ && availableWidth >= (kControlHexExpandWidth + extra)) {
        applyControlLayout(false);
    }
}

void GenericInputWidget::setupConnections() {
    connect(inputEdit_, &QTextEdit::textChanged, this, [this]() {
        if (hasInputError_) {
            hasInputError_ = false;
            lastValidationError_.clear();
            inputEdit_->setToolTip(QString());
            applyThemeStyles();
        }
        updateStatusHint();
    });
    connect(formatGroup_, &QButtonGroup::idClicked, this, &GenericInputWidget::onModeToggled);
    connect(formatBtn_, &QPushButton::clicked, this, &GenericInputWidget::onFormatClicked);
    connect(autoSendBtn_, &QPushButton::toggled, this, &GenericInputWidget::onAutoSendToggled);
    connect(autoSendBtn_, &QPushButton::toggled, this, &GenericInputWidget::saveSettings);
    connect(intervalSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (autoSendBtn_ && autoSendBtn_->isChecked()) {
            emit autoSendIntervalChanged(val);
        }
        saveSettings();
    });
    connect(clearBtn_, &QPushButton::clicked, this, [this]() {
        if (inputEdit_) {
            inputEdit_->clear();
        }
    });
    connect(sendBtn_, &QPushButton::clicked, this, [this]() {
        if (autoSendRunning_) {
            onStopAutoSendTriggered();
            return;
        }
        onSendClicked();
    });
    connect(stopShortcut_, &QShortcut::activated, this, &GenericInputWidget::onStopAutoSendTriggered);
    connect(lineEndingCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        updateStatusHint();
        saveSettings();
    });
    connect(encodingCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        updateStatusHint();
        saveSettings();
    });
}

void GenericInputWidget::applyThemeStyles() {
    const QPalette& pal = palette();
    if (inputEdit_) {
        inputEdit_->setStyleSheet(hasInputError_
            ? ui::common::theme_ui::inputErrorBorderStyleSheet(pal, QStringLiteral("QTextEdit"))
            : QString());
    }
    const QString infoToggle = ui::common::theme_ui::checkableToggleStyleSheet(
        pal, ui::common::theme_ui::ToggleTone::Info);
    const QString neutralBtn = ui::common::theme_ui::neutralActionStyleSheet(pal);
    if (hexBtn_) hexBtn_->setStyleSheet(infoToggle);
    if (asciiBtn_) asciiBtn_->setStyleSheet(infoToggle);
    if (autoSendBtn_) autoSendBtn_->setStyleSheet(infoToggle);
    if (formatBtn_) formatBtn_->setStyleSheet(neutralBtn);
    if (historyBtn_) {
        historyBtn_->setStyleSheet(neutralBtn + QStringLiteral(" QPushButton { padding-right: 18px; }"));
    }
    if (clearBtn_) clearBtn_->setStyleSheet(neutralBtn);
    updateSendButtonState();
    updateStatusHint();
}

void GenericInputWidget::updateFormatControlState() {
    const bool isHex = !hexBtn_ || hexBtn_->isChecked();
    if (formatBtn_) {
        formatBtn_->setVisible(isHex);
    }
    if (lineEndingCombo_) {
        lineEndingCombo_->setVisible(!isHex);
        lineEndingCombo_->setEnabled(!isHex);
    }
    if (encodingCombo_) {
        encodingCombo_->setVisible(!isHex);
        encodingCombo_->setEnabled(!isHex);
    }
    if (isVisible()) {
        updateControlLayout(width());
    }
}

void GenericInputWidget::updateSendButtonState() {
    if (!sendBtn_) {
        return;
    }
    if (autoSendRunning_) {
        sendBtn_->setText(tr("Stop (Esc)"));
        sendBtn_->setToolTip(tr("Stop auto-send (Esc)"));
        sendBtn_->setEnabled(true);
        const QString errHex = ui::common::theme_ui::errorTextColor(palette()).name(QColor::HexRgb);
        sendBtn_->setStyleSheet(QStringLiteral(
            "QPushButton { border: 1px solid %1; color: %1; font-weight: 600; border-radius: 3px; padding: 3px 10px; }")
            .arg(errHex));
    } else {
        sendBtn_->setText(tr("Send"));
        sendBtn_->setToolTip(sendControlsEnabled_ ? tr("Send data (Ctrl+Enter)") : disabledTooltip_);
        sendBtn_->setEnabled(sendControlsEnabled_);
        sendBtn_->setStyleSheet(ui::common::theme_ui::primaryActionStyleSheet(palette()));
    }
    if (stopShortcut_) {
        stopShortcut_->setEnabled(autoSendRunning_);
    }
}

void GenericInputWidget::updateStatusHint() {
    if (!statusHintLabel_) {
        return;
    }
    const QPalette& pal = palette();
    if (hasInputError_ && !lastValidationError_.isEmpty()) {
        statusHintLabel_->setText(lastValidationError_);
        statusHintLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::errorTextColor(pal)));
        return;
    }
    if (!sendControlsEnabled_) {
        statusHintLabel_->setText(disabledTooltip_.isEmpty() ? tr("Disconnected") : disabledTooltip_);
        statusHintLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::warningTextColor(pal)));
        return;
    }
    const QString text = inputEdit_ ? inputEdit_->toPlainText() : QString();
    if (text.isEmpty()) {
        statusHintLabel_->setText(tr("0 B | Ready"));
        statusHintLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::mutedTextColor(pal)));
        return;
    }
    QByteArray payload;
    QString err;
    if (!tryBuildPayload(&payload, &err)) {
        statusHintLabel_->setText(err);
        statusHintLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::warningTextColor(pal)));
        return;
    }
    statusHintLabel_->setText(tr("%1 B | Ready").arg(payload.size()));
    statusHintLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
        ui::common::theme_ui::mutedTextColor(pal)));
}

void GenericInputWidget::onModeToggled(int /*id*/) {
    hasInputError_ = false;
    lastValidationError_.clear();
    if (inputEdit_) {
        inputEdit_->setToolTip(QString());
    }
    updateFormatControlState();
    applyThemeStyles();
    saveSettings();
}

void GenericInputWidget::onFormatClicked() {
    if (!inputEdit_ || (hexBtn_ && !hexBtn_->isChecked())) {
        return;
    }
    const auto parsed = ::core::common::byte_codec::parseStrictHex(inputEdit_->toPlainText());
    if (parsed.isErr()) {
        lastValidationError_ = formatHexParseError(parsed.error());
        hasInputError_ = true;
        applyThemeStyles();
        emit validationFailed(lastValidationError_);
        return;
    }
    const QSignalBlocker blocker(inputEdit_);
    inputEdit_->setPlainText(::core::common::hex::hexSpaced(parsed.value()));
    hasInputError_ = false;
    lastValidationError_.clear();
    applyThemeStyles();
}

void GenericInputWidget::setSettingsGroup(const QString& group) {
    settingsGroup_ = group;
    historyEntries_.clear();
    rebuildHistoryMenu();
    loadSettings();
}

void GenericInputWidget::loadSettings() {
    if (settingsGroup_.isEmpty() || !settingsService_) {
        return;
    }
    using namespace core::common::settings_keys;
    const QString format = settingsService_->value(
        makeKey(settingsGroup_, QLatin1StringView(suffixes::kFormat))).toString().toLower();
    const QString intervalKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kIntervalMs));
    const int intervalMs = settingsService_->contains(intervalKey)
        ? settingsService_->value(intervalKey).toInt()
        : config::GenericIo::kDefaultInputIntervalMs;
    const QString lineEndingKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kLineEnding));
    const int lineEnding = settingsService_->contains(lineEndingKey)
        ? settingsService_->value(lineEndingKey).toInt() : 0;
    const QString encodingKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kEncoding));
    const int encoding = settingsService_->contains(encodingKey)
        ? settingsService_->value(encodingKey).toInt() : 0;

    {
        QSignalBlocker b1(hexBtn_);
        QSignalBlocker b2(asciiBtn_);
        QSignalBlocker b3(autoSendBtn_);
        QSignalBlocker b4(intervalSpin_);
        QSignalBlocker b5(lineEndingCombo_);
        QSignalBlocker b6(encodingCombo_);
        if (format == QStringLiteral("ascii")) {
            asciiBtn_->setChecked(true);
        } else {
            hexBtn_->setChecked(true);
        }
        // Poka-Yoke: auto-send is never auto-enabled on load for safety
        autoSendBtn_->setChecked(false);
        autoSendRunning_ = false;
        intervalSpin_->setValue(intervalMs);
        intervalSpin_->setEnabled(false);
        lineEndingCombo_->setCurrentIndex(qBound(0, lineEnding, 3));
        const int encIndex = encodingCombo_->findData(encoding);
        encodingCombo_->setCurrentIndex(encIndex >= 0 ? encIndex : 0);
    }

    loadHistory();
    updateFormatControlState();
    updateSendButtonState();
    updateStatusHint();
}

void GenericInputWidget::saveSettings() {
    if (settingsGroup_.isEmpty() || !settingsService_) {
        return;
    }
    using namespace core::common::settings_keys;
    const QString format = (hexBtn_ && hexBtn_->isChecked())
        ? QStringLiteral("hex") : QStringLiteral("ascii");
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kFormat)), format);
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kAutoSend)), autoSendBtn_->isChecked());
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kIntervalMs)), intervalSpin_->value());
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kLineEnding)), lineEndingCombo_->currentData().toInt());
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kEncoding)), encodingCombo_->currentData().toInt());
}

bool GenericInputWidget::tryBuildPayload(QByteArray* out, QString* errorOut) const {
    if (!inputEdit_) {
        if (errorOut) *errorOut = tr("Internal error: input editor missing");
        return false;
    }
    const QString text = inputEdit_->toPlainText();
    if (text.isEmpty()) {
        if (errorOut) *errorOut = tr("Payload cannot be empty");
        return false;
    }

    QByteArray data;
    if (hexBtn_ && hexBtn_->isChecked()) {
        const auto hexRes = ::core::common::byte_codec::parseStrictHex(text);
        if (hexRes.isErr()) {
            if (errorOut) *errorOut = formatHexParseError(hexRes.error());
            return false;
        }
        data = hexRes.value();
    } else {
        const auto enc = ::core::common::byte_codec::textEncodingFromInt(
            encodingCombo_ ? encodingCombo_->currentData().toInt() : 0);
        data = ::core::common::byte_codec::encodeText(text, enc);
        const int ending = lineEndingCombo_ ? lineEndingCombo_->currentData().toInt() : 0;
        switch (ending) {
        case 1: data.append('\r'); break;
        case 2: data.append('\n'); break;
        case 3: data.append("\r\n"); break;
        default: break;
        }
    }

    if (out) {
        *out = std::move(data);
    }
    return true;
}

QByteArray GenericInputWidget::getData() const {
    QByteArray data;
    return tryBuildPayload(&data) ? data : QByteArray{};
}

void GenericInputWidget::fillPayload(const QByteArray& data, bool asHex) {
    {
        QSignalBlocker b1(hexBtn_);
        QSignalBlocker b2(asciiBtn_);
        if (asHex) {
            hexBtn_->setChecked(true);
        } else {
            asciiBtn_->setChecked(true);
        }
    }
    updateFormatControlState();
    if (inputEdit_) {
        const auto enc = ::core::common::byte_codec::textEncodingFromInt(
            encodingCombo_ ? encodingCombo_->currentData().toInt() : 0);
        inputEdit_->setPlainText(asHex
            ? ::core::common::hex::hexSpaced(data)
            : ::core::common::byte_codec::decodeText(data, enc));
    }
    hasInputError_ = false;
    lastValidationError_.clear();
    applyThemeStyles();
    saveSettings();
}

void GenericInputWidget::setSendControlsEnabled(bool enabled, const QString& disabledTooltip) {
    sendControlsEnabled_ = enabled;
    disabledTooltip_ = disabledTooltip;
    if (autoSendBtn_) {
        autoSendBtn_->setEnabled(enabled);
        if (!enabled && autoSendBtn_->isChecked()) {
            autoSendBtn_->setChecked(false);
        }
    }
    if (intervalSpin_) {
        intervalSpin_->setEnabled(enabled && autoSendBtn_ && autoSendBtn_->isChecked());
    }
    updateSendButtonState();
    updateStatusHint();
}

void GenericInputWidget::onSendClicked() {
    if (!sendControlsEnabled_) {
        return;
    }
    QByteArray data;
    QString error;
    if (!tryBuildPayload(&data, &error)) {
        lastValidationError_ = error;
        hasInputError_ = true;
        applyThemeStyles();
        emit validationFailed(error);
        return;
    }
    hasInputError_ = false;
    lastValidationError_.clear();
    applyThemeStyles();
    if (inputEdit_) {
        HistoryEntry entry;
        entry.text = inputEdit_->toPlainText();
        entry.isHex = !hexBtn_ || hexBtn_->isChecked();
        entry.lineEnding = lineEndingCombo_ ? lineEndingCombo_->currentData().toInt() : 0;
        entry.encoding = encodingCombo_ ? encodingCombo_->currentData().toInt() : 0;
        addToHistory(entry);
    }
    emit sendRequested(data);
}

void GenericInputWidget::onAutoSendToggled(bool checked) {
    autoSendRunning_ = checked && sendControlsEnabled_;
    if (intervalSpin_) {
        intervalSpin_->setEnabled(autoSendRunning_);
    }
    updateSendButtonState();
    emit autoSendToggled(checked, intervalSpin_ ? intervalSpin_->value() : 0);
}

void GenericInputWidget::onStopAutoSendTriggered() {
    if (!autoSendRunning_) {
        return;
    }
    if (autoSendBtn_ && autoSendBtn_->isChecked()) {
        autoSendBtn_->setChecked(false);
        return;
    }
    setAutoSendEnabled(false);
    emit autoSendToggled(false, intervalSpin_ ? intervalSpin_->value() : 0);
}

void GenericInputWidget::setAutoSendEnabled(bool enabled) {
    autoSendRunning_ = enabled && sendControlsEnabled_;
    if (autoSendBtn_) {
        QSignalBlocker blocker(autoSendBtn_);
        autoSendBtn_->setChecked(enabled);
    }
    if (intervalSpin_) {
        intervalSpin_->setEnabled(autoSendRunning_);
    }
    updateSendButtonState();
}

bool GenericInputWidget::isAutoSendEnabled() const {
    return autoSendBtn_ && autoSendBtn_->isChecked();
}

void GenericInputWidget::applyHistoryEntry(const HistoryEntry& entry) {
    {
        QSignalBlocker b1(hexBtn_);
        QSignalBlocker b2(asciiBtn_);
        QSignalBlocker b3(lineEndingCombo_);
        QSignalBlocker b4(encodingCombo_);
        if (entry.isHex) {
            hexBtn_->setChecked(true);
        } else {
            asciiBtn_->setChecked(true);
        }
        lineEndingCombo_->setCurrentIndex(qBound(0, entry.lineEnding, 3));
        const int encIdx = encodingCombo_->findData(entry.encoding);
        encodingCombo_->setCurrentIndex(encIdx >= 0 ? encIdx : 0);
    }
    updateFormatControlState();
    if (inputEdit_) {
        inputEdit_->setPlainText(entry.text);
    }
    hasInputError_ = false;
    lastValidationError_.clear();
    applyThemeStyles();
    saveSettings();
}

void GenericInputWidget::rebuildHistoryMenu() {
    if (!historyMenu_ || !historyBtn_) {
        return;
    }
    historyMenu_->clear();
    for (const auto& entry : historyEntries_) {
        QAction* act = historyMenu_->addAction(historyPreviewText(entry));
        connect(act, &QAction::triggered, this, [this, entry]() { applyHistoryEntry(entry); });
    }
    historyBtn_->setEnabled(!historyEntries_.isEmpty());
}

void GenericInputWidget::addToHistory(const HistoryEntry& entry) {
    if (entry.text.isEmpty()) {
        return;
    }
    for (qsizetype i = 0; i < historyEntries_.size(); ++i) {
        if (historyEntries_[i].text == entry.text && historyEntries_[i].isHex == entry.isHex) {
            historyEntries_.removeAt(i);
            break;
        }
    }
    historyEntries_.prepend(entry);
    while (historyEntries_.size() > kMaxHistoryEntries) {
        historyEntries_.removeLast();
    }
    rebuildHistoryMenu();
    saveHistory();
}

void GenericInputWidget::saveHistory() {
    if (settingsGroup_.isEmpty() || !settingsService_) {
        return;
    }
    QVariantList v2List;
    QStringList legacyList;
    v2List.reserve(historyEntries_.size());
    legacyList.reserve(historyEntries_.size());
    for (const auto& entry : historyEntries_) {
        QVariantMap map;
        map.insert(QStringLiteral("text"), entry.text);
        map.insert(QStringLiteral("isHex"), entry.isHex);
        map.insert(QStringLiteral("lineEnding"), entry.lineEnding);
        map.insert(QStringLiteral("encoding"), entry.encoding);
        v2List.append(map);
        legacyList.append(entry.text);
    }
    using namespace core::common::settings_keys;
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kSendHistoryV2)), v2List);
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kSendHistory)), legacyList);
}

void GenericInputWidget::loadHistory() {
    historyEntries_.clear();
    if (settingsGroup_.isEmpty() || !settingsService_) {
        rebuildHistoryMenu();
        return;
    }
    using namespace core::common::settings_keys;
    const QString v2Key = makeKey(settingsGroup_, QLatin1StringView(suffixes::kSendHistoryV2));
    if (settingsService_->contains(v2Key)) {
        const QVariantList items = settingsService_->value(v2Key).toList();
        for (const QVariant& item : items) {
            const QVariantMap map = item.toMap();
            const QString text = map.value(QStringLiteral("text")).toString();
            if (!text.isEmpty()) {
                HistoryEntry entry;
                entry.text = text;
                entry.isHex = map.value(QStringLiteral("isHex"), true).toBool();
                entry.lineEnding = map.value(QStringLiteral("lineEnding"), 0).toInt();
                entry.encoding = map.value(QStringLiteral("encoding"), 0).toInt();
                historyEntries_.append(entry);
            }
        }
        rebuildHistoryMenu();
        return;
    }
    const QString legacyKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kSendHistory));
    if (settingsService_->contains(legacyKey)) {
        const QStringList items = settingsService_->value(legacyKey).toStringList();
        for (const QString& text : items) {
            if (!text.isEmpty()) {
                historyEntries_.append({text, true, 0, 0});
            }
        }
    }
    rebuildHistoryMenu();
}

void GenericInputWidget::retranslateUi() {
    if (inputEdit_) inputEdit_->setPlaceholderText(tr("Enter data to send..."));
    if (hexBtn_) hexBtn_->setText(tr("HEX"));
    if (asciiBtn_) asciiBtn_->setText(tr("ASCII"));
    if (hexBtn_ && asciiBtn_) {
        QFont boldFont = hexBtn_->font();
        boldFont.setWeight(QFont::DemiBold);
        const QFontMetrics boldFm(boldFont);
        const int minToggleW = qMax(54, qMax(boldFm.horizontalAdvance(hexBtn_->text()),
                                             boldFm.horizontalAdvance(asciiBtn_->text())) + 18);
        hexBtn_->setMinimumWidth(minToggleW);
        asciiBtn_->setMinimumWidth(minToggleW);
    }
    if (formatBtn_) {
        formatBtn_->setText(tr("Format"));
        formatBtn_->setToolTip(tr("Format HEX bytes with uppercase space-separated pairs"));
    }
    if (autoSendBtn_) {
        autoSendBtn_->setText(tr("Auto"));
        QFont boldFont = autoSendBtn_->font();
        boldFont.setWeight(QFont::DemiBold);
        autoSendBtn_->setMinimumWidth(QFontMetrics(boldFont).horizontalAdvance(autoSendBtn_->text()) + 18);
        autoSendBtn_->setToolTip(tr("Send repeatedly at fixed interval"));
    }
    if (intervalSpin_) {
        intervalSpin_->setSuffix(tr(" ms"));
        intervalSpin_->setToolTip(tr("Auto-send interval (ms)"));
    }
    if (historyBtn_) {
        historyBtn_->setText(tr("History"));
        historyBtn_->setToolTip(tr("Recent sent messages"));
    }
    if (clearBtn_) clearBtn_->setText(tr("Clear"));
    if (lineEndingCombo_) {
        QSignalBlocker b(lineEndingCombo_);
        const int current = lineEndingCombo_->currentIndex();
        lineEndingCombo_->clear();
        lineEndingCombo_->addItem(tr("No LF"), QVariant(0));
        lineEndingCombo_->addItem(tr("CR (\\r)"), QVariant(1));
        lineEndingCombo_->addItem(tr("LF (\\n)"), QVariant(2));
        lineEndingCombo_->addItem(tr("CRLF (\\r\\n)"), QVariant(3));
        lineEndingCombo_->setCurrentIndex(current);
        lineEndingCombo_->setToolTip(tr("Line ending appended on send"));
    }
    if (encodingCombo_) {
        QSignalBlocker b(encodingCombo_);
        const int current = encodingCombo_->currentIndex();
        encodingCombo_->setItemText(0, tr("UTF-8"));
        encodingCombo_->setItemText(1, tr("Latin-1"));
        encodingCombo_->setItemText(2, tr("ASCII"));
        encodingCombo_->setCurrentIndex(current);
        encodingCombo_->setToolTip(tr("Text character encoding"));
    }
    updateSendButtonState();
    updateStatusHint();
}

void GenericInputWidget::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

void GenericInputWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (event) {
        updateControlLayout(event->size().width());
    }
}

bool GenericInputWidget::eventFilter(QObject* watched, QEvent* event) {
    if (watched == inputEdit_ && event && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if ((keyEvent->modifiers() & Qt::ControlModifier) &&
            (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)) {
            if (!autoSendRunning_ && sendControlsEnabled_ && sendBtn_ && sendBtn_->isEnabled()) {
                onSendClicked();
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace ui::widgets
