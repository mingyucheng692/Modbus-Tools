// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/analyzer/FrameAnalyzerView.h"
#include "Config.h"
#include "application/analyzer/FrameAnalyzerPresenter.h"
#include "widgets/FrameDecodedTableView.h"
#include "widgets/FrameStructureTreeWidget.h"
#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QVBoxLayout>
#include <memory>

using namespace ::modbus::parser;
using namespace ::modbus::analyzer;

namespace ui::views::analyzer {

namespace modbus = ::modbus;
using ui::application::analyzer::AnalyzerSettingsSnapshot;
using ui::application::analyzer::FrameAnalyzerPresenter;
using ui::application::analyzer::MetadataConfigImportResult;
using ui::widgets::FrameDecodedTableView;
using ui::widgets::FrameStructureTreeWidget;

FrameAnalyzerView::FrameAnalyzerView(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent)
{
    presenter_ = new FrameAnalyzerPresenter(this);
    presenter_->setSettingsService(settingsService);
    connect(presenter_, &FrameAnalyzerPresenter::parseFinished,
            this, &FrameAnalyzerView::onParseFinished);

    setupUi();
    applySettingsFromPresenter();
}

FrameAnalyzerView::~FrameAnalyzerView()
{
    delete presenter_;
    presenter_ = nullptr;
}

void FrameAnalyzerView::setupUi()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    createInputGroup();
    createResultGroup();

    mainSplitter_ = new QSplitter(Qt::Vertical, this);
    mainSplitter_->setChildrenCollapsible(false);
    mainSplitter_->setHandleWidth(6);
    mainSplitter_->addWidget(inputGroup_);
    mainSplitter_->addWidget(resultGroup_);
    mainSplitter_->setStretchFactor(0, 0);
    mainSplitter_->setStretchFactor(1, 1);
    mainSplitter_->setSizes({config::Ui::kFrameAnalyzerDefaultInputHeight,
                             config::Ui::kFrameAnalyzerDefaultResultsHeight});
    mainLayout->addWidget(mainSplitter_, 1);
    retranslateUi();
}

void FrameAnalyzerView::createInputGroup()
{
    inputGroup_ = new QGroupBox(this);
    auto* groupLayout = new QVBoxLayout(inputGroup_);
    auto* controlsLayout = new QHBoxLayout();

    protocolLabel_ = new QLabel(this);
    protocolCombo_ = new QComboBox(this);
    protocolCombo_->setObjectName(QStringLiteral("frameAnalyzerProtocolCombo"));
    protocolCombo_->addItem(QString(), QVariant::fromValue(ProtocolType::Unknown));
    protocolCombo_->addItem(QString(), QVariant::fromValue(ProtocolType::Tcp));
    protocolCombo_->addItem(QString(), QVariant::fromValue(ProtocolType::Rtu));
    protocolCombo_->addItem(QString(), QVariant::fromValue(ProtocolType::Ascii));
    protocolCombo_->setMinimumContentsLength(8);
    protocolCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    controlsLayout->addWidget(protocolLabel_);
    controlsLayout->addWidget(protocolCombo_);
    controlsLayout->addSpacing(6);

    startAddrLabel_ = new QLabel(this);
    startAddrEdit_ = new QLineEdit(this);
    startAddrEdit_->setFixedWidth(64);
    startAddrEdit_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9a-fA-FxXHh]*")), this));
    connect(startAddrEdit_, &QLineEdit::textChanged, this, [this]() { persistCurrentSettings(); });
    controlsLayout->addWidget(startAddrLabel_);
    controlsLayout->addWidget(startAddrEdit_);
    controlsLayout->addStretch();

    auto* actionsContainer = new QWidget(this);
    auto* actionsLayout = new QHBoxLayout(actionsContainer);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(4);

    clearBtn_ = new QPushButton(this);
    clearBtn_->setObjectName(QStringLiteral("frameAnalyzerClearBtn"));
    clearBtn_->setMinimumWidth(0);
    connect(clearBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onClearClicked);
    actionsLayout->addWidget(clearBtn_);

    pasteAndParseBtn_ = new QPushButton(this);
    pasteAndParseBtn_->setObjectName(QStringLiteral("frameAnalyzerPasteBtn"));
    pasteAndParseBtn_->setMinimumWidth(0);
    pasteAndParseBtn_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    connect(pasteAndParseBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onPasteAndParseClicked);
    actionsLayout->addWidget(pasteAndParseBtn_);

    parseBtn_ = new QPushButton(this);
    parseBtn_->setObjectName(QStringLiteral("frameAnalyzerParseBtn"));
    parseBtn_->setMinimumWidth(0);
    parseBtn_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    parseBtn_->setDefault(true);
    connect(parseBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onParseClicked);
    actionsLayout->addWidget(parseBtn_);

    controlsLayout->addWidget(actionsContainer, 0, Qt::AlignRight);
    groupLayout->addLayout(controlsLayout);

    inputEditor_ = new QPlainTextEdit(this);
    inputEditor_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    inputEditor_->setMinimumHeight(64);
    inputEditor_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    formatInputAction_ = new QAction(this);
    formatInputAction_->setObjectName(QStringLiteral("frameAnalyzerFormatAction"));
    formatInputAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    formatInputAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(formatInputAction_, &QAction::triggered, this, &FrameAnalyzerView::onFormatInputTriggered);
    addAction(formatInputAction_);

    inputEditor_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(inputEditor_, &QPlainTextEdit::customContextMenuRequested, this, [this](const QPoint& pos) {
        std::unique_ptr<QMenu> menu(inputEditor_->createStandardContextMenu());
        menu->addSeparator();
        menu->addAction(formatInputAction_);
        menu->exec(inputEditor_->mapToGlobal(pos));
    });

    groupLayout->addWidget(inputEditor_);
    inputGroup_->setMinimumHeight(0);
}

