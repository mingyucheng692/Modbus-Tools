// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "../../ui/application/IMainWindowView.h"
#include "../../ui/application/UpdateCoordinator.h"
#include "../../core/update/UpdateManager.h"
#include "infra/config/ISettingsService.h"
#include "../../core/update/UpdateChecker.h"

#include <QHash>
#include <QString>
#include <QUrl>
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

    void setUpdateIndicatorVisible(bool visible) override {
        updateIndicatorVisible = visible;
        ++setUpdateIndicatorVisibleCallCount;
    }
    void setUpdateState(const ui::application::UpdateInlineState& state) override {
        lastUpdateState = state;
        ++setUpdateStateCallCount;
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
    bool updateIndicatorVisible = false;
    ui::application::UpdateInlineState lastUpdateState;
    int initializeUiCallCount = 0;
    int restoreWindowGeometryCallCount = 0;
    int restoreWindowStateCallCount = 0;
    int applyModbusSettingsCallCount = 0;
    int showDisclaimerDialogCallCount = 0;
    int retranslateUiCallCount = 0;
    int requestQuitCallCount = 0;
    int setUpdateIndicatorVisibleCallCount = 0;
    int setUpdateStateCallCount = 0;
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
                             const QString& fullPackageSha256 = QString(),
                             const QString& releaseNotes = QString()) {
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
        info.releaseNotes = releaseNotes;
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

    void startUpdate(const QUrl& updateUrl,
                     const QString& expectedSha,
                     const QString& checksumsUrl,
                     const QString& latestVersion) override {
        lastUpdateUrl = updateUrl;
        lastExpectedSha = expectedSha;
        lastChecksumsUrl = checksumsUrl;
        lastLatestVersion = latestVersion;
        ++startUpdateCallCount;
    }

    void cancelUpdate() override { ++cancelUpdateCallCount; }

    [[nodiscard]] core::update::UpdateInstallMode installMode() const noexcept override {
        return installMode_;
    }

    [[nodiscard]] bool launchInstaller(const QString& installArtifactPath,
                                       const QString& langCode,
                                       QString& errorMessage) override {
        lastLaunchedTaskFile = installArtifactPath;
        lastLaunchedLangCode = langCode;
        ++launchInstallerCallCount;
        if (!launchInstallerResult) {
            errorMessage = launchInstallerError;
        }
        return launchInstallerResult;
    }

    void emitDownloadProgress(int percent) { emit downloadProgress(percent); }
    void emitVerifyingUpdate() { emit verifyingUpdate(); }
    void emitUpdateReadyToInstall(const QString& taskFilePath) { emit updateReadyToInstall(taskFilePath); }
    void emitUpdateFailed(const QString& reason) { emit updateFailed(reason); }
    void emitUpdateCanceled() { emit updateCanceled(); }

    core::update::UpdateInstallMode installMode_ = core::update::UpdateInstallMode::AutomaticInstaller;
    QUrl lastUpdateUrl;
    QString lastExpectedSha;
    QString lastChecksumsUrl;
    QString lastLatestVersion;
    QString lastLaunchedTaskFile;
    QString lastLaunchedLangCode;
    bool launchInstallerResult = true;
    QString launchInstallerError = QStringLiteral("Launch failed");
    int startUpdateCallCount = 0;
    int cancelUpdateCallCount = 0;
    int launchInstallerCallCount = 0;
};

} // namespace tests::mocks
