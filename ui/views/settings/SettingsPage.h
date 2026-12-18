// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "Config.h"
#include "application/UpdateCoordinator.h"
#include "common/Theme.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "update/UpdateChecker.h"

#include <QWidget>
#include <array>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QEvent;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QVBoxLayout;

namespace ui::views::settings {

struct ModbusSettingsSnapshot {
    int timeoutMs = config::Modbus::kDefaultTimeoutMs;
    int retryCount = config::Modbus::kDefaultRetryCount;
    int retryIntervalMs = config::Modbus::kDefaultRetryIntervalMs;
    bool retryEnabled = config::Modbus::kDefaultRetryEnabled;
    ::modbus::address::AddressBase addressBase = ::modbus::address::AddressBase::Offset0Based;
};

// Role: Unified non-modal instant-apply Settings page (Passive View) with 5 grouped cards.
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
    void setLogLevel(int spdlogLevel);
    void setAppVersion(const QString& version);

    void retranslateUi();

signals:
    void languageChanged(const QString& localeCode);
    void themeModeChanged(ui::common::Theme::Mode mode);
    void modbusSettingsChanged(int timeoutMs, int retryCount, int retryIntervalMs, bool retryEnabled);
    void addressBaseChanged(::modbus::address::AddressBase base);
    void autoCheckUpdateChanged(bool enabled);
    void updateChannelChanged(core::update::UpdateChannel channel);
    void checkForUpdatesRequested();
    void startSilentUpdateRequested();
    void cancelUpdateRequested();
    void installPreparedUpdateRequested();
    void openDownloadPageRequested(const QString& url);
    void linuxCommandCopyRequested(const QString& command);
    void logLevelChanged(int spdlogLevel);
    void openLogFolderRequested();
    void reviewDisclaimerRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void setupUi();
    QFrame* createCard(const QString& objectName, QLabel*& titleLabel, QVBoxLayout*& bodyLayout);
    void setupGeneralCard(QVBoxLayout* parentLayout);
    void setupModbusCard(QVBoxLayout* parentLayout);
    void setupUpdatesCard(QVBoxLayout* parentLayout);
    void setupUpdateInlineArea(QVBoxLayout* bodyLayout);
    void setupLinuxCommandArea(QVBoxLayout* bodyLayout);
    void setupDiagnosticsCard(QVBoxLayout* parentLayout);
    void setupAboutCard(QVBoxLayout* parentLayout);

    void emitModbusSettings();
    void updateRetryInputsEnabled();
    void renderUpdateState();
    void renderUpdateActions();
    void retranslateGeneralAndModbus();
    void retranslateUpdatesAndDiagnostics();
    void applyThemeStyles();
    void updateLanguageIcon();
    void refreshAboutContent();

    QScrollArea* scrollArea_ = nullptr;
    QWidget* cardsContainer_ = nullptr;
    std::array<QFrame*, 5> cards_{};

    // General card
    QLabel* generalTitleLabel_ = nullptr;
    QLabel* languageIconLabel_ = nullptr;
    QLabel* languageLabel_ = nullptr;
    QComboBox* languageCombo_ = nullptr;
    QLabel* themeLabel_ = nullptr;
    QButtonGroup* themeButtonGroup_ = nullptr;
    QPushButton* themeAutoBtn_ = nullptr;
    QPushButton* themeLightBtn_ = nullptr;
    QPushButton* themeDarkBtn_ = nullptr;

    // Modbus card
    QLabel* modbusTitleLabel_ = nullptr;
    QLabel* timeoutLabel_ = nullptr;
    QSpinBox* timeoutSpin_ = nullptr;
    QLabel* retryEnableLabel_ = nullptr;
    QCheckBox* retryEnableCheck_ = nullptr;
    QLabel* retryCountLabel_ = nullptr;
    QSpinBox* retryCountSpin_ = nullptr;
    QLabel* retryIntervalLabel_ = nullptr;
    QSpinBox* retryIntervalSpin_ = nullptr;
    QLabel* addressBaseLabel_ = nullptr;
    QComboBox* addressBaseCombo_ = nullptr;

    // Updates card
    QLabel* updatesTitleLabel_ = nullptr;
    QLabel* autoCheckUpdateLabel_ = nullptr;
    QCheckBox* autoCheckUpdateCheck_ = nullptr;
    QLabel* updateChannelLabel_ = nullptr;
    QComboBox* updateChannelCombo_ = nullptr;
    QLabel* lastCheckLabel_ = nullptr;
    QPushButton* checkUpdatesBtn_ = nullptr;
    QWidget* updateInlineArea_ = nullptr;
    QLabel* updateStatusLabel_ = nullptr;
    QProgressBar* updateProgressBar_ = nullptr;
    QPushButton* updateNowBtn_ = nullptr;
    QPushButton* installRestartBtn_ = nullptr;
    QPushButton* cancelUpdateBtn_ = nullptr;
    QPushButton* openDownloadBtn_ = nullptr;
    QWidget* linuxCommandArea_ = nullptr;
    QLabel* linuxHintLabel_ = nullptr;
    QPlainTextEdit* linuxCommandEdit_ = nullptr;
    QLabel* linuxShaLabel_ = nullptr;
    QPushButton* copyCommandBtn_ = nullptr;

    // Diagnostics card
    QLabel* diagnosticsTitleLabel_ = nullptr;
    QLabel* logLevelLabel_ = nullptr;
    QComboBox* logLevelCombo_ = nullptr;
    QPushButton* openLogFolderBtn_ = nullptr;

    // About card
    QLabel* aboutTitleLabel_ = nullptr;
    QLabel* aboutBodyLabel_ = nullptr;
    QPushButton* reviewDisclaimerBtn_ = nullptr;

    application::UpdateInlineState updateState_;
    QString appVersion_;
    bool copyFeedbackActive_ = false;
};

} // namespace ui::views::settings
