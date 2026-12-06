// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/analyzer/FrameAnalyzerView.h"
#include "Config.h"
#include "infra/config/ISettingsService.h"
#include "common/SettingsKeys.h"
#include "common/ModbusDataHelper.h"
#include "modbus/base/ModbusProtocolChecks.h"
#include "modbus/parser/ModbusFrameParser.h"
#include "application/analyzer/FrameAnalyzerPresenter.h"
#include "analyzer/AnalyzerCommon.h"
#include "analyzer/AnalyzerExporter.h"
#include "widgets/FrameDecodedTableView.h"
#include "modbus/base/ModbusAddressMapping.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QPushButton>
#include <QTreeWidget>
#include <QHeaderView>
#include <QTabWidget>
#include <QMessageBox>
#include <QApplication>
#include <QEvent>
#include <QSignalBlocker>
#include <QFileDialog>
#include <QListWidget>
#include <QResizeEvent>
#include <QClipboard>
#include <QGuiApplication>
#include <QSplitter>

using namespace ::modbus::parser;
using namespace ::modbus::analyzer;

namespace ui::views::analyzer {

namespace modbus = ::modbus;
using ui::widgets::FrameDecodedTableView;

namespace {

// UI-layer input preprocessing: strips bracketed metadata ([RX]/[TX]/timestamps),
// 0x prefixes and non-hex characters; returns a contiguous lowercase/uppercase
// hex string suitable for QByteArray::fromHex(), or a Latin-1 ASCII frame text
// (":...\r\n") for Modbus ASCII frames. Kept here so the worker stays
// free of UI/input-format concerns.
QString normalizeHexInput(const QString& input)
{
    QString text = input;
    // Remove bracketed metadata segments such as "[12:39:35.668]" / "[RX]".
    text.remove(QRegularExpression(QStringLiteral("\\[[^\\]]*\\]")));

    // ASCII frame fast path: Modbus ASCII frames start with ':' and use
    // hex-encoded content with CRLF terminator. Must be preserved as Latin-1
    // text (not fromHex-decoded) for inspectAsciiAdu to work correctly.
    const QString trimmed = text.trimmed();
    if (trimmed.startsWith(':')) {
        const int crlfPos = trimmed.indexOf(QStringLiteral("\r\n"));
        QString hexBody;
        if (crlfPos > 0) {
            hexBody = trimmed.mid(1, crlfPos - 1);
        } else {
            hexBody = trimmed.mid(1);
        }
        hexBody.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
        if (hexBody.size() % 2 != 0) hexBody.chop(1);
        // Minimum valid frame: slaveId(1) + FC(1) + LRC(1) = 3 bytes = 6 hex chars
        if (hexBody.size() >= 6) {
            return QStringLiteral(":") + hexBody.toUpper() + QStringLiteral("\r\n");
        }
        // Insufficient hex chars — fall through to normal token parsing
    }

    const QStringList rawTokens = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QString normalized;
    normalized.reserve(rawTokens.size() * 2);

    for (QString token : rawTokens) {
        token = token.trimmed();
        if (token.isEmpty()) continue;

        const QString upper = token.toUpper();
        if (upper == QStringLiteral("RX") || upper == QStringLiteral("TX") ||
            upper == QStringLiteral("FAIL") || upper == QStringLiteral("RTT")) {
            continue;
        }

        // Skip obvious timestamp/date-like tokens.
        if (token.contains(':') || token.contains('.') || token.contains('-')) continue;

        if (token.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
            token = token.mid(2);
        }

        token.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
        if (token.size() < 2) continue;
        if (token.size() % 2 != 0) token.chop(1);

        if (!token.isEmpty()) {
            normalized.append(token);
        }
    }

    // Fallback for plain contiguous hex input.
    if (normalized.isEmpty()) {
        QString plain = input;
        plain.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
        if (plain.size() % 2 != 0) plain.chop(1);
        normalized = plain;
    }
    return normalized;
}

} // namespace

// --- FrameAnalyzerView Implementation ---

FrameAnalyzerView::FrameAnalyzerView(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent)
{
    settingsService_ = settingsService;

    // Background parse thread/worker pair and its teardown are owned by the
    // presenter (via core::common::ThreadGuard); this widget only renders
    // results and forwards parse requests.
    presenter_ = new ui::application::analyzer::FrameAnalyzerPresenter(this);
    connect(presenter_, &ui::application::analyzer::FrameAnalyzerPresenter::parseFinished,
            this, &FrameAnalyzerView::onParseFinished);

    setupUi();
    loadSettings();
}

FrameAnalyzerView::~FrameAnalyzerView()
{
    // Deterministic teardown: destroy the presenter (and with it the parse
    // worker + thread via ThreadGuard) while this widget is still a live
    // QObject, severing worker->widget delivery paths first. No UAF window
    // for an in-flight parse.
    delete presenter_;
    presenter_ = nullptr;
}

void FrameAnalyzerView::setupUi()
{
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    createInputGroup();
    createResultGroup();

    mainSplitter = new QSplitter(Qt::Vertical, this);
    mainSplitter->setChildrenCollapsible(false);
    mainSplitter->setHandleWidth(6);
    mainSplitter->addWidget(inputGroup);
    mainSplitter->addWidget(resultGroup);
    mainSplitter->setStretchFactor(0, 0);
    mainSplitter->setStretchFactor(1, 1);
    mainSplitter->setSizes({config::Ui::kFrameAnalyzerDefaultInputHeight,
                            config::Ui::kFrameAnalyzerDefaultResultsHeight});
    mainLayout->addWidget(mainSplitter, 1);
    retranslateUi();
}

void FrameAnalyzerView::createInputGroup()
{
    inputGroup = new QGroupBox(tr("Frame Input"), this);
    auto groupLayout = new QVBoxLayout(inputGroup);

    // Controls Row
    auto controlsLayout = new QHBoxLayout();

    protocolLabel = new QLabel(tr("Protocol:"), this);
    controlsLayout->addWidget(protocolLabel);
    protocolCombo = new QComboBox(this);
    protocolCombo->addItem(tr("Auto Detect"), QVariant::fromValue(ProtocolType::Unknown));
    protocolCombo->addItem(tr("Modbus TCP"), QVariant::fromValue(ProtocolType::Tcp));
    protocolCombo->addItem(tr("Modbus RTU"), QVariant::fromValue(ProtocolType::Rtu));
    protocolCombo->addItem(tr("Modbus ASCII"), QVariant::fromValue(ProtocolType::Ascii));
    protocolCombo->setMinimumContentsLength(8);
    protocolCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    controlsLayout->addWidget(protocolCombo);

    controlsLayout->addSpacing(6);
    startAddrLabel = new QLabel(tr("Start Addr:"), this);
    startAddrLabel->setToolTip(tr("Start Address (for Response)"));
    controlsLayout->addWidget(startAddrLabel);
    startAddrEdit = new QLineEdit(this);
    startAddrEdit->setFixedWidth(52);
    auto* hexValidator = new QRegularExpressionValidator(QRegularExpression("[0-9a-fA-FxXHh]*"), this);
    startAddrEdit->setValidator(hexValidator);
    controlsLayout->addWidget(startAddrEdit);

    controlsLayout->addStretch();
    auto* actionsContainer = new QWidget(this);
    auto* actionsLayout = new QHBoxLayout(actionsContainer);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(4);

    formatBtn = new QPushButton(tr("Format"), this);
    formatBtn->setToolTip(tr("Format Hex String (Ctrl+Shift+F)"));
    connect(formatBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onFormatClicked);
    formatBtn->setMinimumWidth(0);
    actionsLayout->addWidget(formatBtn);

    clearBtn = new QPushButton(tr("Clear"), this);
    clearBtn->setToolTip(tr("Clear Input and Results"));
    connect(clearBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onClearClicked);
    clearBtn->setMinimumWidth(0);
    actionsLayout->addWidget(clearBtn);

    parseBtn = new QPushButton(tr("Parse"), this);
    parseBtn->setToolTip(tr("Parse Input (Ctrl+Enter)"));
    connect(parseBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onParseClicked);
    parseBtn->setMinimumWidth(0);
    parseBtn->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    actionsLayout->addWidget(parseBtn);

    pasteAndParseBtn = new QPushButton(tr("Paste & Parse"), this);
    pasteAndParseBtn->setToolTip(tr("Paste Clipboard and Parse (Ctrl+Shift+V)"));
    connect(pasteAndParseBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onPasteAndParseClicked);
    pasteAndParseBtn->setMinimumWidth(0);
    pasteAndParseBtn->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    pasteAndParseBtn->setDefault(true);
    actionsLayout->addWidget(pasteAndParseBtn);

    controlsLayout->addWidget(actionsContainer, 0, Qt::AlignRight);
    groupLayout->addLayout(controlsLayout);

    // Input Editor
    inputEditor = new QPlainTextEdit(this);
    inputEditor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    inputEditor->setPlaceholderText(tr("Enter Hex string (e.g., 01 03 00 00 00 01 84 0A)"));
    inputEditor->setMinimumHeight(64);
    inputEditor->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    groupLayout->addWidget(inputEditor);

    connect(startAddrEdit, &QLineEdit::textChanged, this, [this]() { saveSettings(); });
    inputGroup->setMinimumHeight(0);
}

void FrameAnalyzerView::createResultGroup()
{
    resultGroup = new QGroupBox(tr("Analysis Result"), this);
    auto groupLayout = new QVBoxLayout(resultGroup);

    auto resultToolbarLayout = new QHBoxLayout();
    resultToolbarLayout->setContentsMargins(0, 0, 0, 0);
    resultToolbarLayout->setSpacing(6);

    auto* statusContainer = new QWidget(this);
    auto* statusAreaLayout = new QVBoxLayout(statusContainer);
    statusAreaLayout->setContentsMargins(0, 0, 0, 0);
    statusAreaLayout->setSpacing(2);

    auto* statusLineLayout = new QHBoxLayout();
    statusLineLayout->setContentsMargins(0, 0, 0, 0);
    statusLineLayout->setSpacing(4);

    statusTitleLabel = new QLabel(tr("Status:"), this);
    statusTitleLabel->setStyleSheet(QStringLiteral("color: gray;"));
    statusLineLayout->addWidget(statusTitleLabel);

    statusLabel = new QLabel(tr("Ready"), this);
    statusLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: gray;"));
    statusLineLayout->addWidget(statusLabel);
    statusLineLayout->addStretch();

    statusAreaLayout->addLayout(statusLineLayout);

    linkageTipLabel = new QLabel(this);
    linkageTipLabel->setStyleSheet(QStringLiteral("color: #10B981; font-size: 11px; font-weight: normal;"));
    linkageTipLabel->setText(tr("Tip: \"Pause\" to edit description"));
    linkageTipLabel->setVisible(false);
    statusAreaLayout->addWidget(linkageTipLabel);

    resultToolbarLayout->addWidget(statusContainer);

    // Live Indicators (Left Aligned as per Original UI)
    auto* liveContainer = new QWidget(this);
    auto* liveLayout = new QHBoxLayout(liveContainer);
    liveLayout->setContentsMargins(0, 0, 0, 0);
    liveLayout->setSpacing(4);

    liveLabel = new QLabel(this);
    liveLabel->setStyleSheet(QStringLiteral("color: #10B981; font-weight: bold; padding: 2px 6px; border: 1px solid #10B981; border-radius: 4px;"));
    liveLabel->setVisible(false);
    liveLayout->addWidget(liveLabel);

    linkagePauseBtn = new QPushButton(tr("Pause Refresh"), this);
    linkagePauseBtn->setMinimumHeight(28);
    linkagePauseBtn->setVisible(false);
    connect(linkagePauseBtn, &QPushButton::clicked, this, [this]() {
        emit linkagePauseToggled(!isLivePaused);
    });
    liveLayout->addWidget(linkagePauseBtn);

    linkageStopBtn = new QPushButton(tr("Stop Link"), this);
    linkageStopBtn->setStyleSheet(QStringLiteral("color: #EF4444; border: 1px solid #EF4444; background-color: transparent; font-weight: bold; padding: 0 10px; border-radius: 4px;"));
    linkageStopBtn->setMinimumHeight(28);
    linkageStopBtn->setVisible(false);
    connect(linkageStopBtn, &QPushButton::clicked, this, [this]() {
        emit linkageStopRequested();
    });
    liveLayout->addWidget(linkageStopBtn);

    resultToolbarLayout->addWidget(liveContainer);
    resultToolbarLayout->addStretch();

    displayModeLabel = new QLabel(tr("Decode:"), this);
    displayModeLabel->setToolTip(tr("Decode Mode"));
    displayModeCombo = new QComboBox(this);
    displayModeCombo->addItem(tr("UInt16"), static_cast<int>(RegisterDataType::UInt16));
    displayModeCombo->addItem(tr("Int16"), static_cast<int>(RegisterDataType::Int16));
    displayModeCombo->addItem(tr("Float32"), static_cast<int>(RegisterDataType::Float32));
    displayModeCombo->addItem(tr("Int32"), static_cast<int>(RegisterDataType::Int32));
    displayModeCombo->addItem(tr("UInt32"), static_cast<int>(RegisterDataType::UInt32));
    displayModeCombo->addItem(tr("Float64"), static_cast<int>(RegisterDataType::Float64));
    displayModeCombo->setCurrentIndex(0);
    displayModeCombo->setMinimumContentsLength(6);
    displayModeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    connect(displayModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() {
        globalDataType = static_cast<RegisterDataType>(displayModeCombo->currentData().toInt());
        displayMode = (globalDataType == RegisterDataType::Int16) ? NumberDisplayMode::Signed : NumberDisplayMode::Unsigned;
        if (currentResult.isValid) {
            renderResult(currentResult);
        } else if (!isLiveMode && !inputEditor->toPlainText().trimmed().isEmpty()) {
            onParseClicked();
        }
    });

    registerOrderLabel = new QLabel(tr("Order:"), this);
    registerOrderLabel->setToolTip(tr("Byte Order"));
    registerOrderCombo = new QComboBox(this);
    registerOrderCombo->addItem(tr("ABCD"), static_cast<int>(modbus::base::RegisterOrder::ABCD));
    registerOrderCombo->addItem("BADC", static_cast<int>(modbus::base::RegisterOrder::BADC));
    registerOrderCombo->addItem("CDAB", static_cast<int>(modbus::base::RegisterOrder::CDAB));
    registerOrderCombo->addItem("DCBA", static_cast<int>(modbus::base::RegisterOrder::DCBA));
    registerOrderCombo->setMinimumWidth(60);
    connect(registerOrderCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        registerOrder = static_cast<modbus::base::RegisterOrder>(registerOrderCombo->itemData(index).toInt());
        if (currentResult.isValid) {
            renderResult(currentResult);
        } else if (!isLiveMode && !inputEditor->toPlainText().trimmed().isEmpty()) {
            onParseClicked();
        }
    });

