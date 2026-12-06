// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusTelemetryWidget.h"
#include "Config.h"
#include "common/FileExporter.h"
#include "common/ThemeUi.h"
#include "modbus/base/ModbusFunctionTraits.h"
#include "analyzer/AnalyzerExporter.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QResizeEvent>
#include <QShowEvent>
#include <algorithm>
#include <QTableView>
#include <QHeaderView>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QTextEdit>
#include <QSplitter>
#include <QFileDialog>
#include <QSaveFile>
#include <QMessageBox>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QGuiApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QMenu>
#include <QFontDatabase>

namespace ui::widgets::modbus {

namespace {

QString directionLabel(::ui::common::TrafficDirection dir) {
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

void clearLayoutItems(QLayout* layout) {
    if (!layout) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item;
    }
}

int requiredRowWidth(const std::initializer_list<const QWidget*> widgets, const QHBoxLayout* layout) {
    int totalWidth = 0;
    int count = 0;
    for (const auto* w : widgets) {
        if (w) {
            totalWidth += w->sizeHint().width();
            ++count;
        }
    }
    const int spacing = layout && layout->spacing() > 0 ? layout->spacing() : 4;
    if (count > 1) {
        totalWidth += (count - 1) * spacing;
    }
    return totalWidth + 20;
}

class ResponsiveBarWidget final : public QWidget {
public:
    using QWidget::QWidget;
    void setTwoRow(bool twoRow) noexcept { twoRow_ = twoRow; }
    [[nodiscard]] QSize minimumSizeHint() const override {
        const QSize base = QWidget::minimumSizeHint();
        return twoRow_ ? base : QSize(std::min(base.width(), 296), base.height());
    }
private:
    bool twoRow_ = false;
};

QWidget* makeCompactRow(QWidget* parent, const QString& objName, QHBoxLayout*& layoutOut, bool responsive = false) {
    QWidget* row = responsive ? static_cast<QWidget*>(new ResponsiveBarWidget(parent))
                              : new QWidget(parent);
    if (!objName.isEmpty()) row->setObjectName(objName);
    layoutOut = new QHBoxLayout(row);
    layoutOut->setContentsMargins(0, 0, 0, 0);
    layoutOut->setSpacing(4);
    return row;
}

class PaddingSafeComboBox final : public QComboBox {
public:
    using QComboBox::QComboBox;
    [[nodiscard]] QSize sizeHint() const override { return paddedSize(QComboBox::sizeHint()); }
    [[nodiscard]] QSize minimumSizeHint() const override { return paddedSize(QComboBox::minimumSizeHint()); }
private:
    [[nodiscard]] QSize paddedSize(const QSize& base) const {
        constexpr int kExtraChrome = 38;
        int maxTextWidth = 0;
        const QFontMetrics fm = fontMetrics();
        for (int i = 0; i < count(); ++i) {
            maxTextWidth = std::max(maxTextWidth, fm.horizontalAdvance(itemText(i)));
        }
        return QSize(std::max(base.width(), maxTextWidth + kExtraChrome), base.height());
    }
};

QComboBox* makeFixedCombo(QWidget* parent, const QString& objName) {
    auto* combo = new PaddingSafeComboBox(parent);
    combo->setObjectName(objName);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    combo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return combo;
}

} // namespace

ModbusTelemetryWidget::ModbusTelemetryWidget(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void ModbusTelemetryWidget::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    setupToolbar();
    setupMetricsRibbon();

    splitter_ = new QSplitter(Qt::Vertical, this);
    setupTableView();
    setupInspector();

    splitter_->setStretchFactor(0, 7);
    splitter_->setStretchFactor(1, 3);
    mainLayout->addWidget(splitter_, 1);

    batchTimer_ = new QTimer(this);
    batchTimer_->setInterval(kBatchIntervalMs);
    connect(batchTimer_, &QTimer::timeout, this, &ModbusTelemetryWidget::processBatchTimeout);
    applyThemeStyles();
}

void ModbusTelemetryWidget::setupToolbar() {
    toolbarWidget_ = new ResponsiveBarWidget(this);
    toolbarWidget_->setObjectName(QStringLiteral("telemetryToolbar"));
    toolbarLayout_ = new QVBoxLayout(toolbarWidget_);
    toolbarLayout_->setContentsMargins(0, 0, 0, 0);
    toolbarLayout_->setSpacing(4);

    toolbarRow1Widget_ = makeCompactRow(toolbarWidget_, QStringLiteral("telemetryToolbarRow1"), toolbarRow1Layout_, true);
    toolbarRow2Widget_ = makeCompactRow(toolbarWidget_, QStringLiteral("telemetryToolbarRow2"), toolbarRow2Layout_);

    toolbarLayout_->addWidget(toolbarRow1Widget_);
    toolbarLayout_->addWidget(toolbarRow2Widget_);

    filterCombo_ = new QComboBox(toolbarWidget_);
    filterCombo_->setObjectName(QStringLiteral("telemetryFilterCombo"));
    filterCombo_->addItems({tr("All"), tr("TX"), tr("RX"), tr("SYS"), tr("Err & Warn"), tr("Errors"), tr("Warnings")});
    filterCombo_->setToolTip(tr("Filter traffic log by direction or event severity"));
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusTelemetryWidget::onFilterChanged);
    filterLabel_ = new QLabel(tr("Filter:"), toolbarWidget_);
    filterLabel_->setObjectName(QStringLiteral("telemetryFilterLabel"));

    auto makeBtn = [this](const QString& text, const QString& objName, const QString& tip, bool checkable, bool checked) {
        auto* btn = new QPushButton(text, toolbarWidget_);
        btn->setObjectName(objName);
        btn->setCheckable(checkable);
        if (checkable) btn->setChecked(checked);
        btn->setToolTip(tip);
        return btn;
    };

    pollFramesBtn_ = makeBtn(
        tr("Poll Frames"), QStringLiteral("telemetryPollFramesBtn"),
        tr("Sample 1 in %1 polling request/response frame pairs in traffic log; manual requests are always logged in full")
            .arg(config::Ui::kPollFrameSampleRate),
        true, false);
    connect(pollFramesBtn_, &QPushButton::toggled, this, &ModbusTelemetryWidget::pollFramesToggled);

    autoScrollBtn_ = makeBtn(tr("Auto-Scroll"), QStringLiteral("telemetryAutoScrollBtn"),
                             tr("Automatically scroll to latest traffic log entry"), true, true);
    connect(autoScrollBtn_, &QPushButton::toggled, this, &ModbusTelemetryWidget::setAutoScrollEnabled);

    clearBtn_ = makeBtn(tr("Clear"), QStringLiteral("telemetryClearBtn"),
                        tr("Clear all captured traffic log entries (Ctrl+L)"), false, false);
    connect(clearBtn_, &QPushButton::clicked, this, &ModbusTelemetryWidget::clear);