void FrameAnalyzerView::createResultGroup()
{
    resultGroup_ = new QGroupBox(this);
    auto* groupLayout = new QVBoxLayout(resultGroup_);
    createResultToolbar(groupLayout);

    resultTabs_ = new QTabWidget(this);
    structureTree_ = new FrameStructureTreeWidget(this);
    resultTabs_->addTab(structureTree_, QString());

    dataTable_ = new FrameDecodedTableView(this);
    connect(dataTable_, &FrameDecodedTableView::selectionOrCustomTypeStateChanged,
            this, [this](int count, bool hasCustom) { updateResetButtonState(count, hasCustom); });
    connect(dataTable_, &FrameDecodedTableView::metadataChanged,
            this, [this]() { emit metadataSnapshotChanged(dataTable_->metadataMap()); });
    resultTabs_->addTab(dataTable_, QString());

    contentSplitter_ = new QSplitter(Qt::Horizontal, this);
    contentSplitter_->addWidget(resultTabs_);
    createHistoryDrawer();
    contentSplitter_->addWidget(historyGroup_);
    contentSplitter_->setStretchFactor(0, 1);
    contentSplitter_->setStretchFactor(1, 0);
    contentSplitter_->setSizes({800, config::Ui::kFrameAnalyzerDefaultHistoryWidth});
    groupLayout->addWidget(contentSplitter_);

    updateAdaptiveLayout();
}

void FrameAnalyzerView::createResultToolbar(QVBoxLayout* groupLayout)
{
    auto* resultToolbarLayout = new QHBoxLayout();
    resultToolbarLayout->setContentsMargins(0, 0, 0, 0);
    resultToolbarLayout->setSpacing(6);

    addStatusAndLiveControls(resultToolbarLayout);
    resultToolbarLayout->addStretch();
    addDecodeAndOrderControls(resultToolbarLayout);
    resultToolbarLayout->addSpacing(6);
    addExportAndHistoryControls(resultToolbarLayout);

    groupLayout->addLayout(resultToolbarLayout);
}

void FrameAnalyzerView::addStatusAndLiveControls(QHBoxLayout* toolbarLayout)
{
    auto* statusContainer = new QWidget(this);
    auto* statusAreaLayout = new QVBoxLayout(statusContainer);
    statusAreaLayout->setContentsMargins(0, 0, 0, 0);
    statusAreaLayout->setSpacing(2);

    auto* statusLineLayout = new QHBoxLayout();
    statusLineLayout->setContentsMargins(0, 0, 0, 0);
    statusLineLayout->setSpacing(4);
    statusTitleLabel_ = new QLabel(this);
    statusTitleLabel_->setStyleSheet(QStringLiteral("color: gray;"));
    statusLabel_ = new QLabel(this);
    statusLabel_->setStyleSheet(QStringLiteral("font-weight: bold; color: gray;"));
    statusLineLayout->addWidget(statusTitleLabel_);
    statusLineLayout->addWidget(statusLabel_);
    statusLineLayout->addStretch();
    statusAreaLayout->addLayout(statusLineLayout);

    linkageTipLabel_ = new QLabel(this);
    linkageTipLabel_->setStyleSheet(QStringLiteral("color: #10B981; font-size: 11px; font-weight: normal;"));
    linkageTipLabel_->setVisible(false);
    statusAreaLayout->addWidget(linkageTipLabel_);
    toolbarLayout->addWidget(statusContainer);

    auto* liveContainer = new QWidget(this);
    auto* liveLayout = new QHBoxLayout(liveContainer);
    liveLayout->setContentsMargins(0, 0, 0, 0);
    liveLayout->setSpacing(4);

    liveLabel_ = new QLabel(this);
    liveLabel_->setStyleSheet(QStringLiteral("color: #10B981; font-weight: bold; padding: 2px 6px; border: 1px solid #10B981; border-radius: 4px;"));
    liveLabel_->setVisible(false);
    liveLayout->addWidget(liveLabel_);

    linkagePauseBtn_ = new QPushButton(this);
    linkagePauseBtn_->setMinimumHeight(28);
    linkagePauseBtn_->setVisible(false);
    connect(linkagePauseBtn_, &QPushButton::clicked, this, [this]() { emit linkagePauseToggled(!isLivePaused_); });
    liveLayout->addWidget(linkagePauseBtn_);

    linkageStopBtn_ = new QPushButton(this);
    linkageStopBtn_->setStyleSheet(QStringLiteral("color: #EF4444; border: 1px solid #EF4444; background-color: transparent; font-weight: bold; padding: 0 10px; border-radius: 4px;"));
    linkageStopBtn_->setMinimumHeight(28);
    linkageStopBtn_->setVisible(false);
    connect(linkageStopBtn_, &QPushButton::clicked, this, [this]() { emit linkageStopRequested(); });
    liveLayout->addWidget(linkageStopBtn_);
    toolbarLayout->addWidget(liveContainer);
}

