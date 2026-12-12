// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "../../ui/application/IMainWindowView.h"
#include "../../ui/application/UpdateCoordinator.h"
#include "../../core/update/UpdateManager.h"
#include "infra/config/ISettingsService.h"
#include "../../core/update/UpdateChecker.h"

#include <QHash>
#include <QString>
#include <QVariant>

namespace tests::mocks {

class FakeSettingsService final : public ::infra::config::ISettingsService {
public:
    QVariant value(const QString& key) const override { return values_.value(key); }
    bool contains(const QString& key) const override { return values_.contains(key); }
    void setValue(const QString& key, const QVariant& value) override { values_.insert(key, value); }
    QString configFilePath() const override { return QStringLiteral("test-config.ini"); }
    void sync() override { ++syncCount; }

    QHash<QString, QVariant> values_;
    int syncCount = 0;
};

class FakeMainWindowView final : public ui::application::IMainWindowView,
                                 public ui::application::IUpdateInteractionView {
public:
    void initializeUi() override { ++initializeUiCallCount; }
    void setNavigationCollapsed(bool collapsed) override { navigationCollapsed = collapsed; }
    [[nodiscard]] bool isNavigationCollapsed() const override { return navigationCollapsed; }
    void restoreWindowGeometry(const QByteArray& geometry) override {
        restoredGeometry = geometry;
        ++restoreWindowGeometryCallCount;
    }
    void restoreWindowState(const QByteArray& state) override {
        restoredState = state;
        ++restoreWindowStateCallCount;
    }
    [[nodiscard]] QByteArray saveWindowGeometry() const override { return savedGeometry; }
    [[nodiscard]] QByteArray saveWindowState() const override { return savedState; }
    void applyModbusSettings(int timeoutMs, int retries, int retryIntervalMs) override {
        appliedTimeoutMs = timeoutMs;
        appliedRetries = retries;
        appliedRetryIntervalMs = retryIntervalMs;
        ++applyModbusSettingsCallCount;
    }
    [[nodiscard]] ui::application::DisclaimerResult showDisclaimerDialog() override {
        ++showDisclaimerDialogCallCount;
        return {disclaimerDialogResult, disclaimerChosenLocale};
    }
    void retranslateUi(const QString& effectiveLocale) override {
        lastRetranslatedLocale = effectiveLocale;
        ++retranslateUiCallCount;
    }
    void requestQuit() override { ++requestQuitCallCount; }

    void setUpdateCheckActionEnabled(bool enabled) override {
        updateCheckActionEnabled = enabled;
        ++setUpdateCheckActionEnabledCallCount;
    }
    void setUpdateIndicatorVisible(bool visible) override {
        updateIndicatorVisible = visible;
        ++setUpdateIndicatorVisibleCallCount;
    }
    void showUpdateInfoMessage(const QString& title, const QString& message) override {
        lastInfoTitle = title;
        lastInfoMessage = message;
        ++showUpdateInfoMessageCallCount;
    }
    void showUpdateWarningMessage(const QString& title, const QString& message) override {
        lastWarningTitle = title;
        lastWarningMessage = message;
        ++showUpdateWarningMessageCallCount;
    }
    void showUpdateCriticalMessage(const QString& title, const QString& message) override {
        lastCriticalTitle = title;
        lastCriticalMessage = message;
        ++showUpdateCriticalMessageCallCount;
    }
    [[nodiscard]] bool confirmOpenDownloadPage(const QString& latestVersion) override {
        lastConfirmedLatestVersion = latestVersion;
        ++confirmOpenDownloadPageCallCount;
        return confirmOpenDownloadPageResult;
    }
    void showUpdateCommandDialog(const QString& latestVersion,
                                 const QString& command,
                                 const QString& releaseUrl) override {
        lastCommandDialogLatestVersion = latestVersion;
        lastCommandDialogCommand = command;
        lastCommandDialogReleaseUrl = releaseUrl;
        ++showUpdateCommandDialogCallCount;
    }
    [[nodiscard]] ui::application::UpdatePromptChoice promptUpdateAction(const QString& currentVersion,
                                                                         const QString& latestVersion) override {
        lastPromptCurrentVersion = currentVersion;
        lastPromptLatestVersion = latestVersion;
        ++promptUpdateActionCallCount;
        return promptChoice;
    }
    void showUpdateProgress(std::function<void()> onCancel) override {
        lastCancelCallback = std::move(onCancel);
        ++showUpdateProgressCallCount;
    }
    void updateProgress(int percent, const QString& message) override {
        lastProgressPercent = percent;
        lastProgressMessage = message;
        ++updateProgressCallCount;
    }
    void hideUpdateProgress() override {
        ++hideUpdateProgressCallCount;
    }

    bool navigationCollapsed = false;
    QByteArray restoredGeometry;
    QByteArray restoredState;
    QByteArray savedGeometry = QByteArrayLiteral("saved-geometry");
    QByteArray savedState = QByteArrayLiteral("saved-state");
    int appliedTimeoutMs = 0;
    int appliedRetries = 0;
    int appliedRetryIntervalMs = 0;
    bool disclaimerDialogResult = true;
    std::optional<QString> disclaimerChosenLocale;
    QString lastRetranslatedLocale;
    bool updateCheckActionEnabled = true;
    bool updateIndicatorVisible = false;
    bool confirmOpenDownloadPageResult = false;
    ui::application::UpdatePromptChoice promptChoice = ui::application::UpdatePromptChoice::Cancel;
    core::update::UpdateManager* lastProgressUpdateManager = nullptr;
    std::function<void()> lastCancelCallback;
    int lastProgressPercent = -1;
    QString lastProgressMessage;
    QString lastInfoTitle;
    QString lastInfoMessage;
    QString lastWarningTitle;
    QString lastWarningMessage;
    QString lastCriticalTitle;
    QString lastCriticalMessage;
    QString lastConfirmedLatestVersion;
    QString lastCommandDialogLatestVersion;
    QString lastCommandDialogCommand;
    QString lastCommandDialogReleaseUrl;
    QString lastPromptCurrentVersion;
    QString lastPromptLatestVersion;
    int initializeUiCallCount = 0;
    int restoreWindowGeometryCallCount = 0;
    int restoreWindowStateCallCount = 0;
    int applyModbusSettingsCallCount = 0;
    int showDisclaimerDialogCallCount = 0;
    int retranslateUiCallCount = 0;
    int requestQuitCallCount = 0;
    int setUpdateCheckActionEnabledCallCount = 0;
    int setUpdateIndicatorVisibleCallCount = 0;
    int showUpdateInfoMessageCallCount = 0;
    int showUpdateWarningMessageCallCount = 0;
    int showUpdateCriticalMessageCallCount = 0;
    int confirmOpenDownloadPageCallCount = 0;
    int showUpdateCommandDialogCallCount = 0;
    int promptUpdateActionCallCount = 0;
    int showUpdateProgressCallCount = 0;
    int updateProgressCallCount = 0;
    int hideUpdateProgressCallCount = 0;
};

class FakeUpdateChecker : public core::update::UpdateChecker {
public:
    explicit FakeUpdateChecker(QObject* parent = nullptr) : core::update::UpdateChecker(parent) {}