    exportBtn_ = makeBtn(tr("Export Log..."), QStringLiteral("telemetryExportBtn"),
                         tr("Export all captured TX/RX frames and system log entries to CSV or JSON"), false, false);
    connect(exportBtn_, &QPushButton::clicked, this, &ModbusTelemetryWidget::onExportClicked);

    liveAnalyzerBtn_ = makeBtn(tr("Live → Analyzer"), QStringLiteral("telemetryLiveAnalyzerBtn"),
                               tr("Stream received responses directly to Frame Analyzer in real time"), true, false);
    connect(liveAnalyzerBtn_, &QPushButton::toggled, this, &ModbusTelemetryWidget::linkageToggled);

    overflowLabel_ = new QLabel(toolbarWidget_);
    overflowLabel_->setObjectName(QStringLiteral("telemetryOverflowLabel"));
    overflowLabel_->hide();

    applyToolbarLayout(isTwoRowToolbar_);
    qobject_cast<QVBoxLayout*>(layout())->addWidget(toolbarWidget_);
}

void ModbusTelemetryWidget::applyToolbarLayout(bool twoRow) {
    if (!toolbarRow1Layout_ || !toolbarRow2Layout_) return;

    isTwoRowToolbar_ = twoRow;
    if (auto* bar = static_cast<ResponsiveBarWidget*>(toolbarWidget_)) bar->setTwoRow(twoRow);
    if (auto* row = static_cast<ResponsiveBarWidget*>(toolbarRow1Widget_)) row->setTwoRow(twoRow);

    clearLayoutItems(toolbarRow1Layout_);
    clearLayoutItems(toolbarRow2Layout_);

    if (twoRow) {
        toolbarRow1Layout_->addWidget(filterLabel_);
        toolbarRow1Layout_->addWidget(filterCombo_);
        toolbarRow1Layout_->addWidget(pollFramesBtn_);
        toolbarRow1Layout_->addWidget(autoScrollBtn_);
        toolbarRow1Layout_->addStretch(1);

        toolbarRow2Layout_->addWidget(clearBtn_);
        toolbarRow2Layout_->addWidget(exportBtn_);
        toolbarRow2Layout_->addWidget(liveAnalyzerBtn_);
        toolbarRow2Layout_->addWidget(overflowLabel_);
        toolbarRow2Layout_->addStretch(1);
        toolbarRow2Widget_->show();
    } else {
        toolbarRow2Widget_->hide();
        toolbarRow1Layout_->addWidget(filterLabel_);
        toolbarRow1Layout_->addWidget(filterCombo_);
        toolbarRow1Layout_->addWidget(pollFramesBtn_);
        toolbarRow1Layout_->addWidget(autoScrollBtn_);
        toolbarRow1Layout_->addWidget(clearBtn_);
        toolbarRow1Layout_->addWidget(exportBtn_);
        toolbarRow1Layout_->addWidget(liveAnalyzerBtn_);
        toolbarRow1Layout_->addWidget(overflowLabel_);
        toolbarRow1Layout_->addStretch(1);
    }
}

int ModbusTelemetryWidget::singleRowToolbarRequiredWidth() const {
    if (!toolbarRow1Layout_) return 560;
    const QWidget* extra = (overflowLabel_ && overflowLabel_->isVisible()) ? overflowLabel_ : nullptr;
    return requiredRowWidth(
        {filterLabel_, filterCombo_, pollFramesBtn_, autoScrollBtn_, clearBtn_, exportBtn_, liveAnalyzerBtn_, extra},
        toolbarRow1Layout_);
}

void ModbusTelemetryWidget::updateResponsiveToolbar(int availableWidth) {
    if (availableWidth <= 0) return;
    const int collapseThreshold = singleRowToolbarRequiredWidth();
    const int expandThreshold = collapseThreshold + 30;

    if (isTwoRowToolbar_ && availableWidth >= expandThreshold) {
        applyToolbarLayout(false);
    } else if (!isTwoRowToolbar_ && availableWidth < collapseThreshold) {
        applyToolbarLayout(true);
    }
}

void ModbusTelemetryWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    updateResponsiveToolbar(width());
    updateResponsiveInspectorHeader(width());
    if (tableView_ && tableView_->viewport()) {
        updateResponsiveTableColumns(tableView_->viewport()->width());
    }
}

void ModbusTelemetryWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (event) {
        updateResponsiveToolbar(event->size().width());
        updateResponsiveInspectorHeader(event->size().width());
        if (tableView_ && tableView_->viewport() && tableView_->viewport()->width() > 0) {
            updateResponsiveTableColumns(tableView_->viewport()->width());
        } else {
            updateResponsiveTableColumns(event->size().width() - 10);
        }
    }
}

bool ModbusTelemetryWidget::eventFilter(QObject* watched, QEvent* event) {
    if (tableView_ && watched == tableView_->viewport() && event && event->type() == QEvent::Resize) {
        updateResponsiveTableColumns(tableView_->viewport()->width());
    }
    return QWidget::eventFilter(watched, event);
}

void ModbusTelemetryWidget::setupMetricsRibbon() {
    metricsRibbon_ = new QWidget(this);
    metricsRibbon_->setObjectName(QStringLiteral("telemetryMetricsRibbon"));
    auto* ribbonLayout = new QHBoxLayout(metricsRibbon_);
    ribbonLayout->setContentsMargins(0, 2, 0, 2);
    ribbonLayout->setSpacing(12);

    txStatsLabel_ = new QLabel(metricsRibbon_);
    txStatsLabel_->setObjectName(QStringLiteral("telemetryTxStatsLabel"));
    ribbonLayout->addWidget(txStatsLabel_);

    rxStatsLabel_ = new QLabel(metricsRibbon_);
    rxStatsLabel_->setObjectName(QStringLiteral("telemetryRxStatsLabel"));
    ribbonLayout->addWidget(rxStatsLabel_);

    errStatsLabel_ = new QLabel(metricsRibbon_);
    errStatsLabel_->setObjectName(QStringLiteral("telemetryErrStatsLabel"));
    ribbonLayout->addWidget(errStatsLabel_);

    rttStatsLabel_ = new QLabel(metricsRibbon_);
    rttStatsLabel_->setObjectName(QStringLiteral("telemetryRttStatsLabel"));
    ribbonLayout->addWidget(rttStatsLabel_);

    ribbonLayout->addStretch(1);

    resetStatsBtn_ = new QPushButton(tr("Reset Stats"), metricsRibbon_);
    resetStatsBtn_->setObjectName(QStringLiteral("telemetryResetStatsBtn"));
    resetStatsBtn_->setToolTip(tr("Reset communication statistics (TX, RX, Error, RTT)"));
    connect(resetStatsBtn_, &QPushButton::clicked, this, &ModbusTelemetryWidget::resetMetricsRequested);
    ribbonLayout->addWidget(resetStatsBtn_);

    updateMetricsRibbon();
    qobject_cast<QVBoxLayout*>(layout())->addWidget(metricsRibbon_);
}