void FrameAnalyzerView::addDecodeAndOrderControls(QHBoxLayout* toolbarLayout)
{
    decodeTypeLabel_ = new QLabel(this);
    decodeTypeCombo_ = new QComboBox(this);
    decodeTypeCombo_->setObjectName(QStringLiteral("frameAnalyzerDecodeTypeCombo"));
    decodeTypeCombo_->addItem(QString(), static_cast<int>(RegisterDataType::UInt16));
    decodeTypeCombo_->addItem(QString(), static_cast<int>(RegisterDataType::Int16));
    decodeTypeCombo_->addItem(QString(), static_cast<int>(RegisterDataType::Float32));
    decodeTypeCombo_->addItem(QString(), static_cast<int>(RegisterDataType::Int32));
    decodeTypeCombo_->addItem(QString(), static_cast<int>(RegisterDataType::UInt32));
    decodeTypeCombo_->addItem(QString(), static_cast<int>(RegisterDataType::Float64));
    decodeTypeCombo_->setMinimumContentsLength(6);
    decodeTypeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    connect(decodeTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &FrameAnalyzerView::onDecodeTypeChanged);
    toolbarLayout->addWidget(decodeTypeLabel_);
    toolbarLayout->addWidget(decodeTypeCombo_);

    resetTypesBtn_ = new QPushButton(this);
    resetTypesBtn_->setMinimumHeight(28);
    resetTypesBtn_->setEnabled(false);
    connect(resetTypesBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onResetTypesClicked);
    toolbarLayout->addWidget(resetTypesBtn_);
    toolbarLayout->addSpacing(6);

    registerOrderLabel_ = new QLabel(this);
    registerOrderCombo_ = new QComboBox(this);
    registerOrderCombo_->setObjectName(QStringLiteral("frameAnalyzerOrderCombo"));
    registerOrderCombo_->addItem(QStringLiteral("ABCD"), static_cast<int>(modbus::base::RegisterOrder::ABCD));
    registerOrderCombo_->addItem(QStringLiteral("BADC"), static_cast<int>(modbus::base::RegisterOrder::BADC));
    registerOrderCombo_->addItem(QStringLiteral("CDAB"), static_cast<int>(modbus::base::RegisterOrder::CDAB));
    registerOrderCombo_->addItem(QStringLiteral("DCBA"), static_cast<int>(modbus::base::RegisterOrder::DCBA));
    registerOrderCombo_->setMinimumWidth(60);
    connect(registerOrderCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &FrameAnalyzerView::onRegisterOrderChanged);
    toolbarLayout->addWidget(registerOrderLabel_);
    toolbarLayout->addWidget(registerOrderCombo_);
}

void FrameAnalyzerView::addExportAndHistoryControls(QHBoxLayout* toolbarLayout)
{
    createConfigMenu();
    toolbarLayout->addWidget(configMenuBtn_);

    exportCsvBtn_ = new QPushButton(this);
    exportCsvBtn_->setObjectName(QStringLiteral("frameAnalyzerCsvBtn"));
    exportCsvBtn_->setMinimumWidth(0);
    exportCsvBtn_->setMinimumHeight(28);
    connect(exportCsvBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onExportCsvClicked);
    toolbarLayout->addWidget(exportCsvBtn_);

    historyToggleBtn_ = new QPushButton(this);
    historyToggleBtn_->setObjectName(QStringLiteral("frameAnalyzerHistoryToggleBtn"));
    historyToggleBtn_->setCheckable(true);
    historyToggleBtn_->setChecked(true);
    historyToggleBtn_->setMinimumWidth(0);
    historyToggleBtn_->setMinimumHeight(28);
    connect(historyToggleBtn_, &QPushButton::toggled, this, &FrameAnalyzerView::onHistoryToggled);
    toolbarLayout->addWidget(historyToggleBtn_);
}

