// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QHash>
#include <QMap>
#include <QWidget>
#include <cstdint>
#include "analyzer/AnalyzerCommon.h"
#include "analyzer/FrameProjection.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "modbus/base/ModbusFrame.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/parser/ModbusFrameParser.h"

class QAction;
class QComboBox;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTimer;
class QVBoxLayout;

namespace infra::config {
class ISettingsService;
}

namespace ui::application::analyzer {
class FrameAnalyzerPresenter;
}

namespace ui::widgets {
class FrameDecodedTableView;
class FrameStructureTreeWidget;
}

namespace ui::views::analyzer {

/**
 * Role: Top-level Modbus frame analyzer view rendering parsed structure and register tables.
 * Thread-safety: Main/GUI thread only. Background parsing & persistence delegated to FrameAnalyzerPresenter.
 * Ownership: Owned by MainWindow / stackedWidget via QObject parent tree.
 */
class FrameAnalyzerView : public QWidget {
    Q_OBJECT

public:
    explicit FrameAnalyzerView(infra::config::ISettingsService* settingsService, QWidget* parent = nullptr);
    ~FrameAnalyzerView() override;

    void processLivePdu(const ::modbus::base::Pdu& pdu, ::modbus::parser::ProtocolType protocol, uint16_t addr);
    void loadAndParseHex(const QString& hex);
    void pasteAndParseFromText(const QString& text);
    void formatCurrentInput();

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
    void onFormatInputTriggered();
    void onImportConfigTriggered();
    void onExportConfigTriggered();
    void onExportCsvClicked();
    void onHistoryToggled(bool visible);
    void onHistorySelectionChanged(int row);
    void onClearHistoryClicked();
    void onResetTypesClicked();
    void onDecodeTypeChanged(int index);
    void onRegisterOrderChanged(int index);
    void onProtocolOrStartAddrChanged();
    void onAutoReparseTimeout();
    void onParseFinished(const ::modbus::parser::ParseResult& result, quint64 requestId);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    enum class SummaryTone { Neutral, Info, Success, Warning, Error };

    struct PendingRequestOptions {
        bool recordHistory = true;
        bool autoSelectTab = true;
    };

    void setupUi();
    void setupTimersAndShortcuts();
    QWidget* createManualInputPane();
    QWidget* createInputLeftControls(QWidget* parent);
    QWidget* createInputActionsContainer(QWidget* parent);
    QFrame* createLiveBannerPane();
    void createResultPane();
    void createResultToolbar(QVBoxLayout* paneLayout);
    QWidget* createResultDecodeContainer();
    QWidget* createResultActionsContainer();
    void createConfigMenu();
    void createHistoryDrawer();
    void submitParse(bool recordHistory, bool autoSelectTab, bool lockActionButtons);
    void cancelPendingManualParse();
    void onInputPasted();
    void retranslateUi();
    void retranslateInputControls();
    void retranslateResultControls();
    void retranslateDynamicStatus();
    void renderResult(const ::modbus::parser::ParseResult& result, bool autoSelectTab);
    void renderStructureTree(const ::modbus::parser::ParseResult& result, bool liveMode);
    void applySmartTabRouting(const ::modbus::parser::ParseResult& result, bool autoSelectTab);
    void clearResult();
    void refreshHistoryList();
    void applyHistoryVisibility(bool visible, bool persistPreference);
    void updateAdaptiveLayout();
    void applyResponsiveToolbarLayout(bool compactInput, bool compactResult);
    void applyThemeStyles();
    void applySummaryBannerStyle();
    void setTopMode(bool liveMode);
    void applySettingsFromPresenter();
    void persistCurrentSettings();
    void updateResetButtonState(int selectedCount, bool hasCustom);
    void updateResetButtonState();
    void setSummaryStrip(const QString& text, SummaryTone tone, const QString& toolTip = QString());
    [[nodiscard]] QString formatSummaryStripText(const ::modbus::analyzer::FrameSummaryData& summary) const;