void ModbusTelemetryWidget::setupTableView() {
    tableModel_ = new TelemetryTableModel(this);
    proxyModel_ = new QSortFilterProxyModel(this);
    proxyModel_->setSourceModel(tableModel_);
    proxyModel_->setFilterCaseSensitivity(Qt::CaseInsensitive);

    tableView_ = new QTableView(this);
    tableView_->setModel(proxyModel_);
    tableView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView_->setSelectionMode(QAbstractItemView::SingleSelection);
    tableView_->setAlternatingRowColors(true);
    tableView_->verticalHeader()->setVisible(false);
    tableView_->horizontalHeader()->setStretchLastSection(false);

    auto* hHeader = tableView_->horizontalHeader();
    hHeader->setMinimumSectionSize(32);
    for (int col = 0; col < TelemetryTableModel::ColumnCount; ++col) {
        hHeader->setSectionResizeMode(col, QHeaderView::Interactive);
    }
    tableView_->viewport()->installEventFilter(this);

    tableView_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    connect(tableView_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &ModbusTelemetryWidget::onSelectionChanged);

    auto* vBar = tableView_->verticalScrollBar();
    connect(vBar, &QScrollBar::valueChanged, this, [this, vBar](int value) {
        if (value < vBar->maximum() - 2) {
            if (autoScroll_) {
                autoScroll_ = false;
                if (autoScrollBtn_) {
                    autoScrollBtn_->setChecked(false);
                }
            }
        }
    });

    connect(tableView_, &QTableView::doubleClicked, this, [this](const QModelIndex&) {
        onInspectInAnalyzerClicked();
    });

    tableView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tableView_, &QTableView::customContextMenuRequested,
            this, &ModbusTelemetryWidget::onTableContextMenuRequested);

    splitter_->addWidget(tableView_);
    updateResponsiveTableColumns(width() > 0 ? width() - 10 : 320);
}

void ModbusTelemetryWidget::updateResponsiveTableColumns(int viewportWidth) {
    if (!tableView_ || !tableModel_ || viewportWidth <= 0) return;
    auto* hHeader = tableView_->horizontalHeader();
    if (!hHeader) return;

    const bool compact = (viewportWidth < 460);
    tableModel_->setCompactHeaders(compact);

    const QFontMetrics fm = hHeader->fontMetrics();
    auto headerMin = [&](int col, int pad) {
        const QString title = tableModel_->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
        return std::max(34, fm.horizontalAdvance(title) + pad);
    };

    const int minTime = std::max(headerMin(TelemetryTableModel::ColTimestamp, 14), compact ? 52 : 96);
    const int minDir = headerMin(TelemetryTableModel::ColDirection, 14);
    const int minLen = headerMin(TelemetryTableModel::ColLength, 14);
    const int minStatus = headerMin(TelemetryTableModel::ColStatus, 14);

    int wTime = std::clamp(qRound(viewportWidth * (compact ? 0.21 : 0.18)), minTime, compact ? 92 : 140);
    int wDir = std::clamp(qRound(viewportWidth * (compact ? 0.11 : 0.10)), minDir, compact ? 50 : 84);
    int wLen = std::clamp(qRound(viewportWidth * (compact ? 0.11 : 0.09)), minLen, compact ? 50 : 74);
    int wStatus = std::clamp(qRound(viewportWidth * (compact ? 0.18 : 0.15)), minStatus, compact ? 84 : 124);

    const int minPayload = compact ? 88 : 160;
    const int overflow = (wTime + wDir + wLen + wStatus + minPayload) - viewportWidth;
    if (overflow > 0) {
        wStatus = std::max(minStatus, wStatus - overflow / 2);
        wTime = std::max(minTime, wTime - (overflow - overflow / 2));
    }
    const int wPayload = std::max(40, viewportWidth - (wTime + wDir + wLen + wStatus));

    tableView_->setColumnWidth(TelemetryTableModel::ColTimestamp, wTime);
    tableView_->setColumnWidth(TelemetryTableModel::ColDirection, wDir);
    tableView_->setColumnWidth(TelemetryTableModel::ColLength, wLen);
    tableView_->setColumnWidth(TelemetryTableModel::ColPayload, wPayload);
    tableView_->setColumnWidth(TelemetryTableModel::ColStatus, wStatus);
}

void ModbusTelemetryWidget::setupInspector() {
    auto* container = new QWidget(this);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    inspectorHeaderWidget_ = new ResponsiveBarWidget(container);
    inspectorHeaderWidget_->setObjectName(QStringLiteral("inspectorHeaderWidget"));
    inspectorHeaderLayout_ = new QVBoxLayout(inspectorHeaderWidget_);
    inspectorHeaderLayout_->setContentsMargins(2, 2, 2, 2);
    inspectorHeaderLayout_->setSpacing(4);

    inspectorHeaderRow1Widget_ = makeCompactRow(inspectorHeaderWidget_, QString(), inspectorHeaderRow1Layout_, true);
    inspectorHeaderRow2Widget_ = makeCompactRow(inspectorHeaderWidget_, QString(), inspectorHeaderRow2Layout_);

    inspectorHeaderLayout_->addWidget(inspectorHeaderRow1Widget_);
    inspectorHeaderLayout_->addWidget(inspectorHeaderRow2Widget_);

    inspectorHeaderLabel_ = new QLabel(tr("Frame Details"), inspectorHeaderWidget_);
    inspectorHeaderLabel_->setStyleSheet(QStringLiteral("font-weight: bold; background-color: palette(alternate-base); padding: 2px;"));

    decodeLabel_ = new QLabel(tr("Decode:"), inspectorHeaderWidget_);
    decodeTypeCombo_ = makeFixedCombo(inspectorHeaderWidget_, QStringLiteral("inspectorDecodeTypeCombo"));
    for (const auto& [name, type] : std::initializer_list<std::pair<const char*, ::modbus::analyzer::RegisterDataType>>{
             {"UInt16", ::modbus::analyzer::RegisterDataType::UInt16},
             {"Int16", ::modbus::analyzer::RegisterDataType::Int16},
             {"UInt32", ::modbus::analyzer::RegisterDataType::UInt32},
             {"Int32", ::modbus::analyzer::RegisterDataType::Int32},
             {"Float32", ::modbus::analyzer::RegisterDataType::Float32},
             {"Float64", ::modbus::analyzer::RegisterDataType::Float64}}) {
        decodeTypeCombo_->addItem(QString::fromLatin1(name), static_cast<int>(type));
    }

    orderLabel_ = new QLabel(tr("Order:"), inspectorHeaderWidget_);
    orderCombo_ = makeFixedCombo(inspectorHeaderWidget_, QStringLiteral("inspectorOrderCombo"));
    for (const auto& [name, order] : std::initializer_list<std::pair<const char*, ::modbus::base::RegisterOrder>>{
             {"ABCD", ::modbus::base::RegisterOrder::ABCD},
             {"CDAB", ::modbus::base::RegisterOrder::CDAB},
             {"BADC", ::modbus::base::RegisterOrder::BADC},
             {"DCBA", ::modbus::base::RegisterOrder::DCBA}}) {
        orderCombo_->addItem(QString::fromLatin1(name), static_cast<int>(order));
    }

    connect(decodeTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusTelemetryWidget::onDecodeConfigChanged);
    connect(orderCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusTelemetryWidget::onDecodeConfigChanged);

    inspectInAnalyzerBtn_ = new QPushButton(tr("Inspect in Analyzer ↗"), inspectorHeaderWidget_);
    inspectInAnalyzerBtn_->setObjectName(QStringLiteral("telemetryInspectInAnalyzerBtn"));
    inspectInAnalyzerBtn_->setEnabled(false);
    inspectInAnalyzerBtn_->setToolTip(tr("Send the selected frame payload to Frame Analyzer for deep parsing"));
    connect(inspectInAnalyzerBtn_, &QPushButton::clicked, this, &ModbusTelemetryWidget::onInspectInAnalyzerClicked);

    applyInspectorHeaderLayout(false);
    layout->addWidget(inspectorHeaderWidget_);

    inspectorDetailsText_ = new QTextEdit(container);
    inspectorDetailsText_->setReadOnly(true);
    inspectorDetailsText_->setLineWrapMode(QTextEdit::NoWrap);
    inspectorDetailsText_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    inspectorDetailsText_->setPlaceholderText(tr("Select a frame to inspect details"));
    layout->addWidget(inspectorDetailsText_, 1);

    splitter_->addWidget(container);
}