    resultToolbarLayout->addWidget(displayModeLabel);
    resultToolbarLayout->addWidget(displayModeCombo);

    resetTypesBtn = new QPushButton(tr("Reset"), this);
    resetTypesBtn->setMinimumHeight(28);
    resetTypesBtn->setEnabled(false);
    resetTypesBtn->setToolTip(tr("Reset all custom register types to Default"));
    connect(resetTypesBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onResetTypesClicked);
    resultToolbarLayout->addWidget(resetTypesBtn);

    resultToolbarLayout->addSpacing(6);
    resultToolbarLayout->addWidget(registerOrderLabel);
    resultToolbarLayout->addWidget(registerOrderCombo);
    resultToolbarLayout->addSpacing(6);

    importJsonBtn = new QPushButton(tr("Import"), this);
    importJsonBtn->setToolTip(tr("Import Register Config (JSON)"));
    connect(importJsonBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onImportJsonClicked);
    exportJsonBtn = new QPushButton(tr("Export"), this);
    exportJsonBtn->setToolTip(tr("Export Register Config (JSON)"));
    connect(exportJsonBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onExportJsonClicked);
    exportCsvBtn = new QPushButton(tr("CSV"), this);
    exportCsvBtn->setToolTip(tr("Export Decoded Data to CSV"));
    connect(exportCsvBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onExportCsvClicked);

