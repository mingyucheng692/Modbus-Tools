// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/analyzer/FrameAnalyzerView.h"
#include "Config.h"
#include "application/analyzer/FrameAnalyzerPresenter.h"
#include "common/ThemeUi.h"
#include "widgets/FrameDecodedTableView.h"
#include "widgets/FrameStructureTreeWidget.h"
#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>
#include <memory>

using namespace ::modbus::parser;
using namespace ::modbus::analyzer;

namespace ui::views::analyzer {

namespace {

constexpr int kWrapHysteresisPx = 32;
constexpr int kToolbarRowPaddingPx = 24;
constexpr int kAutoReparseDebounceMs = 150;
constexpr int kPasteHexDigitThreshold = 6;
constexpr int kMaxBannerSummaryLength = 96;

class HexPastePlainTextEdit final : public QPlainTextEdit {
public:
    explicit HexPastePlainTextEdit(std::function<void()> onPaste, QWidget* parent = nullptr)
        : QPlainTextEdit(parent), onPaste_(std::move(onPaste)) {}

protected:
    void insertFromMimeData(const QMimeData* source) override {
        QPlainTextEdit::insertFromMimeData(source);
        if (onPaste_) {
            onPaste_();
        }
    }

private:
    std::function<void()> onPaste_;
};

QString buildBannerStyleSheet(const QPalette& palette, const QString& objectName,
                              const QColor& accent, int bgAlpha, int borderAlpha) {
    QColor tintBg = accent;
    tintBg.setAlpha(ui::common::theme_ui::isDarkPalette(palette) ? bgAlpha + 12 : bgAlpha);
    QColor border = accent;
    border.setAlpha(borderAlpha);
    return QStringLiteral(
        "#%1 { background-color: rgba(%2, %3, %4, %5); border: 1px solid rgba(%6, %7, %8, %9); "
        "border-radius: 4px; padding: 4px 8px; }")
        .arg(objectName)
        .arg(tintBg.red()).arg(tintBg.green()).arg(tintBg.blue()).arg(tintBg.alpha())
        .arg(border.red()).arg(border.green()).arg(border.blue()).arg(border.alpha());
}

bool looksLikePasteableFrame(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.contains(QLatin1Char(':'))) {
        return trimmed.size() >= kPasteHexDigitThreshold;
    }
    int hexDigits = 0;
    for (const QChar ch : trimmed) {
        const char c = ch.toLatin1();
        const bool isHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (isHex) {
            ++hexDigits;
            if (hexDigits >= kPasteHexDigitThreshold) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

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
    setupTimersAndShortcuts();
    applySettingsFromPresenter();
    applyThemeStyles();
    updateAdaptiveLayout();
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

    topModeStack_ = new QStackedWidget(this);
    manualInputPane_ = createManualInputPane();
    liveBanner_ = createLiveBannerPane();
    topModeStack_->addWidget(manualInputPane_);
    topModeStack_->addWidget(liveBanner_);

    createResultPane();

    mainSplitter_ = new QSplitter(Qt::Vertical, this);
    mainSplitter_->setChildrenCollapsible(false);
    mainSplitter_->setHandleWidth(6);
    mainSplitter_->addWidget(topModeStack_);
    mainSplitter_->addWidget(resultPane_);
    mainSplitter_->setStretchFactor(0, 0);
    mainSplitter_->setStretchFactor(1, 1);
    savedManualInputHeight_ = config::Ui::kFrameAnalyzerDefaultInputHeight;
    mainSplitter_->setSizes({savedManualInputHeight_, config::Ui::kFrameAnalyzerDefaultResultsHeight});
    mainLayout->addWidget(mainSplitter_, 1);
    retranslateUi();
}

void FrameAnalyzerView::setupTimersAndShortcuts()
{
    autoReparseTimer_ = new QTimer(this);
    autoReparseTimer_->setSingleShot(true);
    autoReparseTimer_->setInterval(kAutoReparseDebounceMs);
    connect(autoReparseTimer_, &QTimer::timeout, this, &FrameAnalyzerView::onAutoReparseTimeout);

    formatInputAction_ = new QAction(this);
    formatInputAction_->setObjectName(QStringLiteral("frameAnalyzerFormatAction"));
    formatInputAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    formatInputAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(formatInputAction_, &QAction::triggered, this, &FrameAnalyzerView::onFormatInputTriggered);
    addAction(formatInputAction_);
}

QWidget* FrameAnalyzerView::createInputLeftControls(QWidget* parent)
{
    auto* leftGroup = new QWidget(parent);
    auto* leftLayout = new QHBoxLayout(leftGroup);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    protocolLabel_ = new QLabel(leftGroup);
    protocolCombo_ = new QComboBox(leftGroup);
    protocolCombo_->setObjectName(QStringLiteral("frameAnalyzerProtocolCombo"));
    for (ProtocolType p : {ProtocolType::Unknown, ProtocolType::Tcp, ProtocolType::Rtu, ProtocolType::Ascii}) {
        protocolCombo_->addItem(QString(), QVariant::fromValue(p));
    }
    protocolCombo_->setMinimumContentsLength(8);
    protocolCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    connect(protocolCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &FrameAnalyzerView::onProtocolOrStartAddrChanged);

    startAddrLabel_ = new QLabel(leftGroup);
    startAddrEdit_ = new QLineEdit(leftGroup);
    startAddrEdit_->setFixedWidth(64);
    startAddrEdit_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9a-fA-FxXHh]*")), this));
    connect(startAddrEdit_, &QLineEdit::textChanged, this, &FrameAnalyzerView::onProtocolOrStartAddrChanged);

    leftLayout->addWidget(protocolLabel_);
    leftLayout->addWidget(protocolCombo_);
    leftLayout->addWidget(startAddrLabel_);
    leftLayout->addWidget(startAddrEdit_);
    return leftGroup;
}

QWidget* FrameAnalyzerView::createInputActionsContainer(QWidget* parent)
{
    auto* container = new QWidget(parent);
    auto* actionsLayout = new QHBoxLayout(container);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(6);
    clearBtn_ = new QPushButton(container);
    clearBtn_->setObjectName(QStringLiteral("frameAnalyzerClearBtn"));
    pasteAndParseBtn_ = new QPushButton(container);
    pasteAndParseBtn_->setObjectName(QStringLiteral("frameAnalyzerPasteBtn"));
    pasteAndParseBtn_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    parseBtn_ = new QPushButton(container);
    parseBtn_->setObjectName(QStringLiteral("frameAnalyzerParseBtn"));
    parseBtn_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    parseBtn_->setDefault(true);
    for (auto* btn : {clearBtn_, pasteAndParseBtn_, parseBtn_}) {
        btn->setMinimumWidth(0);
        btn->setMinimumHeight(28);
        actionsLayout->addWidget(btn);
    }
    connect(clearBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onClearClicked);
    connect(pasteAndParseBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onPasteAndParseClicked);
    connect(parseBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onParseClicked);
    return container;
}

QWidget* FrameAnalyzerView::createManualInputPane()
{
    auto* pane = new QWidget(this);
    auto* paneLayout = new QVBoxLayout(pane);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    paneLayout->setSpacing(6);

    inputLeftContainer_ = createInputLeftControls(pane);
    inputActionsContainer_ = createInputActionsContainer(pane);
    inputControlsLayout_ = new QGridLayout();
    inputControlsLayout_->setContentsMargins(0, 0, 0, 0);
    inputControlsLayout_->setSpacing(6);
    inputControlsLayout_->addWidget(inputLeftContainer_, 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
    inputControlsLayout_->setColumnStretch(1, 1);
    inputControlsLayout_->addWidget(inputActionsContainer_, 0, 2, Qt::AlignRight | Qt::AlignVCenter);
    paneLayout->addLayout(inputControlsLayout_);

    inputEditor_ = new HexPastePlainTextEdit([this]() { onInputPasted(); }, pane);
    inputEditor_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    inputEditor_->setMinimumHeight(56);
    inputEditor_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    inputEditor_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(inputEditor_, &QPlainTextEdit::customContextMenuRequested, this, [this](const QPoint& pos) {
        std::unique_ptr<QMenu> menu(inputEditor_->createStandardContextMenu());
        menu->addSeparator();
        menu->addAction(formatInputAction_);
        menu->exec(inputEditor_->mapToGlobal(pos));
    });
    paneLayout->addWidget(inputEditor_, 1);
    return pane;
}

QFrame* FrameAnalyzerView::createLiveBannerPane()
{
    auto* banner = new QFrame(this);
    banner->setObjectName(QStringLiteral("frameAnalyzerLiveBanner"));
    banner->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* layout = new QHBoxLayout(banner);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(8);

    liveProtocolBadge_ = new QLabel(banner);
    liveTipLabel_ = new QLabel(banner);
    liveTipLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    linkagePauseBtn_ = new QPushButton(banner);
    linkagePauseBtn_->setCheckable(true);
    linkagePauseBtn_->setMinimumHeight(26);
    connect(linkagePauseBtn_, &QPushButton::clicked, this, [this]() { emit linkagePauseToggled(!isLivePaused_); });

    linkageStopBtn_ = new QPushButton(banner);
    linkageStopBtn_->setMinimumHeight(26);
    connect(linkageStopBtn_, &QPushButton::clicked, this, [this]() { emit linkageStopRequested(); });

    layout->addWidget(liveProtocolBadge_);
    layout->addWidget(liveTipLabel_, 1);
    layout->addWidget(linkagePauseBtn_);
    layout->addWidget(linkageStopBtn_);
    return banner;
}

void FrameAnalyzerView::createResultPane()
{
    resultPane_ = new QWidget(this);
    auto* paneLayout = new QVBoxLayout(resultPane_);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    paneLayout->setSpacing(6);

    summaryBannerLabel_ = new QLabel(resultPane_);
    summaryBannerLabel_->setObjectName(QStringLiteral("frameAnalyzerSummaryBanner"));
    summaryBannerLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    summaryBannerLabel_->setTextFormat(Qt::PlainText);
    paneLayout->addWidget(summaryBannerLabel_);

    createResultToolbar(paneLayout);

    resultTabs_ = new QTabWidget(resultPane_);
    structureTree_ = new FrameStructureTreeWidget(resultTabs_);
    dataTable_ = new FrameDecodedTableView(resultTabs_);
    connect(dataTable_, &FrameDecodedTableView::selectionOrCustomTypeStateChanged,
            this, [this](int count, bool hasCustom) { updateResetButtonState(count, hasCustom); });
    connect(dataTable_, &FrameDecodedTableView::metadataChanged,
            this, [this]() { emit metadataSnapshotChanged(dataTable_->metadataMap()); });

    resultTabs_->addTab(structureTree_, QString());
    resultTabs_->addTab(dataTable_, QString());

    contentSplitter_ = new QSplitter(Qt::Horizontal, resultPane_);
    contentSplitter_->addWidget(resultTabs_);
    createHistoryDrawer();
    contentSplitter_->addWidget(historyDrawer_);
    contentSplitter_->setStretchFactor(0, 1);
    contentSplitter_->setStretchFactor(1, 0);
    contentSplitter_->setSizes({800, config::Ui::kFrameAnalyzerDefaultHistoryWidth});
    paneLayout->addWidget(contentSplitter_, 1);
}

QWidget* FrameAnalyzerView::createResultDecodeContainer()
{
    auto* container = new QWidget(resultPane_);
    auto* decodeLayout = new QHBoxLayout(container);
    decodeLayout->setContentsMargins(0, 0, 0, 0);
    decodeLayout->setSpacing(6);

    decodeTypeLabel_ = new QLabel(container);
    decodeTypeCombo_ = new QComboBox(container);
    decodeTypeCombo_->setObjectName(QStringLiteral("frameAnalyzerDecodeTypeCombo"));
    for (RegisterDataType t : {RegisterDataType::UInt16, RegisterDataType::Int16, RegisterDataType::Float32,
                               RegisterDataType::Int32, RegisterDataType::UInt32, RegisterDataType::Float64}) {
        decodeTypeCombo_->addItem(QString(), static_cast<int>(t));
    }
    decodeTypeCombo_->setMinimumContentsLength(6);
    decodeTypeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    connect(decodeTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &FrameAnalyzerView::onDecodeTypeChanged);

    resetTypesBtn_ = new QPushButton(container);
    resetTypesBtn_->setMinimumHeight(28);
    resetTypesBtn_->setVisible(false);
    connect(resetTypesBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onResetTypesClicked);

    registerOrderLabel_ = new QLabel(container);
    registerOrderCombo_ = new QComboBox(container);
    registerOrderCombo_->setObjectName(QStringLiteral("frameAnalyzerOrderCombo"));
    registerOrderCombo_->addItem(QStringLiteral("ABCD"), static_cast<int>(::modbus::base::RegisterOrder::ABCD));
    registerOrderCombo_->addItem(QStringLiteral("BADC"), static_cast<int>(::modbus::base::RegisterOrder::BADC));
    registerOrderCombo_->addItem(QStringLiteral("CDAB"), static_cast<int>(::modbus::base::RegisterOrder::CDAB));
    registerOrderCombo_->addItem(QStringLiteral("DCBA"), static_cast<int>(::modbus::base::RegisterOrder::DCBA));
    registerOrderCombo_->setMinimumWidth(60);
    connect(registerOrderCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &FrameAnalyzerView::onRegisterOrderChanged);

    for (QWidget* w : {static_cast<QWidget*>(decodeTypeLabel_), static_cast<QWidget*>(decodeTypeCombo_),
                       static_cast<QWidget*>(resetTypesBtn_), static_cast<QWidget*>(registerOrderLabel_),
                       static_cast<QWidget*>(registerOrderCombo_)}) {
        decodeLayout->addWidget(w);
    }
    return container;
}

QWidget* FrameAnalyzerView::createResultActionsContainer()
{
    resultActionsContainer_ = new QWidget(resultPane_);
    auto* actionLayout = new QHBoxLayout(resultActionsContainer_);
    actionLayout->setContentsMargins(0, 0, 0, 0);
    actionLayout->setSpacing(6);
    createConfigMenu();

    exportCsvBtn_ = new QPushButton(resultActionsContainer_);
    exportCsvBtn_->setObjectName(QStringLiteral("frameAnalyzerCsvBtn"));
    exportCsvBtn_->setMinimumHeight(28);
    connect(exportCsvBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onExportCsvClicked);

    historyToggleBtn_ = new QPushButton(resultActionsContainer_);
    historyToggleBtn_->setObjectName(QStringLiteral("frameAnalyzerHistoryToggleBtn"));
    historyToggleBtn_->setCheckable(true);
    historyToggleBtn_->setChecked(true);
    historyToggleBtn_->setMinimumHeight(28);
    historyToggleBtn_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(historyToggleBtn_, &QPushButton::toggled, this, &FrameAnalyzerView::onHistoryToggled);

    actionLayout->addWidget(configMenuBtn_);
    actionLayout->addWidget(exportCsvBtn_);
    actionLayout->addWidget(historyToggleBtn_);
    return resultActionsContainer_;
}

void FrameAnalyzerView::createResultToolbar(QVBoxLayout* paneLayout)
{
    resultDecodeContainer_ = createResultDecodeContainer();
    resultActionsContainer_ = createResultActionsContainer();

    resultToolbarLayout_ = new QGridLayout();
    resultToolbarLayout_->setContentsMargins(0, 0, 0, 0);
    resultToolbarLayout_->setSpacing(6);
    resultToolbarLayout_->addWidget(resultDecodeContainer_, 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
    resultToolbarLayout_->setColumnStretch(1, 1);
    resultToolbarLayout_->addWidget(resultActionsContainer_, 0, 2, Qt::AlignRight | Qt::AlignVCenter);
    paneLayout->addLayout(resultToolbarLayout_);
}

void FrameAnalyzerView::createConfigMenu()
{
    configMenuBtn_ = new QPushButton(resultActionsContainer_);
    configMenuBtn_->setObjectName(QStringLiteral("frameAnalyzerConfigBtn"));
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
    historyDrawer_ = new QWidget(resultPane_);
    auto* drawerLayout = new QVBoxLayout(historyDrawer_);
    drawerLayout->setContentsMargins(4, 0, 0, 0);
    drawerLayout->setSpacing(4);

    auto* headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);

    historyTitleLabel_ = new QLabel(historyDrawer_);
    QFont headerFont = historyTitleLabel_->font();
    headerFont.setBold(true);
    historyTitleLabel_->setFont(headerFont);

    historyClearBtn_ = new QPushButton(historyDrawer_);
    historyClearBtn_->setObjectName(QStringLiteral("frameAnalyzerHistoryClearBtn"));
    historyClearBtn_->setFlat(true);
    connect(historyClearBtn_, &QPushButton::clicked, this, &FrameAnalyzerView::onClearHistoryClicked);

    headerLayout->addWidget(historyTitleLabel_);
    headerLayout->addStretch();
    headerLayout->addWidget(historyClearBtn_);
    drawerLayout->addLayout(headerLayout);

    historyList_ = new QListWidget(historyDrawer_);
    drawerLayout->addWidget(historyList_, 1);
    connect(historyList_, &QListWidget::currentRowChanged, this, &FrameAnalyzerView::onHistorySelectionChanged);
}

void FrameAnalyzerView::onDecodeTypeChanged(int /*index*/)
{
    if (!decodeTypeCombo_ || isUpdatingProgrammatically_) return;
    selectedDecodeType_ = static_cast<RegisterDataType>(decodeTypeCombo_->currentData().toInt());
    persistCurrentSettings();
    const ParseResult& activeResult = (isLiveMode_ && lastLiveResult_.isValid) ? lastLiveResult_ : currentResult_;
    if (activeResult.isValid) {
        renderResult(activeResult, false);
    } else if (!isLiveMode_ && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    }
}

void FrameAnalyzerView::onRegisterOrderChanged(int index)
{
    if (!registerOrderCombo_ || index < 0 || isUpdatingProgrammatically_) return;
    registerOrder_ = static_cast<::modbus::base::RegisterOrder>(registerOrderCombo_->itemData(index).toInt());
    persistCurrentSettings();
    const ParseResult& activeResult = (isLiveMode_ && lastLiveResult_.isValid) ? lastLiveResult_ : currentResult_;
    if (activeResult.isValid) {
        renderResult(activeResult, false);
    } else if (!isLiveMode_ && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    }
}

void FrameAnalyzerView::onProtocolOrStartAddrChanged()
{
    if (isUpdatingProgrammatically_ || !presenter_ || !startAddrEdit_) return;
    uint16_t unused = 0;
    QString error;
    const bool addrValid = presenter_->parseStartAddress(startAddrEdit_->text(), &unused, &error);
    startAddrEdit_->setStyleSheet(
        addrValid ? QString() : ui::common::theme_ui::inputErrorBorderStyleSheet(palette()));
    startAddrEdit_->setToolTip(
        addrValid ? tr("Start Address (0-65535). Supports HEX (0x10 or 10H) and DEC (16).") : error);

    if (!addrValid) {
        if (autoReparseTimer_) autoReparseTimer_->stop();
        return;
    }
    persistCurrentSettings();
    if (!isLiveMode_ && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty() && autoReparseTimer_) {
        autoReparseTimer_->start();
    }
}

void FrameAnalyzerView::onAutoReparseTimeout()
{
    if (isLiveMode_ || !inputEditor_ || inputEditor_->toPlainText().trimmed().isEmpty()) return;
    submitParse(false, false, false);
}

void FrameAnalyzerView::onInputPasted()
{
    if (isLiveMode_ || !inputEditor_) return;
    if (looksLikePasteableFrame(inputEditor_->toPlainText())) {
        submitParse(true, true, false);
    }
}

void FrameAnalyzerView::onHistoryToggled(bool visible)
{
    applyHistoryVisibility(visible, true);
}

void FrameAnalyzerView::applyHistoryVisibility(bool visible, bool persistPreference)
{
    if (!historyDrawer_ || !contentSplitter_) return;
    if (persistPreference) userHistoryVisible_ = visible;

    const bool effectiveVisible = visible && (!autoHistoryHidden_ || persistPreference);
    if (persistPreference && !visible) autoHistoryHidden_ = false;

    if (historyToggleBtn_) {
        const QSignalBlocker blocker(historyToggleBtn_);
        historyToggleBtn_->setChecked(effectiveVisible);
        historyToggleBtn_->setToolTip(effectiveVisible ? tr("Hide History (Ctrl+H)") : tr("Show History (Ctrl+H)"));
    }

    if (!effectiveVisible) {
        const QList<int> sizes = contentSplitter_->sizes();
        if (sizes.size() > 1 && sizes.at(1) > 0) lastHistoryPanelWidth_ = sizes.at(1);
        historyDrawer_->hide();
    } else {
        historyDrawer_->show();
        const QList<int> sizes = contentSplitter_->sizes();
        int total = sizes.size() >= 2 ? (sizes.at(0) + sizes.at(1)) : 0;
        if (total <= 200) total = qMax(width(), config::Ui::kFrameAnalyzerAdaptiveHistoryCollapseWidth);
        const int hWidth = qMax(config::Ui::kFrameAnalyzerMinHistoryWidth, lastHistoryPanelWidth_);
        contentSplitter_->setSizes({qMax(0, total - hWidth), hWidth});
    }
    if (persistPreference) persistCurrentSettings();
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
    const ProtocolType protocol = protocolCombo_ ? protocolCombo_->currentData().value<ProtocolType>() : ProtocolType::Unknown;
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
        cancelPendingManualParse();
        setSummaryStrip(tr("Clipboard is empty"), SummaryTone::Error);
        return;
    }
    if (inputEditor_) {
        const QSignalBlocker blocker(inputEditor_);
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
    const bool wasLive = isLiveMode_;
    exitLiveMode();
    if (wasLive) {
        emit linkageStopRequested();
    }
    isUpdatingProgrammatically_ = true;
    if (protocolCombo_) protocolCombo_->setCurrentIndex(0);
    if (startAddrEdit_) {
        startAddrEdit_->setText(QStringLiteral("0"));
        startAddrEdit_->setStyleSheet(QString());
    }
    isUpdatingProgrammatically_ = false;
    if (inputEditor_) inputEditor_->setPlainText(hex);
    onParseClicked();
}

void FrameAnalyzerView::cancelPendingManualParse()
{
    pendingRequests_.clear();
    if (presenter_) {
        (void)presenter_->nextRequestId();
    }
    parseInProgress_ = false;
    if (parseBtn_) parseBtn_->setEnabled(true);
    if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(true);
}

void FrameAnalyzerView::onClearClicked()
{
    const bool wasLive = isLiveMode_;
    if (autoReparseTimer_) autoReparseTimer_->stop();
    cancelPendingManualParse();
    currentResult_ = ParseResult{};
    lastLiveResult_ = ParseResult{};
    if (inputEditor_) inputEditor_->clear();
    clearResult();
    if (wasLive) emit linkageStopRequested();
}

void FrameAnalyzerView::onParseClicked()
{
    submitParse(true, true, true);
}

void FrameAnalyzerView::submitParse(bool recordHistory, bool autoSelectTab, bool lockActionButtons)
{
    if (!presenter_ || !inputEditor_ || !protocolCombo_ || !startAddrEdit_) return;
    if (autoReparseTimer_) autoReparseTimer_->stop();

    QString validationError;
    const ProtocolType type = protocolCombo_->currentData().value<ProtocolType>();
    if (!presenter_->submitManualParse(inputEditor_->toPlainText(), type, startAddrEdit_->text(),
                                       registerOrder_, &validationError)) {
        cancelPendingManualParse();
        if (structureTree_) structureTree_->clearTree();
        if (dataTable_) dataTable_->clearTable();
        updateResetButtonState(0, dataTable_ ? dataTable_->hasCustomTypes() : false);
        setSummaryStrip(validationError, SummaryTone::Error);
        return;
    }

    pendingRequests_.insert(presenter_->latestRequestId(), PendingRequestOptions{recordHistory, autoSelectTab});
    parseInProgress_ = true;
    setSummaryStrip(tr("Parsing..."), SummaryTone::Neutral);
    if (lockActionButtons) {
        if (parseBtn_) parseBtn_->setEnabled(false);
        if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(false);
    }
}

void FrameAnalyzerView::onParseFinished(const ParseResult& result, quint64 requestId)
{
    const PendingRequestOptions options = pendingRequests_.take(requestId);
    if (!presenter_ || isLiveMode_ || requestId != presenter_->latestRequestId()) return;

    parseInProgress_ = false;
    if (parseBtn_) parseBtn_->setEnabled(true);
    if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(true);

    currentResult_ = result;
    renderResult(result, options.autoSelectTab);
    if (result.isValid && options.recordHistory) {
        presenter_->recordHistory(result);
        refreshHistoryList();
    }
}

void FrameAnalyzerView::onHistorySelectionChanged(int row)
{
    if (!presenter_) return;
    const auto entry = presenter_->historyEntryAt(row);
    if (!entry.has_value()) return;
    currentResult_ = *entry;
    renderResult(currentResult_, true);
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
    if (!presenter_->exportMetadataConfig(filePath, startAddrEdit_->text(), selectedDecodeType_, meta, &error)) {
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

    isUpdatingProgrammatically_ = true;
    if (startAddrEdit_) startAddrEdit_->setText(result.startAddress);
    if (decodeTypeCombo_) {
        const RegisterDataType importedType = result.defaultDecodeType.value_or(RegisterDataType::UInt16);
        const int idx = decodeTypeCombo_->findData(static_cast<int>(importedType));
        if (idx >= 0) {
            decodeTypeCombo_->setCurrentIndex(idx);
            selectedDecodeType_ = importedType;
        }
    }
    isUpdatingProgrammatically_ = false;
    persistCurrentSettings();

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
    const bool showReset = (selectedCount > 0 || hasCustom);
    resetTypesBtn_->setVisible(showReset);
    resetTypesBtn_->setEnabled(showReset);
    if (selectedCount > 0) {
        resetTypesBtn_->setText(tr("Reset (%1)").arg(selectedCount));
        resetTypesBtn_->setToolTip(tr("Reset selected %1 register type(s) to Default (Delete)").arg(selectedCount));
    } else {
        resetTypesBtn_->setText(tr("Reset"));
        resetTypesBtn_->setToolTip(tr("Reset all custom register types to Default"));
    }
    updateAdaptiveLayout();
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

QString FrameAnalyzerView::formatSummaryStripText(const FrameSummaryData& summary) const
{
    if (!summary.valid) {
        return summary.statusLineText;
    }
    QStringList parts;
    parts << summary.statusLineText
          << tr("ID %1").arg(summary.unitText)
          << tr("FC %1").arg(summary.functionText)
          << summary.typeText
          << summary.payloadSummaryText;
    if (!summary.checksumText.isEmpty()) {
        parts << summary.checksumText;
    }
    return parts.join(QStringLiteral(" | "));
}

void FrameAnalyzerView::setSummaryStrip(const QString& text, SummaryTone tone, const QString& toolTip)
{
    if (!summaryBannerLabel_) return;
    summaryTone_ = tone;
    summaryBannerLabel_->setToolTip(toolTip.isEmpty() ? text : toolTip);

    QString displayText = text;
    if (displayText.length() > kMaxBannerSummaryLength) {
        const int newlineIdx = displayText.indexOf(QLatin1Char('\n'));
        if (newlineIdx > 0 && newlineIdx < kMaxBannerSummaryLength) {
            displayText = displayText.left(newlineIdx).trimmed();
        }
        if (displayText.length() > kMaxBannerSummaryLength) {
            displayText = displayText.left(kMaxBannerSummaryLength - 3) + QStringLiteral("...");
        }
    }
    summaryBannerLabel_->setText(displayText);
    applySummaryBannerStyle();
}

void FrameAnalyzerView::renderStructureTree(const ParseResult& result, bool liveMode)
{
    if (!structureTree_ || !presenter_) return;
    structureTree_->renderTree(presenter_->buildStructureTree(result, liveMode));
}

void FrameAnalyzerView::applySmartTabRouting(const ParseResult& result, bool autoSelectTab)
{
    if (!resultTabs_) return;
    resultTabs_->setTabEnabled(0, !isLiveMode_);
    resultTabs_->setTabText(0, tr("Structure"));
    resultTabs_->setTabToolTip(
        0, isLiveMode_ ? tr("Protocol frame structure is unavailable in Live Mode") : QString());

    if (isLiveMode_) {
        resultTabs_->setCurrentIndex(1);
        return;
    }
    if (!autoSelectTab) {
        return;
    }
    const bool showTable = result.isValid && !result.isException && !result.dataItems.isEmpty();
    resultTabs_->setCurrentIndex(showTable ? 1 : 0);
}

void FrameAnalyzerView::renderResult(const ParseResult& result, bool autoSelectTab)
{
    if (structureTree_) structureTree_->clearTree();
    if (dataTable_) dataTable_->clearTable();
    if (!presenter_) return;

    currentSummary_ = presenter_->buildSummary(result, isLiveMode_);
    applySmartTabRouting(result, autoSelectTab);

    if (!result.isValid) {
        updateResetButtonState();
        const QString errText = currentSummary_.statusLineText.isEmpty()
            ? tr("Parse Failed")
            : currentSummary_.statusLineText;
        setSummaryStrip(errText, SummaryTone::Error, result.error);
        return;
    }

    renderStructureTree(result, isLiveMode_);
    if (dataTable_) {
        dataTable_->renderData(result, selectedDecodeType_, registerOrder_, addressBase_);
    }

    updateResetButtonState();
    const QString stripText = formatSummaryStripText(currentSummary_);
    const SummaryTone tone = isLiveMode_
        ? SummaryTone::Success
        : ((currentSummary_.isException || currentSummary_.hasWarnings) ? SummaryTone::Warning : SummaryTone::Success);
    setSummaryStrip(stripText, tone, currentSummary_.statusLineText);
}

void FrameAnalyzerView::setTopMode(bool liveMode)
{
    if (!topModeStack_ || !manualInputPane_ || !liveBanner_) return;
    if (liveMode) {
        if (topModeStack_->currentWidget() == manualInputPane_ && mainSplitter_ && !mainSplitter_->sizes().isEmpty()) {
            const int cur = mainSplitter_->sizes().first();
            if (cur > 0) savedManualInputHeight_ = cur;
        }
        topModeStack_->setCurrentWidget(liveBanner_);
        const int bannerHeight = liveBanner_->sizeHint().height();
        topModeStack_->setMaximumHeight(bannerHeight);
        if (mainSplitter_) {
            mainSplitter_->setSizes({bannerHeight, qMax(200, mainSplitter_->height() - bannerHeight)});
        }
    } else {
        topModeStack_->setMaximumHeight(QWIDGETSIZE_MAX);
        topModeStack_->setCurrentWidget(manualInputPane_);
        if (mainSplitter_) {
            const int manualH = qMax(config::Ui::kFrameAnalyzerDefaultInputHeight, savedManualInputHeight_);
            mainSplitter_->setSizes({manualH, qMax(200, mainSplitter_->height() - manualH)});
        }
    }
}

void FrameAnalyzerView::clearResult()
{
    const bool wasLive = isLiveMode_;
    isLiveMode_ = false;
    isLivePaused_ = false;
    setTopMode(false);
    setLivePaused(false);
    currentSummary_ = FrameSummaryData{};
    setSummaryStrip(tr("Ready"), SummaryTone::Neutral);

    if (wasLive && lastLiveResult_.isValid) {
        currentResult_ = lastLiveResult_;
        renderResult(lastLiveResult_, false);
    } else {
        if (dataTable_) dataTable_->clearTable();
        if (structureTree_) structureTree_->clearTree();
        applySmartTabRouting(ParseResult{}, false);
    }
    updateResetButtonState();
}

QMap<uint16_t, DataMetadata> FrameAnalyzerView::metadataSnapshot() const
{
    return dataTable_ ? dataTable_->metadataMap() : QMap<uint16_t, DataMetadata>{};
}

void FrameAnalyzerView::processLivePdu(const ::modbus::base::Pdu& pdu, ProtocolType protocol, uint16_t addr)
{
    if (!presenter_) return;
    if (parseInProgress_) {
        cancelPendingManualParse();
    }
    isLiveMode_ = true;
    setTopMode(true);

    const ParseResult result = presenter_->parseLivePdu(pdu, protocol, addr);
    const FrameSummaryData summary = presenter_->buildSummary(result, true);
    if (liveProtocolBadge_) {
        liveProtocolBadge_->setText(tr("LIVE: %1").arg(summary.protocolText));
    }

    lastLiveResult_ = result;
    if (!isLivePaused_) {
        const auto capability = presenter_->evaluateCapability(result);
        const bool hasPayload = !result.dataItems.isEmpty()
            && (!result.dataItems[0].rawBytes.isEmpty() || result.dataItems[0].value.isValid());
        if (hasPayload || capability.registerCount > 0) {
            renderResult(result, true);
        } else {
            currentSummary_ = summary;
            applySmartTabRouting(result, true);
            renderStructureTree(result, true);
            setSummaryStrip(formatSummaryStripText(summary), SummaryTone::Success, summary.statusLineText);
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
        renderResult(activeResult, false);
    }
}

void FrameAnalyzerView::setLivePaused(bool paused)
{
    isLivePaused_ = paused;
    if (linkagePauseBtn_) {
        const QSignalBlocker blocker(linkagePauseBtn_);
        linkagePauseBtn_->setChecked(paused);
        linkagePauseBtn_->setText(paused ? tr("Resume Refresh") : tr("Pause Refresh"));
        linkagePauseBtn_->setStyleSheet(ui::common::theme_ui::checkableToggleStyleSheet(
            palette(), ui::common::theme_ui::ToggleTone::Warning));
    }
}

void FrameAnalyzerView::applySettingsFromPresenter()
{
    if (!presenter_) return;
    const AnalyzerSettingsSnapshot snapshot = presenter_->loadSettings();
    addressBase_ = snapshot.addressBase;

    isUpdatingProgrammatically_ = true;
    if (startAddrEdit_) startAddrEdit_->setText(snapshot.startAddress);
    if (decodeTypeCombo_) {
        const int idx = decodeTypeCombo_->findData(static_cast<int>(snapshot.decodeType));
        if (idx >= 0) decodeTypeCombo_->setCurrentIndex(idx);
        selectedDecodeType_ = snapshot.decodeType;
    }
    if (registerOrderCombo_) {
        const int idx = registerOrderCombo_->findData(static_cast<int>(snapshot.registerOrder));
        if (idx >= 0) registerOrderCombo_->setCurrentIndex(idx);
        registerOrder_ = snapshot.registerOrder;
    }
    isUpdatingProgrammatically_ = false;

    userHistoryVisible_ = snapshot.userHistoryVisible;
    applyHistoryVisibility(userHistoryVisible_, false);
}

void FrameAnalyzerView::persistCurrentSettings()
{
    if (!presenter_ || !startAddrEdit_) return;
    AnalyzerSettingsSnapshot snapshot;
    snapshot.startAddress = startAddrEdit_->text();
    snapshot.decodeType = selectedDecodeType_;
    snapshot.registerOrder = registerOrder_;
    snapshot.userHistoryVisible = userHistoryVisible_;
    snapshot.addressBase = addressBase_;
    presenter_->saveSettings(snapshot);
}

void FrameAnalyzerView::applyResponsiveToolbarLayout(bool compactInput, bool compactResult)
{
    if (inputControlsLayout_ && inputActionsContainer_ && compactInput != compactInputToolbar_) {
        compactInputToolbar_ = compactInput;
        inputControlsLayout_->removeWidget(inputActionsContainer_);
        if (compactInput) {
            inputControlsLayout_->addWidget(inputActionsContainer_, 1, 0, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
        } else {
            inputControlsLayout_->addWidget(inputActionsContainer_, 0, 2, 1, 1, Qt::AlignRight | Qt::AlignVCenter);
        }
    }
    if (resultToolbarLayout_ && resultActionsContainer_ && resultDecodeContainer_ && compactResult != compactResultToolbar_) {
        compactResultToolbar_ = compactResult;
        resultToolbarLayout_->removeWidget(resultDecodeContainer_);
        resultToolbarLayout_->removeWidget(resultActionsContainer_);
        if (compactResult) {
            resultToolbarLayout_->addWidget(resultDecodeContainer_, 0, 0, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
            resultToolbarLayout_->addWidget(resultActionsContainer_, 1, 0, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
        } else {
            resultToolbarLayout_->addWidget(resultDecodeContainer_, 0, 0, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
            resultToolbarLayout_->addWidget(resultActionsContainer_, 0, 2, 1, 1, Qt::AlignRight | Qt::AlignVCenter);
        }
    }
}

void FrameAnalyzerView::updateAdaptiveLayout()
{
    const int w = width();
    if (w > 0) {
        const int inputNeeded = (inputLeftContainer_ ? inputLeftContainer_->sizeHint().width() : 0)
            + (inputActionsContainer_ ? inputActionsContainer_->sizeHint().width() : 0) + kToolbarRowPaddingPx;
        const int resultNeeded = (resultDecodeContainer_ ? resultDecodeContainer_->sizeHint().width() : 0)
            + (resultActionsContainer_ ? resultActionsContainer_->sizeHint().width() : 0) + kToolbarRowPaddingPx;
        const bool nextInputCompact = compactInputToolbar_ ? (w < inputNeeded + kWrapHysteresisPx) : (w < inputNeeded);
        const bool nextResultCompact = compactResultToolbar_ ? (w < resultNeeded + kWrapHysteresisPx) : (w < resultNeeded);
        applyResponsiveToolbarLayout(nextInputCompact, nextResultCompact);
    }

    if (!contentSplitter_ || !historyToggleBtn_) return;
    const bool shouldAutoHide = w < config::Ui::kFrameAnalyzerAdaptiveHistoryCollapseWidth;
    if (shouldAutoHide == autoHistoryHidden_) return;

    autoHistoryHidden_ = shouldAutoHide;
    applyHistoryVisibility(!autoHistoryHidden_ && userHistoryVisible_, false);
}

void FrameAnalyzerView::applySummaryBannerStyle()
{
    if (!summaryBannerLabel_) return;
    const QPalette pal = palette();
    QColor accent;
    switch (summaryTone_) {
    case SummaryTone::Info: accent = ui::common::theme_ui::infoTextColor(pal); break;
    case SummaryTone::Success: accent = ui::common::theme_ui::successTextColor(pal); break;
    case SummaryTone::Warning: accent = ui::common::theme_ui::warningTextColor(pal); break;
    case SummaryTone::Error: accent = ui::common::theme_ui::errorTextColor(pal); break;
    case SummaryTone::Neutral: accent = ui::common::theme_ui::mutedTextColor(pal); break;
    }
    const QString boxCss = buildBannerStyleSheet(pal, summaryBannerLabel_->objectName(), accent, 20, 75);
    const QString textCss = ui::common::theme_ui::colorTextStyleSheet(
        summaryTone_ == SummaryTone::Neutral ? ui::common::theme_ui::mutedTextColor(pal) : accent,
        summaryTone_ != SummaryTone::Neutral);
    summaryBannerLabel_->setStyleSheet(QStringLiteral("%1 QLabel#%2 { %3 }").arg(boxCss, summaryBannerLabel_->objectName(), textCss));
}

void FrameAnalyzerView::applyThemeStyles()
{
    const QPalette pal = palette();
    applySummaryBannerStyle();
    if (liveBanner_) {
        liveBanner_->setStyleSheet(buildBannerStyleSheet(
            pal, liveBanner_->objectName(), ui::common::theme_ui::successTextColor(pal), 24, 110));
    }
    if (liveProtocolBadge_) {
        const QColor liveAccent = ui::common::theme_ui::successTextColor(pal);
        liveProtocolBadge_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(liveAccent, true));
    }
    if (liveTipLabel_) {
        liveTipLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(ui::common::theme_ui::mutedTextColor(pal)));
    }
    if (parseBtn_) parseBtn_->setStyleSheet(ui::common::theme_ui::primaryActionStyleSheet(pal));
    if (linkageStopBtn_) linkageStopBtn_->setStyleSheet(ui::common::theme_ui::checkableToggleStyleSheet(pal, ui::common::theme_ui::ToggleTone::Danger));
    if (historyToggleBtn_) historyToggleBtn_->setStyleSheet(ui::common::theme_ui::checkableToggleStyleSheet(pal, ui::common::theme_ui::ToggleTone::Info));
    setLivePaused(isLivePaused_);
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
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

void FrameAnalyzerView::retranslateInputControls()
{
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
        pasteAndParseBtn_->setText(tr("Paste && Parse"));
        pasteAndParseBtn_->setToolTip(tr("Paste clipboard content and parse immediately (Ctrl+Shift+V)"));
    }
    if (inputEditor_) {
        inputEditor_->setPlaceholderText(
            tr("Enter Hex string (e.g., RTU: 01 03 00 00 00 01 84 0A, ASCII bytes: 3A 30 31 30 33 ... 0D 0A)"));
    }
}

void FrameAnalyzerView::retranslateResultControls()
{
    if (decodeTypeLabel_) {
        decodeTypeLabel_->setText(tr("Decode:"));
        decodeTypeLabel_->setToolTip(tr("Decode Type"));
    }
    if (decodeTypeCombo_) {
        const QStringList typeNames{tr("UInt16"), tr("Int16"), tr("Float32"), tr("Int32"), tr("UInt32"), tr("Float64")};
        for (int i = 0; i < typeNames.size() && i < decodeTypeCombo_->count(); ++i) {
            decodeTypeCombo_->setItemText(i, typeNames.at(i));
        }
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
        historyToggleBtn_->setToolTip(historyToggleBtn_->isChecked() ? tr("Hide History (Ctrl+H)") : tr("Show History (Ctrl+H)"));
    }
    if (historyTitleLabel_) historyTitleLabel_->setText(tr("History"));
    if (historyClearBtn_) historyClearBtn_->setText(tr("Clear"));
    if (liveTipLabel_) liveTipLabel_->setText(tr("Tip: \"Pause\" to edit description"));
    if (linkageStopBtn_) linkageStopBtn_->setText(tr("Stop Link"));
    if (linkagePauseBtn_) linkagePauseBtn_->setText(isLivePaused_ ? tr("Resume Refresh") : tr("Pause Refresh"));
    if (resultTabs_) {
        resultTabs_->setTabText(0, tr("Structure"));
        resultTabs_->setTabToolTip(0, isLiveMode_ ? tr("Protocol frame structure is unavailable in Live Mode") : QString());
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
        if (liveProtocolBadge_) liveProtocolBadge_->setText(tr("LIVE: %1").arg(summary.protocolText));
        if (lastLiveResult_.isValid) renderResult(lastLiveResult_, false);
    } else if (!parseInProgress_) {
        if (currentResult_.isValid) {
            renderResult(currentResult_, false);
        } else {
            const QString fallback = currentResult_.error.isEmpty() ? tr("Ready") : currentResult_.error;
            setSummaryStrip(fallback, currentResult_.error.isEmpty() ? SummaryTone::Neutral : SummaryTone::Error);
        }
    }
    updateResetButtonState();
    refreshHistoryList();
}

void FrameAnalyzerView::retranslateUi()
{
    retranslateInputControls();
    retranslateResultControls();
    retranslateDynamicStatus();
    updateAdaptiveLayout();
}

} // namespace ui::views::analyzer
