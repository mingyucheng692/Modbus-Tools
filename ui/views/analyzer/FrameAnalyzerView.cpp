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

template <typename T>
void setTextAndTip(T* widget, const QString& text, const QString& tip) {
    if (!widget) return;
    widget->setText(text);
    widget->setToolTip(tip);
}

} // namespace

namespace modbus = ::modbus;
using ui::application::analyzer::AnalyzerSettingsSnapshot;
using ui::application::analyzer::FrameAnalyzerPresenter;
using ui::application::analyzer::LivePduOutcome;
using ui::application::analyzer::ManualParseRequest;
using ui::application::analyzer::MetadataConfigImportResult;
using ui::widgets::FrameDecodedTableView;
using ui::widgets::FrameStructureTreeWidget;

FrameAnalyzerView::FrameAnalyzerView(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent)
{
    presenter_ = new FrameAnalyzerPresenter(this);
    presenter_->setSettingsService(settingsService);
    connect(presenter_, &FrameAnalyzerPresenter::manualParseSettled,
            this, &FrameAnalyzerView::onManualParseSettled);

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
    mainLayout->setContentsMargins(config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx);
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
    startAddrEdit_->setObjectName(QStringLiteral("frameAnalyzerStartAddrEdit"));
    startAddrEdit_->setFixedWidth(76);
    startAddrEdit_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9a-fA-FxXHh]*")), this));
    connect(startAddrEdit_, &QLineEdit::textChanged, this, &FrameAnalyzerView::onProtocolOrStartAddrChanged);
    startAddrPreviewLabel_ = new QLabel(leftGroup);
    startAddrPreviewLabel_->setObjectName(QStringLiteral("frameAnalyzerStartAddrPreview"));

    leftLayout->addWidget(protocolLabel_);
    leftLayout->addWidget(protocolCombo_);
    leftLayout->addWidget(startAddrLabel_);
    leftLayout->addWidget(startAddrEdit_);
    leftLayout->addWidget(startAddrPreviewLabel_);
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
    connect(linkagePauseBtn_, &QPushButton::clicked, this, [this]() {
        emit linkagePauseToggled(!(presenter_ && presenter_->isLivePaused()));
    });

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
    exportCsvBtn_->setEnabled(false);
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
    if (!decodeTypeCombo_ || !presenter_ || isUpdatingProgrammatically_) return;
    selectedDecodeType_ = static_cast<RegisterDataType>(decodeTypeCombo_->currentData().toInt());
    persistCurrentSettings();
    const ParseResult& activeResult = presenter_->activeResult();
    if (activeResult.isValid) {
        renderResult(activeResult, false);
    } else if (!presenter_->isLiveMode() && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    }
}

void FrameAnalyzerView::onRegisterOrderChanged(int index)
{
    if (!registerOrderCombo_ || !presenter_ || index < 0 || isUpdatingProgrammatically_) return;
    registerOrder_ = static_cast<::modbus::base::RegisterOrder>(registerOrderCombo_->itemData(index).toInt());
    persistCurrentSettings();
    const ParseResult& activeResult = presenter_->activeResult();
    if (activeResult.isValid) {
        renderResult(activeResult, false);
    } else if (!presenter_->isLiveMode() && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty()) {
        onParseClicked();
    }
}

QString FrameAnalyzerView::startAddrToolTipText() const
{
    return (addressBase_ == ::modbus::address::AddressBase::PlcAddress1Based)
        ? tr("1-based Start Address (1-65536 or Modicon, e.g. 40001). Supports HEX (0x0001 / 1H) and DEC.")
        : tr("Start Address (0-65535). Supports HEX (0x10 or 10H) and DEC (16).");
}

void FrameAnalyzerView::updateStartAddrUi()
{
    if (!presenter_ || !startAddrEdit_) return;
    uint16_t pdu = 0;
    QString error;
    const bool valid = presenter_->parseStartAddress(startAddrEdit_->text(), &pdu, &error, addressBase_);
    const QPalette pal = palette();
    startAddrEdit_->setStyleSheet(valid ? QString() : ui::common::theme_ui::inputErrorBorderStyleSheet(pal));
    startAddrEdit_->setToolTip(valid ? startAddrToolTipText() : error);
    startAddrEdit_->setPlaceholderText(addressBase_ == ::modbus::address::AddressBase::PlcAddress1Based
        ? QStringLiteral("1 / 40001") : QStringLiteral("0 / 0x00"));
    if (startAddrPreviewLabel_) {
        const QColor color = valid ? ui::common::theme_ui::mutedTextColor(pal)
                                   : ui::common::theme_ui::errorTextColor(pal);
        startAddrPreviewLabel_->setText(FrameAnalyzerPresenter::formatStartAddressPreview(
            valid ? std::optional<uint16_t>(pdu) : std::nullopt));
        startAddrPreviewLabel_->setStyleSheet(ui::common::theme_ui::captionTextStyleSheet(color));
    }
}