    const QList<QPushButton*> actionButtons = { importJsonBtn, exportJsonBtn, exportCsvBtn };
    for (auto* button : actionButtons) {
        button->setMinimumWidth(0);
        button->setMinimumHeight(28);
        resultToolbarLayout->addWidget(button);
    }

    toggleHistoryBtn = new QPushButton(this);
    toggleHistoryBtn->setMinimumWidth(0);
    toggleHistoryBtn->setMinimumHeight(28);
    connect(toggleHistoryBtn, &QPushButton::clicked, this, [this]() {
        setHistoryCollapsed(!historyCollapsed);
        saveSettings();
    });
    updateHistoryToggleText();
    resultToolbarLayout->addWidget(toggleHistoryBtn);

    groupLayout->addLayout(resultToolbarLayout);

    resultTabs = new QTabWidget(this);
    structureTab = new QWidget(this);
    auto structureLayout = new QVBoxLayout(structureTab);
    structureLayout->setContentsMargins(0, 0, 0, 0);
    overviewTree = new QTreeWidget(structureTab);
    overviewTree->setHeaderLabels({tr("Field"), tr("Value"), tr("Description")});
    overviewTree->setColumnWidth(0, 200);
    overviewTree->setColumnWidth(1, 150);
    structureLayout->addWidget(overviewTree);
    resultTabs->addTab(structureTab, tr("Structure"));

    dataTable = new FrameDecodedTableView(this);
    connect(dataTable, &FrameDecodedTableView::selectionOrCustomTypeStateChanged,
            this, [this](int count, bool hasCustom) {
        updateResetButtonState(count, hasCustom);
    });
    connect(dataTable, &FrameDecodedTableView::metadataChanged, this, [this]() {
        emit metadataSnapshotChanged(dataTable->metadataMap());
    });
    resultTabs->addTab(dataTable, tr("Decoded Data"));

    contentSplitter = new QSplitter(Qt::Horizontal, this);
    contentSplitter->addWidget(resultTabs);

    historyGroup = new QGroupBox(tr("History"), this);
    auto historyLayout = new QVBoxLayout(historyGroup);
    historyList = new QListWidget(this);
    historyLayout->addWidget(historyList);
    clearHistoryBtn = new QPushButton(tr("Clear History"), this);
    connect(clearHistoryBtn, &QPushButton::clicked, this, &FrameAnalyzerView::onClearHistoryClicked);
    historyLayout->addWidget(clearHistoryBtn);
    connect(historyList, &QListWidget::currentRowChanged, this, &FrameAnalyzerView::onHistorySelectionChanged);

    contentSplitter->addWidget(historyGroup);
    contentSplitter->setStretchFactor(0, 1);
    contentSplitter->setStretchFactor(1, 0);
    contentSplitter->setSizes({800, config::Ui::kFrameAnalyzerDefaultHistoryWidth});
    groupLayout->addWidget(contentSplitter);

    updateAdaptiveLayout();
}