void ModbusTelemetryWidget::applyInspectorHeaderLayout(bool twoRow) {
    if (!inspectorHeaderRow1Layout_ || !inspectorHeaderRow2Layout_) return;
    isTwoRowInspectorHeader_ = twoRow;
    if (auto* bar = static_cast<ResponsiveBarWidget*>(inspectorHeaderWidget_)) bar->setTwoRow(twoRow);
    if (auto* row = static_cast<ResponsiveBarWidget*>(inspectorHeaderRow1Widget_)) row->setTwoRow(twoRow);
    clearLayoutItems(inspectorHeaderRow1Layout_);
    clearLayoutItems(inspectorHeaderRow2Layout_);

    if (twoRow) {
        inspectorHeaderRow1Layout_->addWidget(inspectorHeaderLabel_);
        inspectorHeaderRow1Layout_->addStretch(1);
        inspectorHeaderRow1Layout_->addWidget(inspectInAnalyzerBtn_);
        inspectorHeaderRow2Layout_->addWidget(decodeLabel_);
        inspectorHeaderRow2Layout_->addWidget(decodeTypeCombo_);
        inspectorHeaderRow2Layout_->addWidget(orderLabel_);
        inspectorHeaderRow2Layout_->addWidget(orderCombo_);
        inspectorHeaderRow2Layout_->addStretch(1);
        inspectorHeaderRow2Widget_->show();
    } else {
        inspectorHeaderRow2Widget_->hide();
        inspectorHeaderRow1Layout_->addWidget(inspectorHeaderLabel_);
        inspectorHeaderRow1Layout_->addWidget(decodeLabel_);
        inspectorHeaderRow1Layout_->addWidget(decodeTypeCombo_);
        inspectorHeaderRow1Layout_->addWidget(orderLabel_);
        inspectorHeaderRow1Layout_->addWidget(orderCombo_);
        inspectorHeaderRow1Layout_->addStretch(1);
        inspectorHeaderRow1Layout_->addWidget(inspectInAnalyzerBtn_);
    }
}

int ModbusTelemetryWidget::singleRowInspectorHeaderRequiredWidth() const {
    if (!inspectorHeaderRow1Layout_) return 480;
    return requiredRowWidth(
        {inspectorHeaderLabel_, decodeLabel_, decodeTypeCombo_, orderLabel_, orderCombo_, inspectInAnalyzerBtn_},
        inspectorHeaderRow1Layout_);
}

void ModbusTelemetryWidget::updateResponsiveInspectorHeader(int availableWidth) {
    if (availableWidth <= 0) return;
    const int collapseThreshold = singleRowInspectorHeaderRequiredWidth();
    const int expandThreshold = collapseThreshold + 30;

    if (isTwoRowInspectorHeader_ && availableWidth >= expandThreshold) {
        applyInspectorHeaderLayout(false);
    } else if (!isTwoRowInspectorHeader_ && availableWidth < collapseThreshold) {
        applyInspectorHeaderLayout(true);
    }
}

void ModbusTelemetryWidget::setMetadataMap(const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& meta) {
    metadataByAddress_ = meta;
    const auto* selModel = tableView_ ? tableView_->selectionModel() : nullptr;
    if (selModel && selModel->hasSelection() && proxyModel_ && tableModel_) {
        const auto indexes = selModel->selectedRows();
        if (!indexes.isEmpty()) {
            const int sourceRow = proxyModel_->mapToSource(indexes.first()).row();
            updateInspectorContent(tableModel_->rowAt(sourceRow));
        }
    }
}

void ModbusTelemetryWidget::setDecodeType(::modbus::analyzer::RegisterDataType type) {
    currentDataType_ = type;
    if (decodeTypeCombo_) {
        const int idx = decodeTypeCombo_->findData(static_cast<int>(type));
        if (idx >= 0 && decodeTypeCombo_->currentIndex() != idx) {
            decodeTypeCombo_->setCurrentIndex(idx);
        }
    }
}

void ModbusTelemetryWidget::setRegisterOrder(::modbus::base::RegisterOrder order) {
    currentOrder_ = order;
    if (orderCombo_) {
        const int idx = orderCombo_->findData(static_cast<int>(order));
        if (idx >= 0 && orderCombo_->currentIndex() != idx) {
            orderCombo_->setCurrentIndex(idx);
        }
    }
}

void ModbusTelemetryWidget::applyDecodeCapability(const ::modbus::analyzer::value_formatter::FrameDecodeEvaluation& eval) {
    if (!decodeTypeCombo_ || !orderCombo_) return;

    decodeTypeCombo_->setEnabled(eval.enableDecodeCombo);
    orderCombo_->setEnabled(eval.enableOrderCombo);

    if (eval.capability == ::modbus::analyzer::value_formatter::FrameDecodeCapability::SingleRegister) {
        if (currentDataType_ != ::modbus::analyzer::RegisterDataType::UInt16 &&
            currentDataType_ != ::modbus::analyzer::RegisterDataType::Int16) {
            setDecodeType(::modbus::analyzer::RegisterDataType::UInt16);
        }
        if (auto* model = qobject_cast<QStandardItemModel*>(decodeTypeCombo_->model())) {
            for (int i = 0; i < decodeTypeCombo_->count(); ++i) {
                const auto t = static_cast<::modbus::analyzer::RegisterDataType>(decodeTypeCombo_->itemData(i).toInt());
                const bool is16 = (t == ::modbus::analyzer::RegisterDataType::UInt16 || t == ::modbus::analyzer::RegisterDataType::Int16);
                if (auto* item = model->item(i)) {
                    item->setEnabled(is16);
                }
            }
        }
        decodeTypeCombo_->setToolTip(tr("16-bit scalar register"));
        orderCombo_->setToolTip(eval.capabilityHint);
    } else if (eval.capability == ::modbus::analyzer::value_formatter::FrameDecodeCapability::FullRegisters) {
        if (auto* model = qobject_cast<QStandardItemModel*>(decodeTypeCombo_->model())) {
            for (int i = 0; i < decodeTypeCombo_->count(); ++i) {
                if (auto* item = model->item(i)) {
                    item->setEnabled(true);
                }
            }
        }
        decodeTypeCombo_->setToolTip(tr("Target register data representation type"));
        orderCombo_->setToolTip(tr("Multi-word byte/word ordering convention"));
    } else {
        decodeTypeCombo_->setToolTip(eval.capabilityHint);
        orderCombo_->setToolTip(eval.capabilityHint);
    }
}

