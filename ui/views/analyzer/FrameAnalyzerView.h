// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QWidget>
#include <QList>
#include <QMap>
#include <cstdint>
#include "modbus/base/ModbusFrame.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "modbus/parser/ModbusFrameParser.h"
#include "analyzer/AnalyzerCommon.h"

class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QTabWidget;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace infra::config {
class ISettingsService;
}

namespace modbus::base {
struct AsciiAduFields;
}

namespace ui::application::analyzer {
class FrameAnalyzerPresenter;
}

namespace ui::widgets {
class FrameDecodedTableView;
}

namespace ui::views::analyzer {

/**
 * Role: Top-level Modbus frame analyzer navigation view presenting parsed frame structures.
 * Thread-safety: Main/GUI thread only. Worker interaction delegated asynchronously to FrameAnalyzerPresenter.
 * Ownership: Owned by MainWindow / stackedWidget via QObject parent tree.
 */
class FrameAnalyzerView : public QWidget {
    Q_OBJECT

public:
    explicit FrameAnalyzerView(infra::config::ISettingsService* settingsService, QWidget* parent = nullptr);
    ~FrameAnalyzerView() override;

    void processLivePdu(const ::modbus::base::Pdu& pdu, ::modbus::parser::ProtocolType protocol, uint16_t addr);
    void loadAndParseHex(const QString& hex);

    void exitLiveMode();
    void setLivePaused(bool paused);
    void updateAddressBase(::modbus::address::AddressBase base);
    [[nodiscard]] QMap<uint16_t, ::modbus::analyzer::DataMetadata> metadataSnapshot() const;

signals:
    void linkagePauseToggled(bool paused);
    void linkageStopRequested();
    void metadataSnapshotChanged(const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& metadata);

private slots:
    void onParseClicked();
    void onPasteAndParseClicked();
    void onClearClicked();
    void onFormatClicked();
    void onExportJsonClicked();
    void onImportJsonClicked();
    void onExportCsvClicked();
    void onHistorySelectionChanged(int row);
    void onClearHistoryClicked();
    void onResetTypesClicked();

    void onParseFinished(const ::modbus::parser::ParseResult& result, quint64 requestId);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void setupUi();
    void retranslateUi();
    void renderResult(const ::modbus::parser::ParseResult& result);
    void renderOverviewTree(const ::modbus::parser::ParseResult& result,
                            const QString& protocolText,
                            const QString& typeText);
    void renderTransportHeaderNodes(QTreeWidgetItem* root,
                                    const ::modbus::parser::ParseResult& result,
                                    const ::modbus::base::AsciiAduFields& asciiFields);
    void renderPduAndTrailerNodes(QTreeWidgetItem* root,
                                  const ::modbus::parser::ParseResult& result,
                                  const QString& typeText,
                                  const ::modbus::base::AsciiAduFields& asciiFields,
                                  bool hasAsciiFields);
    void clearResult();

    [[nodiscard]] QString historyItemText(const ::modbus::parser::ParseResult& result) const;
    void addToHistory(const ::modbus::parser::ParseResult& result);
    void refreshHistoryList();
    void setHistoryCollapsed(bool collapsed);
    void updateHistoryToggleText();
    void updateAdaptiveLayout();
    void loadSettings();
    void saveSettings();
    void updateResetButtonState(int selectedCount, bool hasCustom);
    void updateResetButtonState();
    void setStatusText(const QString& text, const QString& styleSheet = QString());

    void createInputGroup();
    void createResultGroup();

    infra::config::ISettingsService* settingsService_ = nullptr;
    ui::application::analyzer::FrameAnalyzerPresenter* presenter_ = nullptr;

    QGroupBox* inputGroup = nullptr;
    QSplitter* mainSplitter = nullptr;
    QLabel* protocolLabel = nullptr;
    QLabel* startAddrLabel = nullptr;
    QLabel* displayModeLabel = nullptr;
    QPlainTextEdit* inputEditor = nullptr;
    QComboBox* protocolCombo = nullptr;
    QComboBox* displayModeCombo = nullptr;
    QComboBox* registerOrderCombo = nullptr;
    QPushButton* parseBtn = nullptr;
    QPushButton* pasteAndParseBtn = nullptr;
    QPushButton* formatBtn = nullptr;
    QPushButton* importJsonBtn = nullptr;
    QPushButton* exportJsonBtn = nullptr;
    QPushButton* exportCsvBtn = nullptr;
    QPushButton* toggleHistoryBtn = nullptr;
    QPushButton* clearBtn = nullptr;
    QPushButton* resetTypesBtn = nullptr;
    QLabel* registerOrderLabel = nullptr;
    QLineEdit* startAddrEdit = nullptr;

    QGroupBox* resultGroup = nullptr;
    QLabel* statusTitleLabel = nullptr;
    QLabel* statusLabel = nullptr;
    QWidget* structureTab = nullptr;
    QTreeWidget* overviewTree = nullptr;
    ui::widgets::FrameDecodedTableView* dataTable = nullptr;
    QTabWidget* resultTabs = nullptr;
    QSplitter* contentSplitter = nullptr;
    QGroupBox* historyGroup = nullptr;
    QListWidget* historyList = nullptr;
    QPushButton* clearHistoryBtn = nullptr;

    QLabel* liveLabel = nullptr;
    QLabel* linkageTipLabel = nullptr;
    QPushButton* linkagePauseBtn = nullptr;
    QPushButton* linkageStopBtn = nullptr;

    bool historyCollapsed = false;
    bool historyAutoCollapsed = false;
    int lastHistoryPanelWidth = 0;
    ::modbus::analyzer::RegisterDataType globalDataType = ::modbus::analyzer::RegisterDataType::UInt16;
    ::modbus::analyzer::NumberDisplayMode displayMode = ::modbus::analyzer::NumberDisplayMode::Unsigned;
    QList<::modbus::parser::ParseResult> historyResults;
    ::modbus::parser::ParseResult currentResult;
    quint64 latestParseRequestId = 0;
    bool parseInProgress = false;
    bool isLiveMode = false;
    bool isLivePaused = false;
    ::modbus::parser::ParseResult lastLiveResult;
    ::modbus::base::RegisterOrder registerOrder = ::modbus::base::RegisterOrder::ABCD;
    ::modbus::address::AddressBase addressBase_ = ::modbus::address::AddressBase::Offset0Based;
};

} // namespace ui::views::analyzer

namespace ui::widgets {
using FrameAnalyzerWidget = ui::views::analyzer::FrameAnalyzerView;
}