void FrameAnalyzerView::setHistoryCollapsed(bool collapsed)
{
    if (!historyGroup || !contentSplitter) return;

    historyCollapsed = collapsed;
    if (collapsed) {
        const QList<int> sizes = contentSplitter->sizes();
        if (sizes.size() > 1 && sizes.at(1) > 0) {
            lastHistoryPanelWidth = sizes.at(1);
        }
        historyGroup->hide();
    } else {
        historyGroup->show();
        QList<int> currentSizes = contentSplitter->sizes();
        int totalWidth = currentSizes.at(0) + currentSizes.at(1);

        // Fallback for first-time render where currentSizes might be {0, 0}
        if (totalWidth <= 0) {
            totalWidth = width();
        }
        if (totalWidth <= 200) {
            totalWidth = config::Ui::kFrameAnalyzerAdaptiveHistoryCollapseWidth; // Ensure a sane default if parent width is also unavailable
        }

        int hWidth = qMax(config::Ui::kFrameAnalyzerMinHistoryWidth, lastHistoryPanelWidth);
        contentSplitter->setSizes({qMax(0, totalWidth - hWidth), hWidth});
    }
    updateHistoryToggleText();
}

void FrameAnalyzerView::updateHistoryToggleText()
{
    if (!toggleHistoryBtn) return;
    toggleHistoryBtn->setText(historyCollapsed ? tr("History") : tr("History ◂"));
    toggleHistoryBtn->setToolTip(historyCollapsed ? tr("Show History") : tr("Hide History"));
}

void FrameAnalyzerView::refreshHistoryList()
{
    if (!historyList) return;
    const QSignalBlocker blocker(historyList);
    historyList->clear();
    for (const modbus::parser::ParseResult& res : historyResults) {
        historyList->addItem(historyItemText(res));
    }
}

QString FrameAnalyzerView::historyItemText(const modbus::parser::ParseResult& result) const
{
    const QString status = result.isValid ? tr("OK") : tr("ERR");
    const QString type =
        result.protocol == ProtocolType::Tcp ? QStringLiteral("TCP") :
        result.protocol == ProtocolType::Rtu ? QStringLiteral("RTU") :
        result.protocol == ProtocolType::Ascii ? QStringLiteral("ASCII") :
        QStringLiteral("Unknown");
    return QString("[%1] %2 %3 - %4")
        .arg(tr("Local time %1").arg(result.timestamp.toLocalTime().toString("HH:mm:ss")))
        .arg(type)
        .arg(status)
        .arg(QString::fromLatin1(result.rawFrame.toHex().toUpper().left(16)) + "...");
}

void FrameAnalyzerView::addToHistory(const modbus::parser::ParseResult& result)
{
    historyResults.prepend(result);
    while (historyResults.size() > config::Ui::kFrameAnalyzerMaxHistoryItems) {
        historyResults.removeLast();
    }
    refreshHistoryList();
}

void FrameAnalyzerView::onFormatClicked()
{
    const QString rawText = inputEditor->toPlainText();
    const QString rawTrimmed = rawText.trimmed();
    const bool isAsciiProtocol = protocolCombo &&
        protocolCombo->currentData().value<ProtocolType>() == ProtocolType::Ascii;

    if (rawTrimmed.startsWith(QLatin1Char(':'))) {
        const QString normalizedAscii = normalizeHexInput(rawText);
        if (normalizedAscii.startsWith(QLatin1Char(':'))) {
            inputEditor->setPlainText(normalizedAscii);
        } else {
            QString hexBody = rawTrimmed.mid(1);
            hexBody.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
            inputEditor->setPlainText(QStringLiteral(":") + hexBody.toUpper());
        }
        return;
    }

    const QString text = normalizeHexInput(rawText);
    if (isAsciiProtocol && text.isEmpty() && !rawTrimmed.isEmpty()) {
        return;
    }

    QString formatted;
    for (int i = 0; i < text.length(); i += 2) {
        formatted.append(text.mid(i, 2));
        if (i + 2 < text.length()) formatted.append(QLatin1Char(' '));
    }

    inputEditor->setPlainText(formatted.toUpper());
}

void FrameAnalyzerView::onPasteAndParseClicked()
{
    auto* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return;

    const QString text = clipboard->text().trimmed();
    if (text.isEmpty()) {
        setStatusText(tr("Clipboard is empty"), QStringLiteral("color: red;"));
        return;
    }

    inputEditor->setPlainText(text);
    onParseClicked();
}

void FrameAnalyzerView::loadAndParseHex(const QString& hex)
{
    exitLiveMode();
    // A builder frame is self-contained. A previous manual protocol selection
    // or invalid response address must not prevent the cross-tool round trip.
    if (protocolCombo) protocolCombo->setCurrentIndex(0);
    if (startAddrEdit) startAddrEdit->setText(QStringLiteral("0"));
    if (inputEditor) {
        inputEditor->setPlainText(hex);
    }
    onParseClicked();
}

void FrameAnalyzerView::onClearClicked()
{
    const bool wasLive = isLiveMode;
    ++latestParseRequestId;
    parseInProgress = false;
    if (parseBtn) parseBtn->setEnabled(true);
    if (pasteAndParseBtn) pasteAndParseBtn->setEnabled(true);
    currentResult = ::modbus::parser::ParseResult{};
    lastLiveResult = ::modbus::parser::ParseResult{};
    inputEditor->clear();
    clearResult();
    if (wasLive) {
        emit linkageStopRequested();
    }
}

void FrameAnalyzerView::onParseClicked()
{
    clearResult();
    const QString rawInput = inputEditor->toPlainText();
    const QString hexStr = normalizeHexInput(rawInput);

    if (hexStr.isEmpty()) {
        setStatusText(tr("Error: Empty input"), QStringLiteral("color: red;"));
        return;
    }

    ProtocolType type = protocolCombo->currentData().value<ProtocolType>();
    bool addrOk = false;
    int addrVal = ui::common::data_helper::parseSmartInt(startAddrEdit->text(), &addrOk);
    if (!addrOk || addrVal < 0 || addrVal > 65535) {
        setStatusText(tr("Invalid Address (0-65535): %1").arg(startAddrEdit->text()), QStringLiteral("color: red;"));
        return;
    }

    ++latestParseRequestId;
    parseInProgress = true;
    setStatusText(tr("Parsing..."), QStringLiteral("color: gray;"));
    if (parseBtn) parseBtn->setEnabled(false);
    if (pasteAndParseBtn) pasteAndParseBtn->setEnabled(false);

    // Pass the pre-normalized hex string so the worker does not need to
    // repeat input-format cleanup (see FrameParseWorker contract). The
    // presenter marshals the request onto the worker thread.
    presenter_->enqueueParse(hexStr, type, static_cast<uint16_t>(addrVal), modbus::base::RegisterOrder::ABCD, latestParseRequestId);
}

