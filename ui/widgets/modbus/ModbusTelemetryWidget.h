// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QWidget>
#include <QList>
#include <QMap>
#include <QTimer>
#include <cstdint>
#include "TelemetryTableModel.h"
#include "TelemetryRowView.h"
#include "common/TrafficEvent.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/base/ModbusByteOrder.h"
#include "modbus/base/RegisterDataType.h"
#include "modbus/parser/ModbusFrameParser.h"
#include "analyzer/AnalyzerCommon.h"
#include "analyzer/ValueFormatter.h"

class QTableView;
class QSortFilterProxyModel;
class QLabel;
class QMenu;
class QPushButton;
class QComboBox;
class QTextEdit;
class QSplitter;
class QVBoxLayout;
class QHBoxLayout;
class QResizeEvent;
class QShowEvent;

namespace ui::widgets::modbus {

/// Role: High-performance telemetry panel featuring 50ms batching, table view, micro-inspector, and metrics.
/// Thread-safety: Thread-affine (GUI main thread event loop).
/// Ownership: Owned by views::modbus::ModbusPage via Qt hierarchical ownership.
class ModbusTelemetryWidget : public QWidget {
    Q_OBJECT

public:
    static constexpr int kMaxPendingEvents = 1000;
    static constexpr int kMaxBatchSize = 200;
    static constexpr int kBatchIntervalMs = 50;

    explicit ModbusTelemetryWidget(QWidget* parent = nullptr);
    ~ModbusTelemetryWidget() override = default;

    void appendTrafficEvent(const ::ui::common::TrafficEvent& event);
    void setProtocolType(::modbus::parser::ProtocolType protocol) noexcept;
    void updateMetrics(int tx, int rx, int err, int rttMs);
    void setLinkageState(bool active);
    [[nodiscard]] bool isLinkageActive() const noexcept;
    void clear();

    [[nodiscard]] TelemetryTableModel* tableModel() const noexcept { return tableModel_; }
    [[nodiscard]] QTableView* tableView() const noexcept { return tableView_; }
    [[nodiscard]] bool isAutoScrollEnabled() const noexcept { return autoScroll_; }
    [[nodiscard]] bool isBatchTimerActive() const noexcept { return batchTimer_ && batchTimer_->isActive(); }
    void setAutoScrollEnabled(bool enabled);
    [[nodiscard]] QString inspectorDetailsText() const noexcept;
    [[nodiscard]] bool exportToFile(const QString& filePath, QString* error = nullptr) const;
    [[nodiscard]] bool isTwoRowToolbar() const noexcept { return isTwoRowToolbar_; }
    [[nodiscard]] int singleRowToolbarRequiredWidth() const;
    [[nodiscard]] int singleRowInspectorHeaderRequiredWidth() const;
    void updateResponsiveToolbar(int availableWidth);
    void updateResponsiveInspectorHeader(int availableWidth);
    [[nodiscard]] QPushButton* autoScrollButton() const noexcept { return autoScrollBtn_; }
    [[nodiscard]] QPushButton* clearButton() const noexcept { return clearBtn_; }
    [[nodiscard]] QPushButton* exportButton() const noexcept { return exportBtn_; }
    [[nodiscard]] QPushButton* liveAnalyzerButton() const noexcept { return liveAnalyzerBtn_; }
    [[nodiscard]] QPushButton* resetStatsButton() const noexcept { return resetStatsBtn_; }
    [[nodiscard]] QPushButton* inspectInAnalyzerButton() const noexcept { return inspectInAnalyzerBtn_; }
    [[nodiscard]] QComboBox* filterComboBox() const noexcept { return filterCombo_; }
    [[nodiscard]] QPushButton* pollFramesButton() const noexcept { return pollFramesBtn_; }
    [[nodiscard]] QLabel* txStatsLabel() const noexcept { return txStatsLabel_; }
    [[nodiscard]] QLabel* rxStatsLabel() const noexcept { return rxStatsLabel_; }
    [[nodiscard]] QLabel* errStatsLabel() const noexcept { return errStatsLabel_; }
    [[nodiscard]] QLabel* rttStatsLabel() const noexcept { return rttStatsLabel_; }

    void setMetadataMap(const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& meta);
    [[nodiscard]] QComboBox* decodeTypeCombo() const noexcept { return decodeTypeCombo_; }
    [[nodiscard]] QComboBox* orderCombo() const noexcept { return orderCombo_; }
    void setDecodeType(::modbus::analyzer::RegisterDataType type);
    void setRegisterOrder(::modbus::base::RegisterOrder order);
    void applyDecodeCapability(const ::modbus::analyzer::value_formatter::FrameDecodeEvaluation& eval);