void FrameAnalyzerView::onProtocolOrStartAddrChanged()
{
    if (isUpdatingProgrammatically_ || !presenter_ || !startAddrEdit_) return;
    updateStartAddrUi();
    uint16_t unused = 0;
    if (!presenter_->parseStartAddress(startAddrEdit_->text(), &unused, nullptr, addressBase_)) {
        if (autoReparseTimer_) autoReparseTimer_->stop();
        return;
    }
    persistCurrentSettings();
    if (!presenter_->isLiveMode() && inputEditor_ && !inputEditor_->toPlainText().trimmed().isEmpty() && autoReparseTimer_) {
        autoReparseTimer_->start();
    }
}

void FrameAnalyzerView::onAutoReparseTimeout()
{
    if (!presenter_ || presenter_->isLiveMode() || !inputEditor_ || inputEditor_->toPlainText().trimmed().isEmpty()) return;
    submitParse(false, false, false);
}

void FrameAnalyzerView::onInputPasted()
{
    if (!presenter_ || presenter_->isLiveMode() || !inputEditor_) return;
    if (FrameAnalyzerPresenter::looksLikePasteableFrame(inputEditor_->toPlainText())) {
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
        if (presenter_) presenter_->cancelPendingManualParse();
        setManualActionButtonsEnabled(true);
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
    const bool wasLive = presenter_ && presenter_->isLiveMode();
    exitLiveMode();
    if (wasLive) {
        emit linkageStopRequested();
    }
    isUpdatingProgrammatically_ = true;
    if (protocolCombo_) protocolCombo_->setCurrentIndex(0);
    if (startAddrEdit_) {
        startAddrEdit_->setText(::modbus::address::toDisplayAddress(0, addressBase_, false));
    }
    isUpdatingProgrammatically_ = false;
    updateStartAddrUi();
    if (inputEditor_) inputEditor_->setPlainText(hex);
    onParseClicked();
}

void FrameAnalyzerView::setManualActionButtonsEnabled(bool enabled)
{
    if (parseBtn_) parseBtn_->setEnabled(enabled);
    if (pasteAndParseBtn_) pasteAndParseBtn_->setEnabled(enabled);
}

void FrameAnalyzerView::onClearClicked()
{
    const bool wasLive = presenter_ && presenter_->isLiveMode();
    if (autoReparseTimer_) autoReparseTimer_->stop();
    if (presenter_) (void)presenter_->resetSession(true);
    setManualActionButtonsEnabled(true);
    if (inputEditor_) inputEditor_->clear();
    clearResult();
    if (wasLive) emit linkageStopRequested();
}

void FrameAnalyzerView::onParseClicked() { submitParse(true, true, true); }

void FrameAnalyzerView::submitParse(bool recordHistory, bool autoSelectTab, bool lockActionButtons)
{
    if (!presenter_ || !inputEditor_ || !protocolCombo_ || !startAddrEdit_) return;
    if (autoReparseTimer_) autoReparseTimer_->stop();

    QString validationError;
    const ManualParseRequest request{
        inputEditor_->toPlainText(),
        protocolCombo_->currentData().value<ProtocolType>(),
        startAddrEdit_->text(), registerOrder_, recordHistory, autoSelectTab, addressBase_
    };
    if (!presenter_->submitManualParse(request, &validationError)) {
        setManualActionButtonsEnabled(true);
        if (structureTree_) structureTree_->clearTree();
        if (dataTable_) dataTable_->clearTable();
        updateResetButtonState(0, dataTable_ ? dataTable_->hasCustomTypes() : false);
        setSummaryStrip(validationError, SummaryTone::Error);
        return;
    }

    setSummaryStrip(tr("Parsing..."), SummaryTone::Neutral);
    if (lockActionButtons) setManualActionButtonsEnabled(false);
}

void FrameAnalyzerView::onManualParseSettled(const ParseResult& result, bool autoSelectTab, bool historyUpdated)
{
    setManualActionButtonsEnabled(true);
    renderResult(result, autoSelectTab);
    if (historyUpdated) refreshHistoryList();
}

void FrameAnalyzerView::onHistorySelectionChanged(int row)
{
    if (!presenter_) return;
    if (const auto entry = presenter_->selectHistoryEntry(row); entry.has_value()) {
        renderResult(*entry, true);
    }
}

void FrameAnalyzerView::onClearHistoryClicked()
{
    if (presenter_) presenter_->clearHistory();
    if (historyList_) historyList_->clear();
}

void FrameAnalyzerView::onExportConfigTriggered()
{
    if (!presenter_ || !startAddrEdit_) return;
    uint16_t pdu = 0;
    QString error;
    if (!presenter_->parseStartAddress(startAddrEdit_->text(), &pdu, &error, addressBase_)) {
        QMessageBox::warning(this, tr("Export Failed"), error);
        return;
    }
    const QString filePath = QFileDialog::getSaveFileName(this, tr("Export Config"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    const auto meta = dataTable_ ? dataTable_->metadataMap() : QMap<uint16_t, DataMetadata>{};
    if (!presenter_->exportMetadataConfig(filePath, QString::number(pdu), selectedDecodeType_, meta, &error)) {
        QMessageBox::warning(this, tr("Export Failed"), error);
    }
}

void FrameAnalyzerView::onImportConfigTriggered()
{
    if (!presenter_) return;
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Import Config"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    const MetadataConfigImportResult result = presenter_->importMetadataConfig(filePath, addressBase_);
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
    updateStartAddrUi();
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
    if (exportCsvBtn_) exportCsvBtn_->setEnabled(dataTable_ && dataTable_->rowCount() > 0);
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
    const bool liveMode = presenter_ && presenter_->isLiveMode();
    resultTabs_->setTabEnabled(0, !liveMode);
    resultTabs_->setTabText(0, tr("Structure"));
    resultTabs_->setTabToolTip(
        0, liveMode ? tr("Protocol frame structure is unavailable in Live Mode") : QString());

    if (liveMode) {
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

    const bool liveMode = presenter_->isLiveMode();
    currentSummary_ = presenter_->buildSummary(result, liveMode);
    applySmartTabRouting(result, autoSelectTab);

    if (!result.isValid) {
        updateResetButtonState();
        const QString errText = currentSummary_.statusLineText.isEmpty()
            ? tr("Parse Failed")
            : currentSummary_.statusLineText;
        setSummaryStrip(errText, SummaryTone::Error, result.error);
        return;
    }

    renderStructureTree(result, liveMode);
    if (dataTable_) {
        dataTable_->renderData(result, selectedDecodeType_, registerOrder_, addressBase_);
    }

    updateResetButtonState();
    const QString stripText = FrameAnalyzerPresenter::formatSummaryStripText(currentSummary_);
    const SummaryTone tone = liveMode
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
    const auto retainedLive = presenter_ ? presenter_->resetSession(false) : std::nullopt;
    setManualActionButtonsEnabled(true);
    setTopMode(false);
    setLivePaused(false);
    currentSummary_ = FrameSummaryData{};
    setSummaryStrip(tr("Ready"), SummaryTone::Neutral);

    if (retainedLive.has_value()) {
        renderResult(*retainedLive, false);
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
    const LivePduOutcome outcome = presenter_->handleLivePdu(pdu, protocol, addr);
    setManualActionButtonsEnabled(true);
    setTopMode(true);
    if (liveProtocolBadge_) {
        liveProtocolBadge_->setText(tr("LIVE: %1").arg(outcome.summary.protocolText));
    }
    if (!outcome.shouldUpdateDisplay) {
        return;
    }
    if (outcome.shouldRenderFullTable) {
        renderResult(outcome.result, true);
    } else {
        currentSummary_ = outcome.summary;
        applySmartTabRouting(outcome.result, true);
        renderStructureTree(outcome.result, true);
        setSummaryStrip(FrameAnalyzerPresenter::formatSummaryStripText(outcome.summary),
                        SummaryTone::Success, outcome.summary.statusLineText);
    }
}

void FrameAnalyzerView::exitLiveMode()
{
    clearResult();
}

void FrameAnalyzerView::updateAddressBase(::modbus::address::AddressBase base)
{
    if (addressBase_ == base) return;
    const auto oldBase = addressBase_;
    addressBase_ = base;
    if (startAddrEdit_) {
        const QString converted = FrameAnalyzerPresenter::formatStartAddressForBaseChange(
            startAddrEdit_->text(), oldBase, base);
        isUpdatingProgrammatically_ = true;
        startAddrEdit_->setText(converted);
        isUpdatingProgrammatically_ = false;
        updateStartAddrUi();
        persistCurrentSettings();
    }
    if (presenter_ && presenter_->activeResult().isValid) {
        renderResult(presenter_->activeResult(), false);
    }
}

void FrameAnalyzerView::setLivePaused(bool paused)
{
    if (presenter_) {
        presenter_->setLivePaused(paused);
    }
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
    updateStartAddrUi();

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
    const QString boxCss = ui::common::theme_ui::tintedBannerStyleSheet(pal, summaryBannerLabel_->objectName(), accent);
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
        liveBanner_->setStyleSheet(ui::common::theme_ui::tintedBannerStyleSheet(
            pal, liveBanner_->objectName(), ui::common::theme_ui::successTextColor(pal), true));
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
    updateStartAddrUi();
    setLivePaused(presenter_ && presenter_->isLivePaused());
}

void FrameAnalyzerView::resizeEvent(QResizeEvent* event) {
    updateAdaptiveLayout();
    QWidget::resizeEvent(event);
}

void FrameAnalyzerView::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) retranslateUi();
    else if (event->type() == QEvent::PaletteChange) applyThemeStyles();
    QWidget::changeEvent(event);
}

void FrameAnalyzerView::retranslateInputControls()
{
    if (protocolLabel_) protocolLabel_->setText(tr("Protocol:"));
    if (protocolCombo_) {
        const QStringList names{tr("Auto Detect"), tr("Modbus TCP"), tr("Modbus RTU"), tr("Modbus ASCII")};
        for (int i = 0; i < names.size() && i < protocolCombo_->count(); ++i) protocolCombo_->setItemText(i, names.at(i));
    }
    setTextAndTip(startAddrLabel_, tr("Start Addr:"), tr("Start Address (for Response)"));
    updateStartAddrUi();
    setTextAndTip(formatInputAction_, tr("Format"), tr("Format Hex String (Ctrl+Shift+F)"));
    setTextAndTip(clearBtn_, tr("Clear"), tr("Clear Input and Results"));
    setTextAndTip(parseBtn_, tr("Parse"), tr("Parse current input (Ctrl+Enter)"));
    setTextAndTip(pasteAndParseBtn_, tr("Paste && Parse"), tr("Paste clipboard content and parse immediately (Ctrl+Shift+V)"));
    if (inputEditor_) {
        inputEditor_->setPlaceholderText(
            tr("Enter Hex string (e.g., RTU: 01 03 00 00 00 01 84 0A, ASCII bytes: 3A 30 31 30 33 ... 0D 0A)"));
    }
}

void FrameAnalyzerView::retranslateResultControls()
{
    setTextAndTip(decodeTypeLabel_, tr("Decode:"), tr("Decode Type"));
    if (decodeTypeCombo_) {
        const QStringList typeNames{tr("UInt16"), tr("Int16"), tr("Float32"), tr("Int32"), tr("UInt32"), tr("Float64")};
        for (int i = 0; i < typeNames.size() && i < decodeTypeCombo_->count(); ++i) decodeTypeCombo_->setItemText(i, typeNames.at(i));
    }
    setTextAndTip(registerOrderLabel_, tr("Order:"), tr("Byte Order"));
    if (configMenuBtn_) configMenuBtn_->setText(tr("Config"));
    if (importConfigAction_) importConfigAction_->setText(tr("Import Register Config (JSON)..."));
    if (exportConfigAction_) exportConfigAction_->setText(tr("Export Register Config (JSON)..."));
    setTextAndTip(exportCsvBtn_, tr("CSV"), tr("Export Decoded Data to CSV"));
    if (historyToggleBtn_) {
        setTextAndTip(historyToggleBtn_, tr("History"),
                      historyToggleBtn_->isChecked() ? tr("Hide History (Ctrl+H)") : tr("Show History (Ctrl+H)"));
    }
    if (historyTitleLabel_) historyTitleLabel_->setText(tr("History"));
    if (historyClearBtn_) historyClearBtn_->setText(tr("Clear"));
    if (liveTipLabel_) liveTipLabel_->setText(tr("Tip: \"Pause\" to edit description"));
    if (linkageStopBtn_) linkageStopBtn_->setText(tr("Stop Link"));
    const bool liveMode = presenter_ && presenter_->isLiveMode();
    if (linkagePauseBtn_) linkagePauseBtn_->setText((presenter_ && presenter_->isLivePaused()) ? tr("Resume Refresh") : tr("Pause Refresh"));
    if (resultTabs_) {
        resultTabs_->setTabText(0, tr("Structure"));
        resultTabs_->setTabToolTip(0, liveMode ? tr("Protocol frame structure is unavailable in Live Mode") : QString());
        resultTabs_->setTabText(1, tr("Decoded Data"));
    }
    if (structureTree_) structureTree_->retranslateUi();
    if (dataTable_) dataTable_->retranslateUi();
}

void FrameAnalyzerView::retranslateDynamicStatus()
{
    if (!presenter_) return;
    if (presenter_->isLiveMode()) {
        const ParseResult& liveResult = presenter_->lastLiveResult();
        const auto summary = presenter_->buildSummary(liveResult, true);
        if (liveProtocolBadge_) liveProtocolBadge_->setText(tr("LIVE: %1").arg(summary.protocolText));
        if (liveResult.isValid) renderResult(liveResult, false);
    } else if (!presenter_->isParsing()) {
        const ParseResult& cur = presenter_->currentResult();
        if (cur.isValid) {
            renderResult(cur, false);
        } else {
            const QString fallback = cur.error.isEmpty() ? tr("Ready") : cur.error;
            setSummaryStrip(fallback, cur.error.isEmpty() ? SummaryTone::Neutral : SummaryTone::Error);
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