void FrameAnalyzerView::onParseFinished(const ParseResult& result, quint64 requestId)
{
    if (requestId != latestParseRequestId) return;

    parseInProgress = false;
    if (parseBtn) parseBtn->setEnabled(true);
    if (pasteAndParseBtn) pasteAndParseBtn->setEnabled(true);

    currentResult = result;
    renderResult(result);
    if (result.isValid) {
        addToHistory(result);
    } else {
        setStatusText(result.error.isEmpty() ? tr("Parse Failed") : result.error, QStringLiteral("color: red;"));
    }
}

void FrameAnalyzerView::onHistorySelectionChanged(int row)
{
    if (row < 0 || row >= historyResults.size()) return;
    currentResult = historyResults.at(row);
    renderResult(currentResult);
}

void FrameAnalyzerView::onClearHistoryClicked()
{
    historyResults.clear();
    historyList->clear();
}

void FrameAnalyzerView::onExportJsonClicked()
{
    const QString filePath = QFileDialog::getSaveFileName(this, tr("Export Config"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    QString error;
    const auto meta = dataTable ? dataTable->metadataMap() : QMap<uint16_t, DataMetadata>{};
    bool ok = exporter::saveMetadataJson(filePath,
                                         startAddrEdit->text(),
                                         registerDataTypeToString(globalDataType),
                                         meta,
                                         &error);
    if (!ok) {
        QMessageBox::warning(this, tr("Export Failed"), error);
    }
}

void FrameAnalyzerView::onImportJsonClicked()
{
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Import Config"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    ImportResult result = exporter::loadMetadataJson(filePath);
    if (!result.success) {
        QMessageBox::warning(this, tr("Import Failed"), result.error);
        return;
    }

    if (startAddrEdit) startAddrEdit->setText(result.startAddress);
    if (displayModeCombo) {
        auto importedType = stringToRegisterDataType(result.displayMode);
        if (importedType.has_value()) {
            int idx = displayModeCombo->findData(static_cast<int>(*importedType));
            if (idx >= 0) displayModeCombo->setCurrentIndex(idx);
        } else if (result.displayMode == QStringLiteral("signed")) {
            int idx = displayModeCombo->findData(static_cast<int>(RegisterDataType::Int16));
            if (idx >= 0) displayModeCombo->setCurrentIndex(idx);
        } else {
            int idx = displayModeCombo->findData(static_cast<int>(RegisterDataType::UInt16));
            if (idx >= 0) displayModeCombo->setCurrentIndex(idx);
        }
    }

    if (dataTable) {
        dataTable->setMetadataMap(result.metadata);
        emit metadataSnapshotChanged(result.metadata);
    }
    updateResetButtonState();
    if (!inputEditor->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    } else {
        clearResult();
    }
}

void FrameAnalyzerView::onExportCsvClicked()
{
    if (dataTable) {
        dataTable->exportCsv();
    }
}

void FrameAnalyzerView::updateResetButtonState(int selectedCount, bool hasCustom)
{
    if (!resetTypesBtn) return;

    if (selectedCount > 0) {
        resetTypesBtn->setText(tr("Reset (%1)").arg(selectedCount));
        resetTypesBtn->setToolTip(tr("Reset selected %1 register type(s) to Default (Delete)").arg(selectedCount));
        resetTypesBtn->setEnabled(true);
    } else {
        resetTypesBtn->setText(tr("Reset"));
        resetTypesBtn->setToolTip(tr("Reset all custom register types to Default"));
        resetTypesBtn->setEnabled(hasCustom);
    }
}

void FrameAnalyzerView::updateResetButtonState()
{
    if (!dataTable) {
        updateResetButtonState(0, false);
        return;
    }
    updateResetButtonState(dataTable->selectedRowCount(), dataTable->hasCustomTypes());
}

void FrameAnalyzerView::onResetTypesClicked()
{
    if (!dataTable) return;
    if (dataTable->selectedRowCount() > 0) {
        dataTable->resetSelectedToDefault();
    } else {
        dataTable->resetAllToDefault();
    }
}

void FrameAnalyzerView::setStatusText(const QString& text, const QString& styleSheet)
{
    if (!statusLabel) return;

    statusLabel->setToolTip(text);

    QString displayText = text;
    constexpr int kMaxStatusLength = 40;
    if (displayText.length() > kMaxStatusLength) {
        int newlineIdx = displayText.indexOf(QLatin1Char('\n'));
        if (newlineIdx > 0 && newlineIdx < kMaxStatusLength) {
            displayText = displayText.left(newlineIdx).trimmed();
        }
        if (displayText.length() > kMaxStatusLength) {
            displayText = displayText.left(kMaxStatusLength - 3) + QStringLiteral("...");
        }
    }
    statusLabel->setText(displayText);
    if (!styleSheet.isEmpty()) {
        statusLabel->setStyleSheet(styleSheet);
    }
}

namespace {

QString formatByteHex(const QByteArray& data) {
    return data.isEmpty() ? QStringLiteral("(empty)") : QString::fromLatin1(data.toHex(' ').toUpper());
}

QString joinUniqueDescriptions(std::initializer_list<QString> parts) {
    QStringList uniqueParts;
    for (const QString& part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty() && !uniqueParts.contains(trimmed)) {
            uniqueParts << trimmed;
        }
    }
    return uniqueParts.join(QStringLiteral(" | "));
}

QTreeWidgetItem* appendTreeField(QTreeWidgetItem* parent, const QString& field,
                                 const QString& value, const QString& desc = QString()) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, field);
    item->setText(1, value);
    item->setText(2, desc);
    return item;
}

} // namespace

void FrameAnalyzerView::renderTransportHeaderNodes(QTreeWidgetItem* root,
                                                   const ParseResult& result,
                                                   const modbus::base::AsciiAduFields& asciiFields)
{
    if (result.protocol == ProtocolType::Tcp) {
        auto* mbap = appendTreeField(root, tr("MBAP Header"), formatByteHex(result.rawFrame.left(7)),
                                     tr("Transaction + Protocol + Length + Unit ID"));
        appendTreeField(mbap, tr("Transaction ID"),
                        QString("%1 (%2)").arg(result.transactionId).arg(formatByteHex(result.rawFrame.mid(0, 2))),
                        tr("Request/response correlation ID"));
        appendTreeField(mbap, tr("Protocol ID"),
                        QString("%1 (%2)").arg(result.protocolId).arg(formatByteHex(result.rawFrame.mid(2, 2))),
                        tr("Modbus TCP protocol identifier"));
        appendTreeField(mbap, tr("Length"),
                        QString("%1 (%2)").arg(result.length).arg(formatByteHex(result.rawFrame.mid(4, 2))),
                        tr("Remaining bytes after this field"));
        appendTreeField(mbap, tr("Unit ID"),
                        QString("%1 (%2)").arg(result.slaveId).arg(formatByteHex(result.rawFrame.mid(6, 1))),
                        tr("Target slave / unit address"));
    } else if (result.protocol == ProtocolType::Ascii) {
        appendTreeField(root, tr("Slave ID"),
                        QString("%1 (%2)").arg(result.slaveId).arg(formatByteHex(asciiFields.binaryAdu.mid(0, 1))),
                        tr("Target slave address"));
        appendTreeField(root, tr("ASCII Start"), formatByteHex(result.rawFrame.left(1)),
                        tr("Start delimiter ':'"));
        appendTreeField(root, tr("ASCII Payload"),
                        QString::fromLatin1(result.rawFrame.mid(1, qMax(0, result.rawFrame.size() - 3))),
                        tr("ASCII hex payload before CRLF"));
    } else {
        appendTreeField(root, tr("Slave ID"),
                        QString("%1 (%2)").arg(result.slaveId).arg(formatByteHex(result.rawFrame.mid(0, 1))),
                        tr("Target slave address"));
    }
}