    [[nodiscard]] QString formatInspectorDetails(
        const ::modbus::parser::ParseResult& pr,
        int aduLength,
        bool isTx,
        ::modbus::analyzer::RegisterDataType type,
        ::modbus::base::RegisterOrder order,
        const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& metadata = {},
        const QByteArray& rawPayload = {}) const;
    [[nodiscard]] static QString formatRowTextForCopy(const TelemetryRowView& row);
    void populateTableContextMenu(QMenu* menu);

signals:
    void linkageToggled(bool active);
    void pollFramesToggled(bool enabled);
    void inspectInAnalyzerRequested(const QString& hexString);
    void resetMetricsRequested();
    void rowCopied(const QString& text);
    void payloadCopied(const QString& text);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void processBatchTimeout();
    void onSelectionChanged();
    void onFilterChanged(int index);
    void onExportClicked();
    void onCopySelectedRow();
    void onCopySelectedPayload();
    void onTableContextMenuRequested(const QPoint& pos);
    void onInspectInAnalyzerClicked();
    void onDecodeConfigChanged();

private:
    [[nodiscard]] const TelemetryRowView* selectedTelemetryRow() const noexcept;
    [[nodiscard]] ::modbus::parser::ProtocolType effectiveRowProtocol(const TelemetryRowView* row) const noexcept;
    void setupUi();
    void setupToolbar();
    void applyToolbarLayout(bool twoRow);
    void setupTableView();
    void updateResponsiveTableColumns(int viewportWidth);
    void setupInspector();
    void applyInspectorHeaderLayout(bool twoRow);
    void setupMetricsRibbon();
    void updateInspectorContent(const TelemetryRowView* row);
    void updateMetricsRibbon();
    void applyThemeStyles();
    void retranslateUi();
    void retranslateToolbarUi();
    void retranslateInspectorUi();
    [[nodiscard]] QStringList buildCsvLines() const;
    [[nodiscard]] bool exportJsonToFile(const QString& filePath, QString* error) const;

    TelemetryTableModel* tableModel_ = nullptr;
    QSortFilterProxyModel* proxyModel_ = nullptr;
    QTableView* tableView_ = nullptr;
    QSplitter* splitter_ = nullptr;

    // Toolbar controls
    QWidget* toolbarWidget_ = nullptr;
    QVBoxLayout* toolbarLayout_ = nullptr;
    QWidget* toolbarRow1Widget_ = nullptr;
    QHBoxLayout* toolbarRow1Layout_ = nullptr;
    QWidget* toolbarRow2Widget_ = nullptr;
    QHBoxLayout* toolbarRow2Layout_ = nullptr;
    bool isTwoRowToolbar_ = false;
    QLabel* filterLabel_ = nullptr;
    QComboBox* filterCombo_ = nullptr;
    QPushButton* pollFramesBtn_ = nullptr;
    QPushButton* autoScrollBtn_ = nullptr;
    QPushButton* clearBtn_ = nullptr;
    QPushButton* exportBtn_ = nullptr;
    QPushButton* liveAnalyzerBtn_ = nullptr;
    QLabel* overflowLabel_ = nullptr;

    // KPI Metrics Ribbon controls
    QWidget* metricsRibbon_ = nullptr;
    QLabel* txStatsLabel_ = nullptr;
    QLabel* rxStatsLabel_ = nullptr;
    QLabel* errStatsLabel_ = nullptr;
    QLabel* rttStatsLabel_ = nullptr;
    QPushButton* resetStatsBtn_ = nullptr;

    // Inspector controls
    QWidget* inspectorHeaderWidget_ = nullptr;
    QVBoxLayout* inspectorHeaderLayout_ = nullptr;
    QWidget* inspectorHeaderRow1Widget_ = nullptr;
    QHBoxLayout* inspectorHeaderRow1Layout_ = nullptr;
    QWidget* inspectorHeaderRow2Widget_ = nullptr;
    QHBoxLayout* inspectorHeaderRow2Layout_ = nullptr;
    bool isTwoRowInspectorHeader_ = false;
    QLabel* inspectorHeaderLabel_ = nullptr;
    QLabel* decodeLabel_ = nullptr;
    QComboBox* decodeTypeCombo_ = nullptr;
    QLabel* orderLabel_ = nullptr;
    QComboBox* orderCombo_ = nullptr;
    QPushButton* inspectInAnalyzerBtn_ = nullptr;
    QTextEdit* inspectorDetailsText_ = nullptr;
    QMap<uint16_t, ::modbus::analyzer::DataMetadata> metadataByAddress_;
    ::modbus::analyzer::RegisterDataType currentDataType_ = ::modbus::analyzer::RegisterDataType::UInt16;
    ::modbus::base::RegisterOrder currentOrder_ = ::modbus::base::RegisterOrder::ABCD;

    // Backpressure & flow control state
    QTimer* batchTimer_ = nullptr;
    QList<::ui::common::TrafficEvent> pendingEvents_;
    ::modbus::parser::ProtocolType currentProtocol_ = ::modbus::parser::ProtocolType::Tcp;
    bool autoScroll_ = true;
    int droppedEventsCount_ = 0;

    // Metrics counters
    int txCount_ = 0;
    int rxCount_ = 0;
    int errCount_ = 0;
    int rttMs_ = 0;
};

} // namespace ui::widgets::modbus

