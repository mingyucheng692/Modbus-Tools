// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "application/UpdateCoordinator.h"

#include "Config.h"
#include "update/UpdateChecker.h"
#include "../core/common/SettingsController.h"
#include "../core/update/UpdateCommandTemplate.h"
#include "../core/update/UpdateManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QUrl>
#include <spdlog/spdlog.h>

namespace ui::application {

UpdateCoordinator::UpdateCoordinator(IUpdateInteractionView* view,
                                     std::function<void()> requestQuit,
                                     core::update::UpdateChecker* updateChecker,
                                     core::update::UpdateManager* updateManager,
                                     core::common::SettingsController* settingsController,
                                     QObject* parent)
    : QObject(parent),
      view_(view),
      requestQuit_(std::move(requestQuit)),
      updateChecker_(updateChecker),
      updateManager_(updateManager),
      settingsController_(settingsController) {
    Q_ASSERT(view_);
    Q_ASSERT(requestQuit_);
    Q_ASSERT(updateChecker_);
    Q_ASSERT(updateManager_);
    Q_ASSERT(settingsController_);

    currentState_.lastCheckUtc = settingsController_->lastUpdateCheckUtc();

    connect(updateChecker_, &core::update::UpdateChecker::updateAvailable,
            this, &UpdateCoordinator::handleUpdateAvailable);
    connect(updateChecker_, &core::update::UpdateChecker::noUpdateAvailable,
            this, &UpdateCoordinator::handleNoUpdateAvailable);
    connect(updateChecker_, &core::update::UpdateChecker::checkFailed,
            this, &UpdateCoordinator::handleCheckFailed);

    connect(updateManager_, &core::update::UpdateManager::downloadProgress,
            this, [this](int progress) {
                if (currentState_.phase == UpdateInlinePhase::Downloading) {
                    currentState_.progressPercent = progress;
                    pushState(currentState_);
                }
            });
    connect(updateManager_, &core::update::UpdateManager::verifyingUpdate,
            this, [this]() {
                if (currentState_.phase == UpdateInlinePhase::Downloading) {
                    currentState_.phase = UpdateInlinePhase::Verifying;
                    currentState_.canCheckNow = false;
                    pushState(currentState_);
                }
            });
    connect(updateManager_, &core::update::UpdateManager::updateReadyToInstall,
            this, &UpdateCoordinator::handleUpdateReadyToInstall);
    connect(updateManager_, &core::update::UpdateManager::updateFailed,
            this, &UpdateCoordinator::handleUpdateFailed);
    connect(updateManager_, &core::update::UpdateManager::updateCanceled,
            this, &UpdateCoordinator::handleUpdateCanceled);
}

void UpdateCoordinator::setCurrentLocale(const QString& locale) {
    currentLocale_ = locale;
}

void UpdateCoordinator::checkForUpdates() {
    if (isBusyPhase()) {
        return;
    }

    UpdateInlineState checking = currentState_;
    checking.phase = UpdateInlinePhase::Checking;
    checking.statusMessage.clear();
    checking.releaseNotes.clear();
    checking.canCheckNow = false;
    checking.lastCheckUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    pushState(std::move(checking));
    performUpdateCheck(true);
}

void UpdateCoordinator::triggerAutoCheckIfNeeded() {
    if (isBusyPhase() || !shouldAutoCheckUpdates()) {
        return;
    }
    performUpdateCheck(false);
}

void UpdateCoordinator::refreshIndicators() {
    if (!view_) {
        return;
    }
    currentState_.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
    view_->setUpdateIndicatorVisible(updateAvailable_);
    view_->setUpdateState(currentState_);
}

void UpdateCoordinator::onUpdateChannelChanged() {
    if (isBusyPhase()) {
        return;
    }
    updateAvailable_ = false;
    pendingUpdateInfo_ = {};
    pendingTaskFile_.clear();
    checkingUpdateManually_ = false;

    UpdateInlineState idle;
    idle.phase = UpdateInlinePhase::Idle;
    idle.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
    idle.canCheckNow = true;
    currentState_ = std::move(idle);
    refreshIndicators();
}

void UpdateCoordinator::startSilentUpdate() {
    if (!updateAvailable_ || pendingUpdateInfo_.updateOnlyUrl.isEmpty() || !updateManager_ ||
        updateManager_->installMode() != core::update::UpdateInstallMode::AutomaticInstaller ||
        currentState_.phase == UpdateInlinePhase::Downloading ||
        currentState_.phase == UpdateInlinePhase::Verifying) {
        return;
    }

    pendingTaskFile_.clear();
    checkingUpdateManually_ = true;

    UpdateInlineState downloading = buildAvailableState();
    downloading.phase = UpdateInlinePhase::Downloading;
    downloading.progressPercent = 0;
    downloading.canCheckNow = false;
    pushState(std::move(downloading));

    updateManager_->startUpdate(QUrl(pendingUpdateInfo_.updateOnlyUrl),
                                pendingUpdateInfo_.updateOnlySha256,
                                pendingUpdateInfo_.checksumsUrl,
                                pendingUpdateInfo_.latestVersion);
}

void UpdateCoordinator::cancelUpdate() {
    if (!updateManager_) {
        return;
    }
    if (currentState_.phase == UpdateInlinePhase::Downloading ||
        currentState_.phase == UpdateInlinePhase::Verifying) {
        updateManager_->cancelUpdate();
    }
}

void UpdateCoordinator::installPreparedUpdate() {
    if (currentState_.phase != UpdateInlinePhase::ReadyToInstall || pendingTaskFile_.isEmpty()) {
        return;
    }

    QString error;
    if (updateManager_ != nullptr && updateManager_->launchInstaller(pendingTaskFile_, currentLocale_, error)) {
        SPDLOG_INFO("UpdateCoordinator: Updater launched successfully, terminating application to apply update.");
        if (requestQuit_) {
            requestQuit_();
        }
        return;
    }

    if (updateManager_ == nullptr && error.isEmpty()) {
        error = QCoreApplication::translate("ui::application::UpdateCoordinator", "Update service unavailable");
    }
    SPDLOG_ERROR("UpdateCoordinator: Failed to launch updater: {}", error.toStdString());
    UpdateInlineState failed = currentState_;
    failed.phase = UpdateInlinePhase::Error;
    failed.statusMessage = error;
    failed.canCheckNow = true;
    pushState(std::move(failed));
}

bool UpdateCoordinator::updateAvailable() const {
    return updateAvailable_;
}

UpdateInlineState UpdateCoordinator::currentState() const {
    return currentState_;
}

bool UpdateCoordinator::isBusyPhase() const noexcept {
    switch (currentState_.phase) {
    case UpdateInlinePhase::Checking:
    case UpdateInlinePhase::Downloading:
    case UpdateInlinePhase::Verifying:
    case UpdateInlinePhase::ReadyToInstall:
        return true;
    case UpdateInlinePhase::Idle:
    case UpdateInlinePhase::UpToDate:
    case UpdateInlinePhase::Available:
    case UpdateInlinePhase::Error:
        return false;
    }
    return false;
}

UpdateInlineState UpdateCoordinator::buildAvailableState() const {
    UpdateInlineState state;
    state.phase = UpdateInlinePhase::Available;
    state.currentVersion = pendingUpdateInfo_.currentVersion;
    state.latestVersion = pendingUpdateInfo_.latestVersion;
    state.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
    state.downloadUrl = pendingUpdateInfo_.fullPackageUrl.isEmpty()
        ? pendingUpdateInfo_.releaseUrl
        : pendingUpdateInfo_.fullPackageUrl;
    state.releaseNotes = pendingUpdateInfo_.releaseNotes;
    state.canCheckNow = true;

    const bool canAutoInstall = !pendingUpdateInfo_.updateOnlyUrl.isEmpty() &&
        updateManager_ != nullptr &&
        updateManager_->installMode() == core::update::UpdateInstallMode::AutomaticInstaller;
    if (canAutoInstall) {
        state.installMode = core::update::UpdateInstallMode::AutomaticInstaller;
        state.guidance = core::update::UpdateGuidance::AutomaticInstaller;
        return state;
    }

    state.installMode = core::update::UpdateInstallMode::DownloadOnly;
    const bool hasDownloadablePackage =
        !pendingUpdateInfo_.fullPackageUrl.isEmpty() &&
        pendingUpdateInfo_.fullPackageUrl != pendingUpdateInfo_.releaseUrl;
    if (pendingUpdateInfo_.updateOnlyUrl.isEmpty() &&
        pendingUpdateInfo_.guidance == core::update::UpdateGuidance::TerminalCommand &&
        hasDownloadablePackage) {
        state.guidance = core::update::UpdateGuidance::TerminalCommand;
        state.linuxCommand = core::update::buildLinuxUpdateCommand(
            QUrl(pendingUpdateInfo_.fullPackageUrl),
            pendingUpdateInfo_.fullPackageSha256,
            QCoreApplication::applicationDirPath());
        state.linuxSha256 = pendingUpdateInfo_.fullPackageSha256;
        state.downloadUrl = pendingUpdateInfo_.releaseUrl;
    } else {
        state.guidance = core::update::UpdateGuidance::OpenDownloadPage;
    }
    return state;
}

void UpdateCoordinator::pushState(UpdateInlineState nextState) {
    currentState_ = std::move(nextState);
    if (view_) {
        view_->setUpdateState(currentState_);
    }
}

void UpdateCoordinator::performUpdateCheck(bool manual) {
    checkingUpdateManually_ = manual;
    const QString nowUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    settingsController_->setLastUpdateCheckUtc(nowUtc);
    currentState_.lastCheckUtc = nowUtc;
    updateChecker_->setChannel(settingsController_->updateChannel());
    updateChecker_->checkForUpdates();
}

bool UpdateCoordinator::shouldAutoCheckUpdates() const {
    const bool enabled = settingsController_->autoCheckUpdate();
    if (!enabled) {
        SPDLOG_INFO("UpdateCoordinator: Auto update check skipped because autoCheckUpdate is disabled.");
    }
    return enabled;
}

void UpdateCoordinator::handleUpdateAvailable(const core::update::UpdateInfo& info) {
    updateAvailable_ = true;
    pendingUpdateInfo_ = info;
    pendingTaskFile_.clear();
    checkingUpdateManually_ = false;

    currentState_ = buildAvailableState();
    refreshIndicators();
}

void UpdateCoordinator::handleNoUpdateAvailable(const QString& currentVersion) {
    updateAvailable_ = false;
    pendingUpdateInfo_ = {};
    pendingTaskFile_.clear();

    if (checkingUpdateManually_) {
        UpdateInlineState upToDate;
        upToDate.phase = UpdateInlinePhase::UpToDate;
        upToDate.currentVersion = currentVersion;
        upToDate.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
        upToDate.canCheckNow = true;
        currentState_ = std::move(upToDate);
    } else {
        currentState_.phase = UpdateInlinePhase::Idle;
        currentState_.canCheckNow = true;
        currentState_.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
    }
    checkingUpdateManually_ = false;
    refreshIndicators();
}

void UpdateCoordinator::handleCheckFailed(const QString& reason) {
    if (checkingUpdateManually_) {
        UpdateInlineState failed;
        failed.phase = UpdateInlinePhase::Error;
        failed.statusMessage = reason;
        failed.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
        failed.canCheckNow = true;
        pushState(std::move(failed));
    } else if (currentState_.phase == UpdateInlinePhase::Checking) {
        currentState_.phase = UpdateInlinePhase::Idle;
        currentState_.releaseNotes.clear();
        currentState_.canCheckNow = true;
        pushState(currentState_);
    }
    checkingUpdateManually_ = false;
}

void UpdateCoordinator::handleUpdateReadyToInstall(const QString& taskFile) {
    pendingTaskFile_ = taskFile;
    checkingUpdateManually_ = false;

    UpdateInlineState ready = buildAvailableState();
    ready.phase = UpdateInlinePhase::ReadyToInstall;
    ready.canCheckNow = false;
    pushState(std::move(ready));
}

void UpdateCoordinator::handleUpdateFailed(const QString& error) {
    pendingTaskFile_.clear();
    const bool surfaceFailure =
        checkingUpdateManually_ ||
        currentState_.phase == UpdateInlinePhase::Downloading ||
        currentState_.phase == UpdateInlinePhase::Verifying;
    checkingUpdateManually_ = false;
    if (!surfaceFailure) {
        return;
    }

    UpdateInlineState failed = updateAvailable_ ? buildAvailableState() : UpdateInlineState{};
    failed.phase = UpdateInlinePhase::Error;
    failed.statusMessage = error;
    failed.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
    failed.canCheckNow = true;
    pushState(std::move(failed));
}

void UpdateCoordinator::handleUpdateCanceled() {
    checkingUpdateManually_ = false;
    pendingTaskFile_.clear();

    if (updateAvailable_ && !pendingUpdateInfo_.latestVersion.isEmpty()) {
        pushState(buildAvailableState());
        return;
    }

    UpdateInlineState idle;
    idle.phase = UpdateInlinePhase::Idle;
    idle.lastCheckUtc = settingsController_->lastUpdateCheckUtc();
    idle.canCheckNow = true;
    pushState(std::move(idle));
}

} // namespace ui::application