void FrameAnalyzerView::renderPduAndTrailerNodes(QTreeWidgetItem* root,
                                                 const ParseResult& result,
                                                 const QString& typeText,
                                                 const modbus::base::AsciiAduFields& asciiFields,
                                                 bool hasAsciiFields)
{
    const bool isTcp = result.protocol == ProtocolType::Tcp;
    const QByteArray pduBytes =
        isTcp ? result.rawFrame.mid(7, qMax(0, result.rawFrame.size() - 7)) :
        result.protocol == ProtocolType::Ascii && hasAsciiFields
            ? asciiFields.binaryAdu.mid(1, qMax(0, asciiFields.binaryAdu.size() - 2))
            : result.rawFrame.mid(1, qMax(0, result.rawFrame.size() - 3));
    const QByteArray payloadBytes = pduBytes.size() > 1 ? pduBytes.mid(1) : QByteArray();
    const QByteArray functionCodeBytes =
        isTcp ? result.rawFrame.mid(7, 1) :
        result.protocol == ProtocolType::Ascii && hasAsciiFields ? asciiFields.binaryAdu.mid(1, 1) : result.rawFrame.mid(1, 1);

    auto* pdu = appendTreeField(root, tr("PDU"), formatByteHex(pduBytes), tr("Function code + payload"));
    const QString fcHex = QStringLiteral("0x%1").arg(static_cast<int>(result.functionCode), 2, 16, QChar('0')).toUpper();
    appendTreeField(pdu, tr("Function Code"), QString("%1 (%2)").arg(fcHex).arg(formatByteHex(functionCodeBytes)),
                    joinUniqueDescriptions({typeText, result.isException ? tr("Exception response") : tr("Normal response")}));
    appendTreeField(pdu, tr("Payload"), formatByteHex(payloadBytes),
                    result.isException ? tr("Exception detail payload") : tr("Application data payload"));
    if (result.isException) {
        appendTreeField(pdu, tr("Exception Code"),
                        QStringLiteral("0x%1").arg(static_cast<int>(result.exceptionCode), 2, 16, QChar('0')).toUpper(),
                        joinUniqueDescriptions({result.error, tr("Exception detail payload")}));
    }
    if (result.protocol == ProtocolType::Rtu) {
        QString crcDesc = result.checksumValid ? tr("CRC valid") : tr("CRC invalid");
        if (!result.checksumValid) {
            crcDesc = joinUniqueDescriptions({crcDesc, tr("Expected 0x%1").arg(QString::number(result.calculatedChecksum, 16).toUpper())});
        }
        appendTreeField(root, tr("CRC16"),
                        QString("%1 (%2)").arg(QStringLiteral("0x%1").arg(result.checksum, 4, 16, QChar('0')).toUpper())
                                          .arg(formatByteHex(result.rawFrame.right(2))), crcDesc);
    } else if (result.protocol == ProtocolType::Ascii) {
        appendTreeField(root, tr("LRC"),
                        QString("%1 (%2)").arg(QStringLiteral("0x%1").arg(result.checksum, 2, 16, QChar('0')).toUpper())
                                          .arg(hasAsciiFields ? formatByteHex(asciiFields.binaryAdu.right(1)) : QStringLiteral("(n/a)")),
                        result.checksumValid ? tr("LRC valid") : tr("LRC invalid"));
        appendTreeField(root, tr("CRLF"), formatByteHex(result.rawFrame.right(2)), tr("ASCII frame terminator"));
    }
}

void FrameAnalyzerView::renderOverviewTree(const ParseResult& result,
                                           const QString& protocolText,
                                           const QString& typeText)
{
    if (!overviewTree) return;
    overviewTree->clear();
    if (isLiveMode) {
        auto* root = new QTreeWidgetItem(overviewTree);
        root->setText(0, tr("Structure"));
        root->setText(1, tr("(Unavailable in Live Mode)"));
        root->setText(2, tr("Logical parsing is disabled for high-frequency linkage"));
        root->setExpanded(true);
        return;
    }

    modbus::base::AsciiAduFields asciiFields;
    const bool hasAsciiFields =
        result.protocol == ProtocolType::Ascii
        && modbus::base::inspectAsciiAdu(result.rawFrame, &asciiFields) == result.rawFrame.size();

    auto* root = new QTreeWidgetItem(overviewTree);
    root->setText(0, tr("Frame"));
    root->setText(1, tr("%1 bytes").arg(result.rawFrame.size()));
    root->setText(2, joinUniqueDescriptions({protocolText, typeText}));

    appendTreeField(root, tr("Frame Bytes"), formatByteHex(result.rawFrame), tr("Complete raw frame"));
    renderTransportHeaderNodes(root, result, asciiFields);
    renderPduAndTrailerNodes(root, result, typeText, asciiFields, hasAsciiFields);
    overviewTree->expandAll();
}

void FrameAnalyzerView::renderResult(const ParseResult& result)
{
    if (overviewTree) overviewTree->clear();
    if (dataTable) dataTable->clearTable();

    if (!result.isValid) {
        updateResetButtonState();
        if (!isLiveMode) {
            setStatusText(tr("Parse Failed: %1").arg(result.error), QStringLiteral("color: red; font-weight: bold;"));
        }
        return;
    }

    const QString protocolText =
        result.protocol == ProtocolType::Tcp ? tr("TCP") :
        result.protocol == ProtocolType::Rtu ? tr("RTU") :
        result.protocol == ProtocolType::Ascii ? tr("ASCII") : tr("Unknown");
    const QString typeText =
        result.type == FrameType::Request ? tr("Request") :
        result.type == FrameType::Response ? tr("Response") :
        result.type == FrameType::Exception ? tr("Exception") : tr("Unknown");

    renderOverviewTree(result, protocolText, typeText);

    if (dataTable) {
        dataTable->renderData(result, globalDataType, registerOrder, addressBase_);
    }

    updateResetButtonState();
    if (!isLiveMode) {
        QString statusText = tr("Success (%1)").arg(protocolText);
        if (result.isForced) {
            statusText += QStringLiteral(" [") + tr("Forced Parsing") + QStringLiteral("]");
        }
        if (!result.warnings.isEmpty()) {
            statusText += QStringLiteral(" (") + tr("Warnings") + QStringLiteral(")");
        }
        setStatusText(statusText, result.warnings.isEmpty() ?
            QStringLiteral("color: #10B981; font-weight: bold;") :
            QStringLiteral("color: #F59E0B; font-weight: bold;"));
    }
}