void FrameAnalyzerView::createConfigMenu()
{
    configMenuBtn_ = new QPushButton(this);
    configMenuBtn_->setObjectName(QStringLiteral("frameAnalyzerConfigBtn"));
    configMenuBtn_->setMinimumWidth(0);
    configMenuBtn_->setMinimumHeight(28);

    configMenu_ = new QMenu(configMenuBtn_);
    importConfigAction_ = configMenu_->addAction(QString());
    importConfigAction_->setObjectName(QStringLiteral("frameAnalyzerImportConfigAction"));
    connect(importConfigAction_, &QAction::triggered, this, &FrameAnalyzerView::onImportConfigTriggered);

    exportConfigAction_ = configMenu_->addAction(QString());
    exportConfigAction_->setObjectName(QStringLiteral("frameAnalyzerExportConfigAction"));
    connect(exportConfigAction_, &QAction::triggered, this, &FrameAnalyzerView::onExportConfigTriggered);
    configMenuBtn_->setMenu(configMenu_);
}

void FrameAnalyzerView::createHistoryDrawer()
{
    historyGroup_ = new QGroupBox(this);
    auto* historyLayout = new QVBoxLayout(historyGroup_);
    historyList_ = new QListWidget(this);
    historyLayout->addWidget(historyList_);
    clearHistoryBtn_ = new QPushButton(this);
    connect(clearHistoryBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onClearHistoryClicked);
    historyLayout->addWidget(clearHistoryBtn_);
    connect(historyList_, &QListWidget::currentRowChanged, this, &FrameAnalyzerView::onHistorySelectionChanged);
}

void FrameAnalyzerView::onDecodeTypeChanged(int /*index*/)
{
    if (!decodeTypeCombo_) return;
    globalDataType_ = static_cast<RegisterDataType>(decodeTypeCombo_->currentData().toInt());
    persistCurrentSettings();
    const ParseResult& activeResult = (isLiveMode_ && lastLiveResult_.isValid) ? lastLiveResult_ : currentResult_;
    if (activeResult.isValid) {
        renderResult(activeResult);
    } else if (!isLiveMode_ && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    }
}

void FrameAnalyzerView::onRegisterOrderChanged(int index)
{
    if (!registerOrderCombo_ || index < 0) return;
    registerOrder_ = static_cast<modbus::base::RegisterOrder>(registerOrderCombo_->itemData(index).toInt());
    persistCurrentSettings();
    const ParseResult& activeResult = (isLiveMode_ && lastLiveResult_.isValid) ? lastLiveResult_ : currentResult_;
    if (activeResult.isValid) {
        renderResult(activeResult);
    } else if (!isLiveMode_ && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    }
}

void FrameAnalyzerView::onHistoryToggled(bool visible)
{
    applyHistoryVisibility(visible, true);
}

void FrameAnalyzerView::applyHistoryVisibility(bool visible, bool persistPreference)
{
    if (!historyGroup_ || !contentSplitter_) return;

    if (persistPreference) {
        userHistoryVisible_ = visible;
    }

    const bool effectiveVisible = visible && (!autoHistoryHidden_ || persistPreference);
    if (persistPreference && !visible) {
        autoHistoryHidden_ = false;
    }

    if (historyToggleBtn_) {
        const QSignalBlocker blocker(historyToggleBtn_);
        historyToggleBtn_->setChecked(effectiveVisible);
        historyToggleBtn_->setToolTip(effectiveVisible ? tr("Hide History") : tr("Show History"));
    }

    if (!effectiveVisible) {
        const QList<int> sizes = contentSplitter_->sizes();
        if (sizes.size() > 1 && sizes.at(1) > 0) {
            lastHistoryPanelWidth_ = sizes.at(1);
        }
        historyGroup_->hide();
    } else {
        historyGroup_->show();
        const QList<int> currentSizes = contentSplitter_->sizes();
        int totalWidth = currentSizes.size() >= 2 ? (currentSizes.at(0) + currentSizes.at(1)) : 0;
        if (totalWidth <= 0) totalWidth = width();
        if (totalWidth <= 200) totalWidth = config::Ui::kFrameAnalyzerAdaptiveHistoryCollapseWidth;
        const int hWidth = qMax(config::Ui::kFrameAnalyzerMinHistoryWidth, lastHistoryPanelWidth_);
        contentSplitter_->setSizes({qMax(0, totalWidth - hWidth), hWidth});
    }

    if (persistPreference) {
        persistCurrentSettings();
    }
}

void FrameAnalyzerView::refreshHistoryList()
{
    if (!historyList_ || !presenter_) return;
    const QSignalBlocker blocker(historyList_);
    historyList_->clear();
    historyList_->addItems(presenter_->historyItemLabels());
}

void FrameAnalyzerView::formatCurrentInput()
{
    if (!inputEditor_ || !presenter_) return;
    const ProtocolType protocol = protocolCombo_
        ? protocolCombo_->currentData().value<ProtocolType>()
        : ProtocolType::Unknown;
    inputEditor_->setPlainText(presenter_->formatFrameInput(inputEditor_->toPlainText(), protocol));
}

void FrameAnalyzerView::onFormatInputTriggered()
{
    formatCurrentInput();
}

