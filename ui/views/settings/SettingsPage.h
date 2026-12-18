// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "Config.h"
#include "application/UpdateCoordinator.h"
#include "common/Theme.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "update/UpdateChecker.h"

#include <QVariant>
#include <QWidget>
#include <functional>
#include <vector>

class QComboBox;
class QEvent;
class QLabel;
class QScrollArea;
class QSpinBox;
class QToolButton;
class QVBoxLayout;

namespace ui::widgets {
class CompactStackedWidget;
}

namespace ui::views::settings {

class AboutUpdateView;
class SettingsGroupCard;
class SettingsItemRow;
class SettingsSwitch;

struct ModbusSettingsSnapshot {
    int timeoutMs = config::Modbus::kDefaultTimeoutMs;
    int retryCount = config::Modbus::kDefaultRetryCount;
    int retryIntervalMs = config::Modbus::kDefaultRetryIntervalMs;
    bool retryEnabled = config::Modbus::kDefaultRetryEnabled;
    ::modbus::address::AddressBase addressBase = ::modbus::address::AddressBase::Offset0Based;
    int unresponsiveThreshold = config::Modbus::kDefaultUnresponsiveThreshold;
    int pollFrameSampleRate = config::Ui::kPollFrameSampleRate;
};

// Role: Unified Passive View Facade for tiered Settings home page and secondary subpages.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Owned by MainWindow stacked widget via standard QWidget parent-child hierarchy.
class SettingsPage final : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(QWidget* parent = nullptr);

    void setLanguage(const QString& localeCode);
    void setThemeMode(common::Theme::Mode mode);
    void setModbusSettings(const ModbusSettingsSnapshot& settings);
    void setAddressBase(::modbus::address::AddressBase base);
    void setAutoCheckUpdate(bool enabled);
    void setUpdateChannel(core::update::UpdateChannel channel);
    void setUpdateState(const application::UpdateInlineState& state);
    void setUpdateIndicatorVisible(bool visible);
    void setLogLevel(int spdlogLevel);
    void setAppVersion(const QString& version);

    void retranslateUi();

signals:
    void languageChanged(const QString& localeCode);
    void themeModeChanged(ui::common::Theme::Mode mode);
    void modbusSettingsChanged(int timeoutMs, int retryCount, int retryIntervalMs, bool retryEnabled);
    void modbusAdvancedSettingsChanged(int unresponsiveThreshold, int pollFrameSampleRate);
    void addressBaseChanged(::modbus::address::AddressBase base);
    void autoCheckUpdateChanged(bool enabled);
    void updateChannelChanged(core::update::UpdateChannel channel);
    void checkForUpdatesRequested();
    void startSilentUpdateRequested();
    void cancelUpdateRequested();
    void installPreparedUpdateRequested();
    void openExternalUrlRequested(const QString& url);
    void linuxCommandCopyRequested(const QString& command);
    void logLevelChanged(int spdlogLevel);
    void openLogFolderRequested();
    void openConfigFolderRequested();
    void resetWindowLayoutRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    enum class Subpage : int {
        Home = 0,
        Language = 1,
        Theme = 2,
        Modbus = 3,
        Diagnostics = 4,
        Disclaimer = 5,
        AboutUpdate = 6
    };

    struct RadioOption {
        SettingsItemRow* row = nullptr;
        QVariant value;
        QString label;
    };

    void setupUi();
    void setupHeader(QVBoxLayout* containerLayout);
    void setupHomePage();
    void setupLanguageSubpage();
    void setupThemeSubpage();
    void setupModbusSubpage();
    void setupDiagnosticsSubpage();
    void setupDisclaimerSubpage();
    void setupAboutUpdateSubpage();

    SettingsGroupCard* buildRadioGroupCard(QWidget* parent,
                                           const std::vector<std::pair<QString, QVariant>>& specs,
                                           std::vector<RadioOption>& outOptions,
                                           const std::function<void(const QVariant&)>& onSelected);
    void applyRadioSelection(std::vector<RadioOption>& options,
                             const QVariant& activeValue,
                             SettingsItemRow* summaryRow = nullptr);

    void navigateToSubpage(Subpage page);
    void updateHeader();
    void emitModbusSettings();
    void updateRetryInputsEnabled();
    void updateModbusSummary();
    void retranslateHomeAndModbus();
    void retranslateRadioPagesAndDisclaimer();
    void applyThemeStyles();

    QScrollArea* scrollArea_ = nullptr;
    QWidget* cardsContainer_ = nullptr;
    QToolButton* backButton_ = nullptr;
    QLabel* pageTitleLabel_ = nullptr;
    widgets::CompactStackedWidget* subpageStack_ = nullptr;

    // Home rows & headers
    QLabel* generalHeaderLabel_ = nullptr;
    QLabel* otherHeaderLabel_ = nullptr;
    SettingsItemRow* languageRow_ = nullptr;
    SettingsItemRow* themeRow_ = nullptr;
    SettingsItemRow* modbusRow_ = nullptr;
    SettingsItemRow* diagnosticsRow_ = nullptr;
    SettingsItemRow* disclaimerRow_ = nullptr;
    SettingsItemRow* aboutRow_ = nullptr;

    // Radio selection options
    std::vector<RadioOption> languageOptions_;
    std::vector<RadioOption> themeOptions_;
    std::vector<RadioOption> logLevelOptions_;

    // Modbus subpage controls
    SettingsItemRow* timeoutRow_ = nullptr;
    QSpinBox* timeoutSpin_ = nullptr;
    SettingsItemRow* retryEnableRow_ = nullptr;
    SettingsSwitch* retryEnableSwitch_ = nullptr;
    SettingsItemRow* retryCountRow_ = nullptr;
    QSpinBox* retryCountSpin_ = nullptr;
    SettingsItemRow* retryIntervalRow_ = nullptr;
    QSpinBox* retryIntervalSpin_ = nullptr;
    SettingsItemRow* addressBaseRow_ = nullptr;
    QComboBox* addressBaseCombo_ = nullptr;
    QLabel* modbusAdvancedHeaderLabel_ = nullptr;
    SettingsItemRow* unresponsiveThresholdRow_ = nullptr;
    QSpinBox* unresponsiveThresholdSpin_ = nullptr;
    SettingsItemRow* pollFrameSampleRateRow_ = nullptr;
    QSpinBox* pollFrameSampleRateSpin_ = nullptr;

    // Diagnostics subpage controls
    QLabel* logLevelHeaderLabel_ = nullptr;
    SettingsItemRow* openLogFolderRow_ = nullptr;
    SettingsItemRow* openConfigFolderRow_ = nullptr;
    SettingsItemRow* resetWindowLayoutRow_ = nullptr;

    // Disclaimer subpage controls
    QLabel* disclaimerBodyLabel_ = nullptr;
    SettingsItemRow* disclaimerLearnMoreRow_ = nullptr;

    // About & Updates secondary view
    AboutUpdateView* aboutUpdateView_ = nullptr;

    // Synchronized state snapshots for summaries & retranslation
    QString currentLocale_ = QString::fromLatin1(config::App::kLocaleSystem);
    common::Theme::Mode currentThemeMode_ = common::Theme::Mode::Auto;
    int currentLogLevel_ = 2;
    QString appVersion_;
};

} // namespace ui::views::settings