void FrameAnalyzerView::clearResult()
{
    setStatusText(tr("Ready"), QStringLiteral("color: gray;"));

    const bool wasLive = isLiveMode;
    isLiveMode = false;
    isLivePaused = false;

    liveLabel->setVisible(false);
    linkageStopBtn->setVisible(false);
    if (linkageTipLabel) linkageTipLabel->setVisible(false);
    if (linkagePauseBtn) {
        linkagePauseBtn->setVisible(false);
        linkagePauseBtn->setText(tr("Pause Refresh"));
        linkagePauseBtn->setStyleSheet(QString());
    }

    if (registerOrderCombo) registerOrderCombo->setEnabled(true);

    if (wasLive && lastLiveResult.isValid) {
        currentResult = lastLiveResult;
        renderResult(lastLiveResult);
    } else {
        if (dataTable) dataTable->clearTable();
        if (overviewTree) overviewTree->clear();
    }
    if (resultTabs) resultTabs->setTabText(0, tr("Structure"));
    updateResetButtonState();
}

QMap<uint16_t, ::modbus::analyzer::DataMetadata> FrameAnalyzerView::metadataSnapshot() const
{
    return dataTable ? dataTable->metadataMap() : QMap<uint16_t, ::modbus::analyzer::DataMetadata>{};
}

void FrameAnalyzerView::processLivePdu(const modbus::base::Pdu& pdu, modbus::parser::ProtocolType protocol, uint16_t addr)
{
    isLiveMode = true;
    if (resultTabs) resultTabs->setTabText(0, tr("Structure (Unavailable in Live Mode)"));
    if (parseInProgress) return;

    ParseResult result;
    result.isValid = true;
    result.protocol = protocol;
    result.timestamp = QDateTime::currentDateTimeUtc();
    result.functionCode = pdu.functionCode();
    result.isException = pdu.isException();
    const QByteArray rawPdu = pdu.toByteArray();
    result.type = result.isException ? FrameType::Exception : FrameType::Response;

    modbus::parser::parsePdu(result, rawPdu, addr, 0);

    QString protocolStr =
        protocol == ProtocolType::Tcp ? QStringLiteral("TCP") :
        protocol == ProtocolType::Rtu ? QStringLiteral("RTU") :
        protocol == ProtocolType::Ascii ? QStringLiteral("ASCII") :
        QStringLiteral("Unknown");
    if (liveLabel) {
        liveLabel->setText(tr("LIVE: %1").arg(protocolStr));
        liveLabel->setVisible(true);
    }
    if (statusLabel) {
        setStatusText(tr("Live Data Received at %1").arg(result.timestamp.toLocalTime().toString("HH:mm:ss.zzz")),
                      QStringLiteral("color: #10B981; font-weight: bold;"));
    }
    if (linkageTipLabel) linkageTipLabel->setVisible(true);
    if (linkagePauseBtn) linkagePauseBtn->setVisible(true);
    if (linkageStopBtn) linkageStopBtn->setVisible(true);

    if (registerOrderCombo) registerOrderCombo->setEnabled(false); // Linkage mode byte order is governed by session layer

    lastLiveResult = result;
    if (!isLivePaused) {
        const bool hasDecodablePayload = !result.dataItems.isEmpty() &&
            (!result.dataItems[0].rawBytes.isEmpty() || result.dataItems[0].value.isValid());
        if (hasDecodablePayload) {
            renderResult(result);
        } else {
            const QString typeText =
                result.type == FrameType::Request ? tr("Request") :
                result.type == FrameType::Response ? tr("Response") :
                result.type == FrameType::Exception ? tr("Exception") : tr("Unknown");
            renderOverviewTree(result, protocolStr, typeText);
        }
    }
}

void FrameAnalyzerView::exitLiveMode()
{
    clearResult();
}

void FrameAnalyzerView::updateAddressBase(::modbus::address::AddressBase base)
{
    if (addressBase_ == base) {
        return;
    }
    addressBase_ = base;
    const ParseResult& activeResult = (isLiveMode && lastLiveResult.isValid) ? lastLiveResult : currentResult;
    if (activeResult.isValid) {
        renderResult(activeResult);
    }
}

void FrameAnalyzerView::setLivePaused(bool paused)
{
    isLivePaused = paused;
    if (linkagePauseBtn) {
        linkagePauseBtn->setText(paused ? tr("Resume Refresh") : tr("Pause Refresh"));
        if (paused) {
            linkagePauseBtn->setStyleSheet("background-color: #F59E0B; color: white; border: 1px solid #D97706; font-weight: bold; border-radius: 4px;");
        } else {
            linkagePauseBtn->setStyleSheet(QString());
        }
    }
}

void FrameAnalyzerView::loadSettings()
{
    if (!settingsService_) return;

    {
        QSignalBlocker blocker(startAddrEdit);
        const QString startAddr = settingsService_->value(core::common::settings_keys::kFrameAnalyzerStartAddr).toString();
        if (!startAddr.isEmpty()) {
            startAddrEdit->setText(startAddr);
        } else {
            startAddrEdit->setText(QString::number(config::Modbus::kDefaultStandardStartAddress));
        }
    }

    const int mode = settingsService_->value(core::common::settings_keys::kFrameAnalyzerDecodeMode).toInt();
    if (displayModeCombo && mode >= 0 && mode < displayModeCombo->count()) {
        QSignalBlocker blocker(displayModeCombo);
        displayModeCombo->setCurrentIndex(mode);
        globalDataType = static_cast<RegisterDataType>(displayModeCombo->currentData().toInt());
        displayMode = (globalDataType == RegisterDataType::Int16) ? NumberDisplayMode::Signed : NumberDisplayMode::Unsigned;
    }

    if (settingsService_->contains(core::common::settings_keys::kModbusAddressBase)) {
        const QVariant val = settingsService_->value(core::common::settings_keys::kModbusAddressBase);
        if (val.isValid()) {
            addressBase_ = static_cast<::modbus::address::AddressBase>(val.toInt());
        }
    }

    if (settingsService_->contains(core::common::settings_keys::kFrameAnalyzerHistoryCollapsed)) {
        const bool collapsed = settingsService_->value(core::common::settings_keys::kFrameAnalyzerHistoryCollapsed).toBool();
        if (collapsed != historyCollapsed) {
            setHistoryCollapsed(collapsed);
        }
    }
}