void ModbusTelemetryWidget::onDecodeConfigChanged() {
    if (decodeTypeCombo_) {
        currentDataType_ = static_cast<::modbus::analyzer::RegisterDataType>(
            decodeTypeCombo_->currentData().toInt());
    }
    if (orderCombo_) {
        currentOrder_ = static_cast<::modbus::base::RegisterOrder>(
            orderCombo_->currentData().toInt());
    }
    const auto* selModel = tableView_ ? tableView_->selectionModel() : nullptr;
    if (selModel && selModel->hasSelection() && proxyModel_ && tableModel_) {
        const auto indexes = selModel->selectedRows();
        if (!indexes.isEmpty()) {
            const int sourceRow = proxyModel_->mapToSource(indexes.first()).row();
            updateInspectorContent(tableModel_->rowAt(sourceRow));
        }
    }
}

const TelemetryRowView* ModbusTelemetryWidget::selectedTelemetryRow() const noexcept {
    if (!tableView_ || !proxyModel_ || !tableModel_) {
        return nullptr;
    }
    const auto* selModel = tableView_->selectionModel();
    if (!selModel) {
        return nullptr;
    }
    const auto indexes = selModel->selectedRows();
    if (indexes.isEmpty()) {
        return nullptr;
    }
    const int sourceRow = proxyModel_->mapToSource(indexes.first()).row();
    return tableModel_->rowAt(sourceRow);
}

void ModbusTelemetryWidget::onInspectInAnalyzerClicked() {
    const TelemetryRowView* row = selectedTelemetryRow();
    if (!row || row->event.payload.isEmpty()) {
        return;
    }
    const QString hexStr = row->event.payload.toHex(' ').toUpper();
    emit inspectInAnalyzerRequested(hexStr);
}

void ModbusTelemetryWidget::appendTrafficEvent(const ::ui::common::TrafficEvent& event) {
    if (pendingEvents_.size() >= kMaxPendingEvents) {
        const int overflowDrop = pendingEvents_.size() - kMaxPendingEvents + 1;
        for (int i = 0; i < overflowDrop; ++i) {
            pendingEvents_.removeFirst();
        }
        droppedEventsCount_ += overflowDrop;
        overflowLabel_->setText(tr("Queue overflow: %1 dropped").arg(droppedEventsCount_));
        overflowLabel_->show();
    }
    pendingEvents_.append(event);
    if (batchTimer_ && !batchTimer_->isActive()) {
        batchTimer_->start();
    }
}

void ModbusTelemetryWidget::processBatchTimeout() {
    if (pendingEvents_.isEmpty()) {
        if (batchTimer_ && batchTimer_->isActive()) {
            batchTimer_->stop();
        }
        return;
    }

    const int takeCount = std::min(static_cast<int>(pendingEvents_.size()), kMaxBatchSize);
    QList<TelemetryRowView> rowsToAdd;
    rowsToAdd.reserve(takeCount);

    for (int i = 0; i < takeCount; ++i) {
        const auto event = pendingEvents_.takeFirst();
        TelemetryRowView row;
        row.rowId = tableModel_->nextRowId();
        row.event = event;
        if (!event.payload.isEmpty()) {
            row.parseResult = ::modbus::parser::parse(event.payload, currentProtocol_);
        }
        deriveRowStatus(row);
        rowsToAdd.append(row);
    }

    tableModel_->appendRows(rowsToAdd);
    if (autoScroll_) {
        tableView_->scrollToBottom();
    }
    if (pendingEvents_.isEmpty() && batchTimer_ && batchTimer_->isActive()) {
        batchTimer_->stop();
    }
}

void ModbusTelemetryWidget::setProtocolType(::modbus::parser::ProtocolType protocol) noexcept {
    currentProtocol_ = protocol;
    if (tableModel_) {
        tableModel_->setProtocolType(protocol);
    }
}

void ModbusTelemetryWidget::updateMetrics(int tx, int rx, int err, int rttMs) {
    txCount_ = tx;
    rxCount_ = rx;
    errCount_ = err;
    rttMs_ = rttMs;
    updateMetricsRibbon();
}

void ModbusTelemetryWidget::applyThemeStyles() {
    const QPalette& pal = palette();
    const QString errHex = ui::common::theme_ui::errorTextColor(pal).name(QColor::HexRgb);
    const QString infoHex = ui::common::theme_ui::infoTextColor(pal).name(QColor::HexRgb);
    const QString successHex = ui::common::theme_ui::successTextColor(pal).name(QColor::HexRgb);
    const QString mutedHex = ui::common::theme_ui::mutedTextColor(pal).name(QColor::HexRgb);

    if (overflowLabel_) {
        overflowLabel_->setStyleSheet(QStringLiteral("color: %1; font-weight: bold;").arg(errHex));
    }
    if (txStatsLabel_) {
        txStatsLabel_->setStyleSheet(QStringLiteral("color: %1; font-weight: bold; font-family: monospace;").arg(infoHex));
    }
    if (rxStatsLabel_) {
        rxStatsLabel_->setStyleSheet(QStringLiteral("color: %1; font-weight: bold; font-family: monospace;").arg(successHex));
    }
    if (rttStatsLabel_) {
        rttStatsLabel_->setStyleSheet(QStringLiteral("color: %1; font-family: monospace;").arg(mutedHex));
    }
    if (tableModel_) tableModel_->setDarkMode(ui::common::theme_ui::isDarkPalette(pal));
    updateMetricsRibbon();
}

void ModbusTelemetryWidget::updateMetricsRibbon() {
    const QPalette& pal = palette();
    const QString errHex = ui::common::theme_ui::errorTextColor(pal).name(QColor::HexRgb);
    const QString mutedHex = ui::common::theme_ui::mutedTextColor(pal).name(QColor::HexRgb);
    if (txStatsLabel_) txStatsLabel_->setText(tr("TX: %1").arg(txCount_));
    if (rxStatsLabel_) rxStatsLabel_->setText(tr("RX: %1").arg(rxCount_));
    if (errStatsLabel_) {
        errStatsLabel_->setText(tr("ERR: %1").arg(errCount_));
        errStatsLabel_->setStyleSheet(errCount_ > 0
            ? QStringLiteral("color: %1; font-weight: bold; font-family: monospace;").arg(errHex)
            : QStringLiteral("color: %1; font-family: monospace;").arg(mutedHex));
    }
    if (rttStatsLabel_) rttStatsLabel_->setText(rttMs_ > 0 ? tr("RTT: %1 ms").arg(rttMs_) : tr("RTT: --"));
}