    void checkForUpdates() override { ++checkForUpdatesCallCount; }

    void emitUpdateAvailable(const QString& currentVersion,
                             const QString& latestVersion,
                             const QString& updateOnlyUrl,
                             const QString& updateOnlySha256,
                             const QString& checksumsUrl,
                             const QString& fullPackageUrl,
                             const QString& releaseUrl,
                             core::update::UpdateGuidance guidance =
                                 core::update::UpdateGuidance::OpenDownloadPage,
                             const QString& fullPackageSha256 = QString()) {
        core::update::UpdateInfo info;
        info.currentVersion = currentVersion;
        info.latestVersion = latestVersion;
        info.updateOnlyUrl = updateOnlyUrl;
        info.updateOnlySha256 = updateOnlySha256;
        info.checksumsUrl = checksumsUrl;
        info.fullPackageUrl = fullPackageUrl;
        info.releaseUrl = releaseUrl;
        info.fullPackageSha256 = fullPackageSha256;
        info.guidance = guidance;
        emit updateAvailable(info);
    }

    void emitNoUpdateAvailable(const QString& currentVersion) {
        emit noUpdateAvailable(currentVersion);
    }

    void emitCheckFailed(const QString& reason) {
        emit checkFailed(reason);
    }

    int checkForUpdatesCallCount = 0;
};

class FakeUpdateManager : public core::update::UpdateManager {
public:
    explicit FakeUpdateManager(QObject* parent = nullptr) : core::update::UpdateManager(parent) {}

    [[nodiscard]] core::update::UpdateInstallMode installMode() const noexcept override
    {
        return installMode_;
    }

    void emitUpdateReadyToInstall(const QString& taskFilePath) {
        emit updateReadyToInstall(taskFilePath);
    }

    void emitUpdateFailed(const QString& reason) {
        emit updateFailed(reason);
    }

    void emitUpdateCanceled() {
        emit updateCanceled();
    }

    core::update::UpdateInstallMode installMode_ = core::update::UpdateInstallMode::AutomaticInstaller;
};

} // namespace tests::mocks