void FrameAnalyzerView::saveSettings()
{
    if (!settingsService_) return;
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerStartAddr, startAddrEdit->text());
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerDecodeMode, displayModeCombo->currentIndex());
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerHistoryCollapsed, historyCollapsed);
}

void FrameAnalyzerView::updateAdaptiveLayout()
{
    if (!contentSplitter || !toggleHistoryBtn) return;
    const bool shouldCollapse = width() < config::Ui::kFrameAnalyzerAdaptiveHistoryCollapseWidth;
    if (shouldCollapse != historyAutoCollapsed) {
        historyAutoCollapsed = shouldCollapse;
        setHistoryCollapsed(shouldCollapse);
    }
}

void FrameAnalyzerView::resizeEvent(QResizeEvent* event)
{
    updateAdaptiveLayout();
    QWidget::resizeEvent(event);
}

void FrameAnalyzerView::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void FrameAnalyzerView::retranslateUi()
{
    if (inputGroup) inputGroup->setTitle(tr("Frame Input"));
    if (protocolLabel) protocolLabel->setText(tr("Protocol:"));
    if (protocolCombo) {
        protocolCombo->setItemText(0, tr("Auto Detect"));
        protocolCombo->setItemText(1, tr("Modbus TCP"));
        protocolCombo->setItemText(2, tr("Modbus RTU"));
        protocolCombo->setItemText(3, tr("Modbus ASCII"));
    }
    if (startAddrLabel) startAddrLabel->setText(tr("Start Addr:"));
    if (startAddrEdit) {
        startAddrEdit->setToolTip(tr("Start Address (0-65535). Supports HEX (0x10 or 10H) and DEC (16)."));
    }
    if (displayModeLabel) displayModeLabel->setText(tr("Decode:"));
    if (displayModeCombo) {
        displayModeCombo->setItemText(0, tr("UInt16"));
        displayModeCombo->setItemText(1, tr("Int16"));
        displayModeCombo->setItemText(2, tr("Float32"));
        displayModeCombo->setItemText(3, tr("Int32"));
        displayModeCombo->setItemText(4, tr("UInt32"));
        displayModeCombo->setItemText(5, tr("Float64"));
    }
    if (registerOrderLabel) registerOrderLabel->setText(tr("Order:"));
    if (registerOrderCombo) {
        registerOrderCombo->setItemText(0, tr("ABCD"));
        registerOrderCombo->setItemText(1, QStringLiteral("BADC"));
        registerOrderCombo->setItemText(2, QStringLiteral("CDAB"));
        registerOrderCombo->setItemText(3, QStringLiteral("DCBA"));
    }
    if (importJsonBtn) importJsonBtn->setText(tr("Import"));
    if (exportJsonBtn) exportJsonBtn->setText(tr("Export"));
    if (exportCsvBtn) exportCsvBtn->setText(tr("CSV"));

    updateHistoryToggleText();

    if (linkageStopBtn) linkageStopBtn->setText(tr("Stop Link"));
    if (linkagePauseBtn) {
        linkagePauseBtn->setText(isLivePaused ? tr("Resume Refresh") : tr("Pause Refresh"));
    }
    if (statusTitleLabel) statusTitleLabel->setText(tr("Status:"));
    if (isLiveMode) {
        QString protocolStr =
            lastLiveResult.protocol == ProtocolType::Tcp ? tr("TCP") :
            lastLiveResult.protocol == ProtocolType::Rtu ? tr("RTU") :
            lastLiveResult.protocol == ProtocolType::Ascii ? tr("ASCII") :
            tr("Unknown");
        if (liveLabel) liveLabel->setText(tr("LIVE: %1").arg(protocolStr));
        if (statusLabel && lastLiveResult.isValid) {
            setStatusText(tr("Live Data Received at %1").arg(lastLiveResult.timestamp.toLocalTime().toString("HH:mm:ss.zzz")));
        }
    } else {
        if (liveLabel) liveLabel->setText(QString());
        if (statusLabel) {
            if (parseInProgress) {
                setStatusText(tr("Parsing..."), QStringLiteral("color: gray;"));
            } else if (!currentResult.isValid) {
                setStatusText(
                    currentResult.error.isEmpty() ? tr("Ready") : currentResult.error,
                    currentResult.error.isEmpty() ? QStringLiteral("color: gray;") : QStringLiteral("color: red;"));
            }
        }
    }

    if (formatBtn) formatBtn->setText(tr("Format"));
    if (clearBtn) clearBtn->setText(tr("Clear"));
    if (parseBtn) {
        parseBtn->setText(tr("Parse"));
        parseBtn->setToolTip(tr("Parse current input (Ctrl+Enter)"));
    }
    if (pasteAndParseBtn) {
        pasteAndParseBtn->setText(tr("Paste & Parse"));
        pasteAndParseBtn->setToolTip(tr("Paste clipboard content and parse immediately (Ctrl+Shift+V)"));
    }
    if (inputEditor) {
        inputEditor->setPlaceholderText(
            tr("Enter Hex string (e.g., RTU: 01 03 00 00 00 01 84 0A, ASCII bytes: 3A 30 31 30 33 ... 0D 0A)"));
    }

    if (resultGroup) resultGroup->setTitle(tr("Analysis Result"));
    if (historyGroup) historyGroup->setTitle(tr("History"));
    if (resultTabs) {
        resultTabs->setTabText(0, isLiveMode ? tr("Structure (Unavailable in Live Mode)") : tr("Structure"));
        resultTabs->setTabText(1, tr("Decoded Data"));
    }
    if (overviewTree) {
        QTreeWidgetItem* header = overviewTree->headerItem();
        header->setText(0, tr("Field"));
        header->setText(1, tr("Value"));
        header->setText(2, tr("Description"));
    }
    if (dataTable) {
        dataTable->retranslateUi();
    }
    if (clearHistoryBtn) clearHistoryBtn->setText(tr("Clear History"));

    updateResetButtonState();
    refreshHistoryList();
    if (!isLiveMode && !parseInProgress && currentResult.isValid) {
        renderResult(currentResult);
    }
}

} // namespace ui::views::analyzer