void FrameAnalyzerView::pasteAndParseFromText(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        setStatusText(tr("Clipboard is empty"), QStringLiteral("color: red;"));
        return;
    }
    if (inputEditor_) {
        inputEditor_->setPlainText(trimmed);
    }
    onParseClicked();
}

void FrameAnalyzerView::onPasteAndParseClicked()
{
    const auto* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return;
    pasteAndParseFromText(clipboard->text());
}

void FrameAnalyzerView::loadAndParseHex(const QString& hex)
{
    exitLiveMode();
    if (protocolCombo_) protocolCombo_->setCurrentIndex(0);
    if (startAddrEdit_) startAddrEdit_->setText(QStringLiteral("0"));
    if (inputEditor_) inputEditor_->setPlainText(hex);
    onParseClicked();
}

void FrameAnalyzerView::onClearClicked()
{
    const bool wasLive = isLiveMode_;
    if (presenter_) {
        (void)presenter_->nextRequestId();
    }
    parseInProgress_ = false;
    if (parseBtn_) parseBtn_->setEnabled(true);
    if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(true);
    currentResult_ = ParseResult{};
    lastLiveResult_ = ParseResult{};
    if (inputEditor_) inputEditor_->clear();
    clearResult();
    if (wasLive) {
        emit linkageStopRequested();
    }
}

void FrameAnalyzerView::onParseClicked()
{
    if (!presenter_ || !inputEditor_ || !protocolCombo_ || !startAddrEdit_) return;
    clearResult();

    QString validationError;
    const ProtocolType type = protocolCombo_->currentData().value<ProtocolType>();
    if (!presenter_->submitManualParse(inputEditor_->toPlainText(), type, startAddrEdit_->text(),
                                       registerOrder_, &validationError)) {
        setStatusText(validationError, QStringLiteral("color: red;"));
        return;
    }

    parseInProgress_ = true;
    setStatusText(tr("Parsing..."), QStringLiteral("color: gray;"));
    if (parseBtn_) parseBtn_->setEnabled(false);
    if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(false);
}

void FrameAnalyzerView::onParseFinished(const ParseResult& result, quint64 requestId)
{
    if (!presenter_ || requestId != presenter_->latestRequestId()) return;

    parseInProgress_ = false;
    if (parseBtn_) parseBtn_->setEnabled(true);
    if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(true);

    currentResult_ = result;
    renderResult(result);
    if (result.isValid) {
        presenter_->recordHistory(result);
        refreshHistoryList();
    } else {
        setStatusText(result.error.isEmpty() ? tr("Parse Failed") : result.error, QStringLiteral("color: red;"));
    }
}

void FrameAnalyzerView::onHistorySelectionChanged(int row)
{
    if (!presenter_) return;
    const auto entry = presenter_->historyEntryAt(row);
    if (!entry.has_value()) return;
    currentResult_ = *entry;
    renderResult(currentResult_);
}

void FrameAnalyzerView::onClearHistoryClicked()
{
    if (presenter_) presenter_->clearHistory();
    if (historyList_) historyList_->clear();
}