void ModbusTelemetryWidget::setLinkageState(bool active) {
    if (liveAnalyzerBtn_ && liveAnalyzerBtn_->isChecked() != active) liveAnalyzerBtn_->setChecked(active);
}

bool ModbusTelemetryWidget::isLinkageActive() const noexcept {
    return liveAnalyzerBtn_ && liveAnalyzerBtn_->isChecked();
}

void ModbusTelemetryWidget::setAutoScrollEnabled(bool enabled) {
    autoScroll_ = enabled;
    if (autoScrollBtn_ && autoScrollBtn_->isChecked() != enabled) autoScrollBtn_->setChecked(enabled);
    if (enabled && tableView_) tableView_->scrollToBottom();
}

void ModbusTelemetryWidget::clear() {
    pendingEvents_.clear();
    if (batchTimer_ && batchTimer_->isActive()) {
        batchTimer_->stop();
    }
    droppedEventsCount_ = 0;
    overflowLabel_->hide();
    tableModel_->clear();
    inspectorDetailsText_->clear();
    inspectorHeaderLabel_->setText(tr("Frame Details"));
    if (inspectInAnalyzerBtn_) {
        inspectInAnalyzerBtn_->setEnabled(false);
    }
    ::modbus::analyzer::value_formatter::FrameDecodeEvaluation noEval;
    noEval.capabilityHint = tr("Select a frame to inspect details");
    applyDecodeCapability(noEval);
}

void ModbusTelemetryWidget::onSelectionChanged() {
    const auto indexes = tableView_->selectionModel()->selectedRows();
    if (indexes.isEmpty()) {
        ::modbus::analyzer::value_formatter::FrameDecodeEvaluation noEval;
        noEval.capabilityHint = tr("Select a frame to inspect details");
        applyDecodeCapability(noEval);
        updateInspectorContent(nullptr);
        if (inspectInAnalyzerBtn_) {
            inspectInAnalyzerBtn_->setEnabled(false);
        }
        return;
    }
    const int sourceRow = proxyModel_->mapToSource(indexes.first()).row();
    const TelemetryRowView* row = tableModel_->rowAt(sourceRow);
    if (!row) {
        updateInspectorContent(nullptr);
        return;
    }

    const bool isTx = (row->event.direction == ::ui::common::TrafficDirection::Tx);
    const auto eval = ::modbus::analyzer::value_formatter::evaluateFrameDecodeCapability(row->parseResult, isTx);
    applyDecodeCapability(eval);
    updateInspectorContent(row);

    const bool hasPayload = (!row->event.payload.isEmpty());
    if (inspectInAnalyzerBtn_) {
        inspectInAnalyzerBtn_->setEnabled(hasPayload);
    }
}

QString ModbusTelemetryWidget::inspectorDetailsText() const noexcept {
    return inspectorDetailsText_ ? inspectorDetailsText_->toPlainText() : QString();
}

QString ModbusTelemetryWidget::formatInspectorDetails(
    const ::modbus::parser::ParseResult& pr,
    int aduLength,
    bool isTx,
    ::modbus::analyzer::RegisterDataType type,
    ::modbus::base::RegisterOrder order,
    const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& metadata,
    const QByteArray& rawPayload) const {

    QString details;
    QTextStream out(&details);

    // 1. In-place decoded values / semantic summary at top
    const auto eval = ::modbus::analyzer::value_formatter::evaluateFrameDecodeCapability(pr, isTx);
    const QString decodedSummary = ::modbus::analyzer::value_formatter::formatDecodedSummary(
        pr, eval, type, order, metadata);
    if (!decodedSummary.isEmpty()) {
        out << tr("--- Decoded Values (%1 / %2) ---")
                   .arg(::modbus::analyzer::registerDataTypeToString(type),
                        QString::fromLatin1(::modbus::base::registerOrderToString(order)))
            << "\n" << decodedSummary << "\n\n";
    }

    // 2. Frame structure details
    out << tr("--- Frame Structure ---\n");
    const auto fcHex = QString::number(static_cast<int>(pr.functionCode), 16).rightJustified(2, QLatin1Char('0')).toUpper();
    const auto fcName = QString::fromLatin1(::modbus::base::function_traits::functionCodeName(pr.functionCode));

    if (pr.protocol == ::modbus::parser::ProtocolType::Tcp) {
        const auto tidHex = QString::number(pr.transactionId, 16).rightJustified(4, QLatin1Char('0')).toUpper();
        const auto pidHex = QString::number(pr.protocolId, 16).rightJustified(4, QLatin1Char('0')).toUpper();
        out << tr("[TID: 0x%1]  [PID: 0x%2]  [MBAP Len: %3 B]  [UID: %4]  [FC: 0x%5 (%6)]\n")
                   .arg(tidHex, pidHex).arg(pr.length).arg(pr.slaveId).arg(fcHex, fcName);
    } else {
        out << tr("[Slave: %1]  [ADU Len: %2 B]  [FC: 0x%3 (%4)]\n")
                   .arg(pr.slaveId).arg(aduLength).arg(fcHex, fcName);
        if (pr.protocol == ::modbus::parser::ProtocolType::Ascii && !rawPayload.isEmpty()) {
            out << tr("[ASCII Frame: %1]\n")
                       .arg(TelemetryTableModel::formatPayloadForDisplay(rawPayload, pr.protocol));
        }
    }

    if (pr.isException) {
        const auto exHex = QString::number(static_cast<int>(pr.exceptionCode), 16).rightJustified(2, QLatin1Char('0')).toUpper();
        const auto exName = QString::fromLatin1(::modbus::base::function_traits::exceptionCodeName(pr.exceptionCode));
        out << tr("[Exception Code: 0x%1 (%2)]\n").arg(exHex, exName);
    } else if (!pr.dataItems.isEmpty()) {
        for (int i = 0; i < pr.dataItems.size(); ++i) {
            const QString item = QStringLiteral("[+%1] %2")
                .arg(i, 2, 10, QLatin1Char('0'))
                .arg(pr.dataItems[i].value.toString())
                .leftJustified(18, QLatin1Char(' '));
            out << item;
            if ((i + 1) % 4 == 0 || i + 1 == pr.dataItems.size()) {
                out << QLatin1Char('\n');
            }
        }
    } else if (!pr.isValid && !pr.error.isEmpty()) {
        out << tr("[Error: %1]\n").arg(pr.error);
    }
    return details;
}