    ui::application::analyzer::FrameAnalyzerPresenter* presenter_ = nullptr;

    QStackedWidget* topModeStack_ = nullptr;
    QWidget* manualInputPane_ = nullptr;
    QFrame* liveBanner_ = nullptr;
    QSplitter* mainSplitter_ = nullptr;
    QGridLayout* inputControlsLayout_ = nullptr;
    QWidget* inputLeftContainer_ = nullptr;
    QWidget* inputActionsContainer_ = nullptr;
    QLabel* protocolLabel_ = nullptr;
    QLabel* startAddrLabel_ = nullptr;
    QLabel* decodeTypeLabel_ = nullptr;
    QLabel* registerOrderLabel_ = nullptr;
    QPlainTextEdit* inputEditor_ = nullptr;
    QComboBox* protocolCombo_ = nullptr;
    QComboBox* decodeTypeCombo_ = nullptr;
    QComboBox* registerOrderCombo_ = nullptr;
    QLineEdit* startAddrEdit_ = nullptr;
    QAction* formatInputAction_ = nullptr;
    QPushButton* clearBtn_ = nullptr;
    QPushButton* parseBtn_ = nullptr;
    QPushButton* pasteAndParseBtn_ = nullptr;

    QWidget* resultPane_ = nullptr;
    QGridLayout* resultToolbarLayout_ = nullptr;
    QWidget* resultDecodeContainer_ = nullptr;
    QWidget* resultActionsContainer_ = nullptr;
    QLabel* summaryBannerLabel_ = nullptr;
    ui::widgets::FrameStructureTreeWidget* structureTree_ = nullptr;
    ui::widgets::FrameDecodedTableView* dataTable_ = nullptr;
    QTabWidget* resultTabs_ = nullptr;
    QSplitter* contentSplitter_ = nullptr;
    QWidget* historyDrawer_ = nullptr;
    QLabel* historyTitleLabel_ = nullptr;
    QListWidget* historyList_ = nullptr;
    QPushButton* historyClearBtn_ = nullptr;

    QPushButton* resetTypesBtn_ = nullptr;
    QPushButton* configMenuBtn_ = nullptr;
    QMenu* configMenu_ = nullptr;
    QAction* importConfigAction_ = nullptr;
    QAction* exportConfigAction_ = nullptr;
    QPushButton* exportCsvBtn_ = nullptr;
    QPushButton* historyToggleBtn_ = nullptr;

    QLabel* liveProtocolBadge_ = nullptr;
    QLabel* liveTipLabel_ = nullptr;
    QPushButton* linkagePauseBtn_ = nullptr;
    QPushButton* linkageStopBtn_ = nullptr;

    QTimer* autoReparseTimer_ = nullptr;
    bool userHistoryVisible_ = true;
    bool autoHistoryHidden_ = false;
    bool compactInputToolbar_ = false;
    bool compactResultToolbar_ = false;
    int lastHistoryPanelWidth_ = 0;
    int savedManualInputHeight_ = 0;
    SummaryTone summaryTone_ = SummaryTone::Neutral;
    ::modbus::analyzer::FrameSummaryData currentSummary_;
    // Combo selection state; not a source of truth.
    ::modbus::analyzer::RegisterDataType selectedDecodeType_ = ::modbus::analyzer::RegisterDataType::UInt16;
    ::modbus::base::RegisterOrder registerOrder_ = ::modbus::base::RegisterOrder::ABCD;
    ::modbus::address::AddressBase addressBase_ = ::modbus::address::AddressBase::Offset0Based;
    ::modbus::parser::ParseResult currentResult_;
    ::modbus::parser::ParseResult lastLiveResult_;
    QHash<quint64, PendingRequestOptions> pendingRequests_;
    bool parseInProgress_ = false;
    bool isLiveMode_ = false;
    bool isLivePaused_ = false;
    bool isUpdatingProgrammatically_ = false;
};

} // namespace ui::views::analyzer

namespace ui::widgets {
using FrameAnalyzerWidget = ui::views::analyzer::FrameAnalyzerView;
}