void FrameAnalyzerView::onExportConfigTriggered()
{
    if (!presenter_ || !startAddrEdit_) return;
    const QString filePath = QFileDialog::getSaveFileName(this, tr("Export Config"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    QString error;
    const auto meta = dataTable_ ? dataTable_->metadataMap() : QMap<uint16_t, DataMetadata>{};
    if (!presenter_->exportMetadataConfig(filePath, startAddrEdit_->text(), globalDataType_, meta, &error)) {
        QMessageBox::warning(this, tr("Export Failed"), error);
    }
}

void FrameAnalyzerView::onImportConfigTriggered()
{
    if (!presenter_) return;
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Import Config"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    const MetadataConfigImportResult result = presenter_->importMetadataConfig(filePath);
    if (!result.success) {
        QMessageBox::warning(this, tr("Import Failed"), result.error);
        return;
    }

    if (startAddrEdit_) startAddrEdit_->setText(result.startAddress);
    if (decodeTypeCombo_) {
        const RegisterDataType importedType = result.defaultDecodeType.value_or(RegisterDataType::UInt16);
        const int idx = decodeTypeCombo_->findData(static_cast<int>(importedType));
        if (idx >= 0) decodeTypeCombo_->setCurrentIndex(idx);
    }

    if (dataTable_) {
        dataTable_->setMetadataMap(result.metadata);
        emit metadataSnapshotChanged(result.metadata);
    }
    updateResetButtonState();
    if (inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    } else {
        clearResult();
    }
}

void FrameAnalyzerView::onExportCsvClicked()
{
    if (dataTable_) dataTable_->exportCsv();
}

void FrameAnalyzerView::updateResetButtonState(int selectedCount, bool hasCustom)
{
    if (!resetTypesBtn_) return;
    if (selectedCount > 0) {
        resetTypesBtn_->setText(tr("Reset (%1)").arg(selectedCount));
        resetTypesBtn_->setToolTip(tr("Reset selected %1 register type(s) to Default (Delete)").arg(selectedCount));
        resetTypesBtn_->setEnabled(true);
    } else {
        resetTypesBtn_->setText(tr("Reset"));
        resetTypesBtn_->setToolTip(tr("Reset all custom register types to Default"));
        resetTypesBtn_->setEnabled(hasCustom);
    }
}

void FrameAnalyzerView::updateResetButtonState()
{
    if (!dataTable_) {
        updateResetButtonState(0, false);
        return;
    }
    updateResetButtonState(dataTable_->selectedRowCount(), dataTable_->hasCustomTypes());
}

void FrameAnalyzerView::onResetTypesClicked()
{
    if (!dataTable_) return;
    if (dataTable_->selectedRowCount() > 0) {
        dataTable_->resetSelectedToDefault();
    } else {
        dataTable_->resetAllToDefault();
    }
}

void FrameAnalyzerView::setStatusText(const QString& text, const QString& styleSheet)
{
    if (!statusLabel_) return;
    statusLabel_->setToolTip(text);

    QString displayText = text;
    constexpr int kMaxStatusLength = 40;
    if (displayText.length() > kMaxStatusLength) {
        const int newlineIdx = displayText.indexOf(QLatin1Char('\n'));
        if (newlineIdx > 0 && newlineIdx < kMaxStatusLength) {
            displayText = displayText.left(newlineIdx).trimmed();
        }
        if (displayText.length() > kMaxStatusLength) {
            displayText = displayText.left(kMaxStatusLength - 3) + QStringLiteral("...");
        }
    }
    statusLabel_->setText(displayText);
    if (!styleSheet.isEmpty()) {
        statusLabel_->setStyleSheet(styleSheet);
    }
}

void FrameAnalyzerView::renderStructureTree(const ParseResult& result, bool liveMode)
{
    if (!structureTree_ || !presenter_) return;
    structureTree_->renderTree(presenter_->buildStructureTree(result, liveMode));
}

void FrameAnalyzerView::renderResult(const ParseResult& result)
{
    if (structureTree_) structureTree_->clearTree();
    if (dataTable_) dataTable_->clearTable();
    if (!presenter_) return;

    const auto summary = presenter_->buildSummary(result, isLiveMode_);
    if (!result.isValid) {
        updateResetButtonState();
        if (!isLiveMode_) {
            setStatusText(summary.statusLineText, QStringLiteral("color: red; font-weight: bold;"));
        }
        return;
    }

    renderStructureTree(result, isLiveMode_);
    if (dataTable_) {
        dataTable_->renderData(result, globalDataType_, registerOrder_, addressBase_);
    }

    updateResetButtonState();
    if (!isLiveMode_) {
        setStatusText(summary.statusLineText,
                      summary.hasWarnings ? QStringLiteral("color: #F59E0B; font-weight: bold;")
                                          : QStringLiteral("color: #10B981; font-weight: bold;"));
    }
}

void FrameAnalyzerView::clearResult()
{
    setStatusText(tr("Ready"), QStringLiteral("color: gray;"));
    const bool wasLive = isLiveMode_;
    isLiveMode_ = false;
    isLivePaused_ = false;

    if (liveLabel_) liveLabel_->setVisible(false);
    if (linkageStopBtn_) linkageStopBtn_->setVisible(false);
    if (linkageTipLabel_) linkageTipLabel_->setVisible(false);
    if (linkagePauseBtn_) {
        linkagePauseBtn_->setVisible(false);
        linkagePauseBtn_->setText(tr("Pause Refresh"));
        linkagePauseBtn_->setStyleSheet(QString());
    }
    if (registerOrderCombo_) registerOrderCombo_->setEnabled(true);

    if (wasLive && lastLiveResult_.isValid) {
        currentResult_ = lastLiveResult_;
        renderResult(lastLiveResult_);
    } else {
        if (dataTable_) dataTable_->clearTable();
        if (structureTree_) structureTree_->clearTree();
    }
    if (resultTabs_) resultTabs_->setTabText(0, tr("Structure"));
    updateResetButtonState();
}

QMap<uint16_t, DataMetadata> FrameAnalyzerView::metadataSnapshot() const
{
    return dataTable_ ? dataTable_->metadataMap() : QMap<uint16_t, DataMetadata>{};
}

void FrameAnalyzerView::processLivePdu(const modbus::base::Pdu& pdu, ProtocolType protocol, uint16_t addr)
{
    isLiveMode_ = true;
    if (resultTabs_) resultTabs_->setTabText(0, tr("Structure (Unavailable in Live Mode)"));
    if (parseInProgress_ || !presenter_) return;

    const ParseResult result = presenter_->parseLivePdu(pdu, protocol, addr);
    const auto summary = presenter_->buildSummary(result, true);

    if (liveLabel_) {
        liveLabel_->setText(tr("LIVE: %1").arg(summary.protocolText));
        liveLabel_->setVisible(true);
    }
    setStatusText(summary.statusLineText, QStringLiteral("color: #10B981; font-weight: bold;"));
    if (linkageTipLabel_) linkageTipLabel_->setVisible(true);
    if (linkagePauseBtn_) linkagePauseBtn_->setVisible(true);
    if (linkageStopBtn_) linkageStopBtn_->setVisible(true);
    if (registerOrderCombo_) registerOrderCombo_->setEnabled(false);

    lastLiveResult_ = result;
    if (!isLivePaused_) {
        const auto capability = presenter_->evaluateCapability(result);
        const bool hasDecodablePayload = !result.dataItems.isEmpty()
            && (!result.dataItems[0].rawBytes.isEmpty() || result.dataItems[0].value.isValid());
        if (hasDecodablePayload || capability.registerCount > 0) {
            renderResult(result);
        } else {
            renderStructureTree(result, true);
        }
    }
}

void FrameAnalyzerView::exitLiveMode()
{
    clearResult();
}

void FrameAnalyzerView::updateAddressBase(::modbus::address::AddressBase base)
{
    if (addressBase_ == base) return;
    addressBase_ = base;
    const ParseResult& activeResult = (isLiveMode_ && lastLiveResult_.isValid) ? lastLiveResult_ : currentResult_;
    if (activeResult.isValid) {
        renderResult(activeResult);
    }
}

void FrameAnalyzerView::setLivePaused(bool paused)
{
    isLivePaused_ = paused;
    if (linkagePauseBtn_) {
        linkagePauseBtn_->setText(paused ? tr("Resume Refresh") : tr("Pause Refresh"));
        linkagePauseBtn_->setStyleSheet(
            paused ? QStringLiteral("background-color: #F59E0B; color: white; border: 1px solid #D97706; font-weight: bold; border-radius: 4px;")
                   : QString());
    }
}

void FrameAnalyzerView::applySettingsFromPresenter()
{
    if (!presenter_) return;
    const AnalyzerSettingsSnapshot snapshot = presenter_->loadSettings();
    addressBase_ = snapshot.addressBase;

    if (startAddrEdit_) {
        const QSignalBlocker blocker(startAddrEdit_);
        startAddrEdit_->setText(snapshot.startAddress);
    }
    if (decodeTypeCombo_) {
        const QSignalBlocker blocker(decodeTypeCombo_);
        const int idx = decodeTypeCombo_->findData(static_cast<int>(snapshot.decodeType));
        if (idx >= 0) decodeTypeCombo_->setCurrentIndex(idx);
        globalDataType_ = snapshot.decodeType;
    }
    if (registerOrderCombo_) {
        const QSignalBlocker blocker(registerOrderCombo_);
        const int idx = registerOrderCombo_->findData(static_cast<int>(snapshot.registerOrder));
        if (idx >= 0) registerOrderCombo_->setCurrentIndex(idx);
        registerOrder_ = snapshot.registerOrder;
    }

    userHistoryVisible_ = snapshot.userHistoryVisible;
    applyHistoryVisibility(userHistoryVisible_, false);
}

void FrameAnalyzerView::persistCurrentSettings()
{
    if (!presenter_ || !startAddrEdit_) return;
    AnalyzerSettingsSnapshot snapshot;
    snapshot.startAddress = startAddrEdit_->text();
    snapshot.decodeType = globalDataType_;
    snapshot.registerOrder = registerOrder_;
    snapshot.userHistoryVisible = userHistoryVisible_;
    snapshot.addressBase = addressBase_;
    presenter_->saveSettings(snapshot);
}

void FrameAnalyzerView::updateAdaptiveLayout()
{
    if (!contentSplitter_ || !historyToggleBtn_) return;
    const bool shouldAutoHide = width() < config::Ui::kFrameAnalyzerAdaptiveHistoryCollapseWidth;
    if (shouldAutoHide == autoHistoryHidden_) return;

    autoHistoryHidden_ = shouldAutoHide;
    applyHistoryVisibility(!autoHistoryHidden_ && userHistoryVisible_, false);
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

void FrameAnalyzerView::retranslateInputControls()
{
    if (inputGroup_) inputGroup_->setTitle(tr("Frame Input"));
    if (protocolLabel_) protocolLabel_->setText(tr("Protocol:"));
    if (protocolCombo_) {
        protocolCombo_->setItemText(0, tr("Auto Detect"));
        protocolCombo_->setItemText(1, tr("Modbus TCP"));
        protocolCombo_->setItemText(2, tr("Modbus RTU"));
        protocolCombo_->setItemText(3, tr("Modbus ASCII"));
    }
    if (startAddrLabel_) {
        startAddrLabel_->setText(tr("Start Addr:"));
        startAddrLabel_->setToolTip(tr("Start Address (for Response)"));
    }
    if (startAddrEdit_) {
        startAddrEdit_->setToolTip(tr("Start Address (0-65535). Supports HEX (0x10 or 10H) and DEC (16)."));
    }
    if (formatInputAction_) {
        formatInputAction_->setText(tr("Format"));
        formatInputAction_->setToolTip(tr("Format Hex String (Ctrl+Shift+F)"));
    }
    if (clearBtn_) {
        clearBtn_->setText(tr("Clear"));
        clearBtn_->setToolTip(tr("Clear Input and Results"));
    }
    if (parseBtn_) {
        parseBtn_->setText(tr("Parse"));
        parseBtn_->setToolTip(tr("Parse current input (Ctrl+Enter)"));
    }
    if (pasteAndParseBtn_) {
        pasteAndParseBtn_->setText(tr("Paste & Parse"));
        pasteAndParseBtn_->setToolTip(tr("Paste clipboard content and parse immediately (Ctrl+Shift+V)"));
    }
    if (inputEditor_) {
        inputEditor_->setPlaceholderText(
            tr("Enter Hex string (e.g., RTU: 01 03 00 00 00 01 84 0A, ASCII bytes: 3A 30 31 30 33 ... 0D 0A)"));
    }
}

void FrameAnalyzerView::retranslateResultControls()
{
    if (resultGroup_) resultGroup_->setTitle(tr("Analysis Result"));
    if (decodeTypeLabel_) {
        decodeTypeLabel_->setText(tr("Decode:"));
        decodeTypeLabel_->setToolTip(tr("Decode Type"));
    }
    if (decodeTypeCombo_) {
        decodeTypeCombo_->setItemText(0, tr("UInt16"));
        decodeTypeCombo_->setItemText(1, tr("Int16"));
        decodeTypeCombo_->setItemText(2, tr("Float32"));
        decodeTypeCombo_->setItemText(3, tr("Int32"));
        decodeTypeCombo_->setItemText(4, tr("UInt32"));
        decodeTypeCombo_->setItemText(5, tr("Float64"));
    }
    if (registerOrderLabel_) {
        registerOrderLabel_->setText(tr("Order:"));
        registerOrderLabel_->setToolTip(tr("Byte Order"));
    }
    if (configMenuBtn_) configMenuBtn_->setText(tr("Config"));
    if (importConfigAction_) importConfigAction_->setText(tr("Import Register Config (JSON)..."));
    if (exportConfigAction_) exportConfigAction_->setText(tr("Export Register Config (JSON)..."));
    if (exportCsvBtn_) {
        exportCsvBtn_->setText(tr("CSV"));
        exportCsvBtn_->setToolTip(tr("Export Decoded Data to CSV"));
    }
    if (historyToggleBtn_) {
        historyToggleBtn_->setText(tr("History"));
        historyToggleBtn_->setToolTip(historyToggleBtn_->isChecked() ? tr("Hide History") : tr("Show History"));
    }
    if (historyGroup_) historyGroup_->setTitle(tr("History"));
    if (clearHistoryBtn_) clearHistoryBtn_->setText(tr("Clear History"));
    if (linkageTipLabel_) linkageTipLabel_->setText(tr("Tip: \"Pause\" to edit description"));
    if (linkageStopBtn_) linkageStopBtn_->setText(tr("Stop Link"));
    if (linkagePauseBtn_) linkagePauseBtn_->setText(isLivePaused_ ? tr("Resume Refresh") : tr("Pause Refresh"));
    if (statusTitleLabel_) statusTitleLabel_->setText(tr("Status:"));
    if (resultTabs_) {
        resultTabs_->setTabText(0, isLiveMode_ ? tr("Structure (Unavailable in Live Mode)") : tr("Structure"));
        resultTabs_->setTabText(1, tr("Decoded Data"));
    }
    if (structureTree_) structureTree_->retranslateUi();
    if (dataTable_) dataTable_->retranslateUi();
}

void FrameAnalyzerView::retranslateDynamicStatus()
{
    if (!presenter_) return;
    if (isLiveMode_) {
        const auto summary = presenter_->buildSummary(lastLiveResult_, true);
        if (liveLabel_) liveLabel_->setText(tr("LIVE: %1").arg(summary.protocolText));
        if (statusLabel_ && lastLiveResult_.isValid) setStatusText(summary.statusLineText);
    } else {
        if (liveLabel_) liveLabel_->setText(QString());
        if (statusLabel_ && !parseInProgress_ && !currentResult_.isValid) {
            setStatusText(
                currentResult_.error.isEmpty() ? tr("Ready") : currentResult_.error,
                currentResult_.error.isEmpty() ? QStringLiteral("color: gray;") : QStringLiteral("color: red;"));
        }
        if (!parseInProgress_ && currentResult_.isValid) renderResult(currentResult_);
    }
    updateResetButtonState();
    refreshHistoryList();
}

void FrameAnalyzerView::retranslateUi()
{
    retranslateInputControls();
    retranslateResultControls();
    retranslateDynamicStatus();
}

} // namespace ui::views::analyzer