void ModbusTelemetryWidget::updateInspectorContent(const TelemetryRowView* row) {
    if (!row) {
        inspectorHeaderLabel_->setText(tr("Frame Details"));
        inspectorDetailsText_->clear();
        return;
    }

    if (row->event.direction == ::ui::common::TrafficDirection::None) {
        inspectorHeaderLabel_->setText(tr("[SYS] %1").arg(
            row->event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz"))));
        inspectorDetailsText_->setPlainText(row->event.summary);
        return;
    }

    const bool isTx = (row->event.direction == ::ui::common::TrafficDirection::Tx);
    const auto dirStr = isTx ? QStringLiteral("TX") : QStringLiteral("RX");
    const QString statusStr = TelemetryTableModel::displayStatusText(*row);
    inspectorHeaderLabel_->setText(tr("[#%1] %2 | %3 | %4 bytes | %5")
                         .arg(row->rowId)
                         .arg(dirStr)
                         .arg(row->event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz")))
                         .arg(row->event.payload.size())
                         .arg(statusStr));

    inspectorDetailsText_->setPlainText(formatInspectorDetails(
        row->parseResult,
        row->event.payload.size(),
        isTx,
        currentDataType_,
        currentOrder_,
        metadataByAddress_,
        row->event.payload));
}

void ModbusTelemetryWidget::onFilterChanged(int index) {
    struct FilterRule { int role; int col; const char* pattern; bool regex; };
    static constexpr FilterRule kRules[] = {
        {Qt::DisplayRole, -1, "", false},
        {Qt::DisplayRole, TelemetryTableModel::ColDirection, "TX", false},
        {Qt::DisplayRole, TelemetryTableModel::ColDirection, "RX", false},
        {Qt::DisplayRole, TelemetryTableModel::ColDirection, "SYS", false},
        {TelemetryTableModel::StatusCategoryRole, TelemetryTableModel::ColStatus, "^(Error|Warning)$", true},
        {TelemetryTableModel::StatusCategoryRole, TelemetryTableModel::ColStatus, "Error", false},
        {TelemetryTableModel::StatusCategoryRole, TelemetryTableModel::ColStatus, "Warning", false},
    };
    if (index < 0 || index >= static_cast<int>(std::size(kRules))) return;
    const auto& r = kRules[index];
    proxyModel_->setFilterRole(r.role);
    proxyModel_->setFilterKeyColumn(r.col);
    if (r.regex) {
        proxyModel_->setFilterRegularExpression(QString::fromLatin1(r.pattern));
    } else {
        proxyModel_->setFilterFixedString(QString::fromLatin1(r.pattern));
    }
}

QStringList ModbusTelemetryWidget::buildCsvLines() const {
    using ::modbus::analyzer::exporter::escapeCsvValue;
    QStringList lines;
    lines.reserve(tableModel_->rowCount() + 1);
    lines.append(QStringLiteral("RowId,Timestamp,Direction,Length,PayloadHex,Status"));
    for (int i = 0; i < tableModel_->rowCount(); ++i) {
        const auto* r = tableModel_->rowAt(i);
        if (!r) continue;
        const QString payloadOrSummary =
            (r->event.direction == ::ui::common::TrafficDirection::None || r->event.payload.isEmpty())
                ? r->event.summary
                : TelemetryTableModel::formatPayloadForDisplay(r->event.payload, currentProtocol_);
        lines.append(QStringLiteral("%1,%2,%3,%4,%5,%6")
                         .arg(r->rowId)
                         .arg(escapeCsvValue(r->event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz"))))
                         .arg(directionLabel(r->event.direction))
                         .arg(r->event.payload.size())
                         .arg(escapeCsvValue(payloadOrSummary))
                         .arg(escapeCsvValue(TelemetryTableModel::displayStatusText(*r))));
    }
    return lines;
}

bool ModbusTelemetryWidget::exportJsonToFile(const QString& filePath, QString* error) const {
    QJsonArray arr;
    for (int i = 0; i < tableModel_->rowCount(); ++i) {
        const auto* r = tableModel_->rowAt(i);
        if (!r) continue;
        QJsonObject obj;
        obj[QStringLiteral("id")] = static_cast<qint64>(r->rowId);
        obj[QStringLiteral("timestamp")] = r->event.timestamp.toLocalTime().toString(Qt::ISODateWithMs);
        obj[QStringLiteral("direction")] = directionLabel(r->event.direction);
        obj[QStringLiteral("payloadHex")] = QString::fromLatin1(r->event.payload.toHex());
        if (currentProtocol_ == ::modbus::parser::ProtocolType::Ascii && !r->event.payload.isEmpty()) {
            obj[QStringLiteral("payloadAscii")] = TelemetryTableModel::formatPayloadForDisplay(
                r->event.payload, currentProtocol_);
        }
        obj[QStringLiteral("status")] = TelemetryTableModel::displayStatusText(*r);
        arr.append(obj);
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray payload = QJsonDocument(arr).toJson();
    if (file.write(payload) != payload.size() || file.error() != QFileDevice::NoError) {
        if (error) *error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

bool ModbusTelemetryWidget::exportToFile(const QString& filePath, QString* error) const {
    if (filePath.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
        return exportJsonToFile(filePath, error);
    }
    return ::ui::common::exportLinesToFile(filePath, buildCsvLines(), error);
}

void ModbusTelemetryWidget::onExportClicked() {
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("Export Traffic Log"), QString(),
        tr("CSV Files (*.csv);;JSON Files (*.json)"));
    if (filePath.isEmpty()) return;
    QString errorMsg;
    if (!exportToFile(filePath, &errorMsg)) {
        QMessageBox::warning(this, tr("Export Failed"),
                             tr("Failed to export traffic log: %1").arg(errorMsg));
    }
}

QString ModbusTelemetryWidget::formatRowTextForCopy(const TelemetryRowView& row) {
    const QString localTime = row.event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz"));
    const QString statusStr = TelemetryTableModel::displayStatusText(row);
    if (row.event.direction == ::ui::common::TrafficDirection::None) {
        return QStringLiteral("[%1] %2 | %3 | %4")
            .arg(localTime)
            .arg(directionLabel(row.event.direction))
            .arg(statusStr)
            .arg(row.event.summary);
    }
    const auto protocol = row.parseResult.protocol;
    const QString payloadText = TelemetryTableModel::formatPayloadForDisplay(
        row.event.payload,
        protocol == ::modbus::parser::ProtocolType::Ascii
            ? ::modbus::parser::ProtocolType::Ascii
            : ::modbus::parser::ProtocolType::Rtu);
    return QStringLiteral("[%1] %2 | %3 | %4 bytes\n%5")
        .arg(localTime)
        .arg(directionLabel(row.event.direction))
        .arg(statusStr)
        .arg(row.event.payload.size())
        .arg(payloadText);
}

::modbus::parser::ProtocolType ModbusTelemetryWidget::effectiveRowProtocol(const TelemetryRowView* row) const noexcept {
    if (row && row->parseResult.protocol != ::modbus::parser::ProtocolType::Unknown) {
        return row->parseResult.protocol;
    }
    return currentProtocol_;
}

void ModbusTelemetryWidget::onCopySelectedRow() {
    const TelemetryRowView* row = selectedTelemetryRow();
    if (!row) {
        return;
    }

    const QString text = formatRowTextForCopy(*row);
    QGuiApplication::clipboard()->setText(text);
    emit rowCopied(text);
}

void ModbusTelemetryWidget::onCopySelectedPayload() {
    const TelemetryRowView* row = selectedTelemetryRow();
    if (!row || row->event.payload.isEmpty()) {
        return;
    }
    const QString payloadText = TelemetryTableModel::formatPayloadForDisplay(
        row->event.payload,
        effectiveRowProtocol(row) == ::modbus::parser::ProtocolType::Ascii
            ? ::modbus::parser::ProtocolType::Ascii
            : ::modbus::parser::ProtocolType::Rtu);
    QGuiApplication::clipboard()->setText(payloadText);
    emit payloadCopied(payloadText);
}

void ModbusTelemetryWidget::populateTableContextMenu(QMenu* menu) {
    if (!menu) {
        return;
    }
    const TelemetryRowView* row = selectedTelemetryRow();
    const bool hasPayload = (row != nullptr && !row->event.payload.isEmpty());
    const QString copyPayloadLabel = (effectiveRowProtocol(row) == ::modbus::parser::ProtocolType::Ascii)
        ? tr("Copy Payload (ASCII)")
        : tr("Copy Payload (HEX)");

    auto* copyPayloadAction = menu->addAction(copyPayloadLabel, this, &ModbusTelemetryWidget::onCopySelectedPayload);
    copyPayloadAction->setObjectName(QStringLiteral("telemetryActionCopyPayload"));
    copyPayloadAction->setEnabled(hasPayload);

    auto* copyRowAction = menu->addAction(tr("Copy Row Details"), this, &ModbusTelemetryWidget::onCopySelectedRow);
    copyRowAction->setObjectName(QStringLiteral("telemetryActionCopyRow"));
    copyRowAction->setEnabled(row != nullptr);

    menu->addSeparator();

    auto* inspectAction = menu->addAction(tr("Inspect in Analyzer"), this, &ModbusTelemetryWidget::onInspectInAnalyzerClicked);
    inspectAction->setObjectName(QStringLiteral("telemetryActionInspectInAnalyzer"));
    inspectAction->setEnabled(hasPayload);
}

void ModbusTelemetryWidget::onTableContextMenuRequested(const QPoint& pos) {
    if (!tableView_ || !tableView_->viewport()) {
        return;
    }
    const QModelIndex idx = tableView_->indexAt(pos);
    if (idx.isValid()) {
        tableView_->selectRow(idx.row());
    }
    if (!selectedTelemetryRow()) {
        return;
    }
    QMenu menu(this);
    populateTableContextMenu(&menu);
    if (!menu.isEmpty()) {
        menu.exec(tableView_->viewport()->mapToGlobal(pos));
    }
}

void ModbusTelemetryWidget::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_L && (event->modifiers() & Qt::ControlModifier)) {
        clear();
        event->accept();
    } else if (event->key() == Qt::Key_Space) {
        setAutoScrollEnabled(!autoScroll_);
        event->accept();
    } else if (event->matches(QKeySequence::Copy)) {
        onCopySelectedRow();
        event->accept();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void ModbusTelemetryWidget::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) retranslateUi();
    else if (event->type() == QEvent::PaletteChange) applyThemeStyles();
    QWidget::changeEvent(event);
}

void ModbusTelemetryWidget::retranslateToolbarUi() {
    auto applyBtn = [](QPushButton* btn, const QString& text, const QString& tip) {
        if (!btn) return;
        btn->setText(text);
        btn->setToolTip(tip);
    };
    if (filterLabel_) filterLabel_->setText(tr("Filter:"));
    if (filterCombo_) {
        const int cur = filterCombo_->currentIndex();
        const QStringList labels = {tr("All"), tr("TX"), tr("RX"), tr("SYS"), tr("Err & Warn"), tr("Errors"), tr("Warnings")};
        for (int i = 0; i < labels.size() && i < filterCombo_->count(); ++i) {
            filterCombo_->setItemText(i, labels.at(i));
        }
        filterCombo_->setCurrentIndex(cur);
        filterCombo_->setToolTip(tr("Filter traffic log by direction or event severity"));
    }
    applyBtn(pollFramesBtn_, tr("Poll Frames"),
             tr("Sample 1 in %1 polling request/response frame pairs in traffic log; manual requests are always logged in full")
                 .arg(config::Ui::kPollFrameSampleRate));
    applyBtn(autoScrollBtn_, tr("Auto-Scroll"), tr("Automatically scroll to latest traffic log entry"));
    applyBtn(clearBtn_, tr("Clear"), tr("Clear all captured traffic log entries (Ctrl+L)"));
    applyBtn(exportBtn_, tr("Export Log..."), tr("Export all captured TX/RX frames and system log entries to CSV or JSON"));
    applyBtn(liveAnalyzerBtn_, tr("Live → Analyzer"), tr("Stream received responses directly to Frame Analyzer in real time"));
    applyBtn(resetStatsBtn_, tr("Reset Stats"), tr("Reset communication statistics (TX, RX, Error, RTT)"));
}

void ModbusTelemetryWidget::retranslateInspectorUi() {
    if (inspectInAnalyzerBtn_) {
        inspectInAnalyzerBtn_->setText(tr("Inspect in Analyzer ↗"));
        inspectInAnalyzerBtn_->setToolTip(tr("Send the selected frame payload to Frame Analyzer for deep parsing"));
    }
    if (decodeLabel_) decodeLabel_->setText(tr("Decode:"));
    if (orderLabel_) orderLabel_->setText(tr("Order:"));
    if (inspectorHeaderLabel_) {
        const auto* selModel = tableView_ ? tableView_->selectionModel() : nullptr;
        if (!selModel || !selModel->hasSelection()) {
            inspectorHeaderLabel_->setText(tr("Frame Details"));
        } else if (!selModel->selectedRows().isEmpty() && proxyModel_ && tableModel_) {
            const int sourceRow = proxyModel_->mapToSource(selModel->selectedRows().first()).row();
            updateInspectorContent(tableModel_->rowAt(sourceRow));
        }
    }
    if (inspectorDetailsText_) inspectorDetailsText_->setPlaceholderText(tr("Select a frame to inspect details"));
}

void ModbusTelemetryWidget::retranslateUi() {
    retranslateToolbarUi();
    retranslateInspectorUi();
    updateMetricsRibbon();
    if (tableModel_) tableModel_->retranslate();
    updateResponsiveToolbar(width());
    updateResponsiveInspectorHeader(width());
    if (tableView_ && tableView_->viewport()) {
        updateResponsiveTableColumns(tableView_->viewport()->width());
    }
}

} // namespace ui::widgets::modbus

