// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include <QCoreApplication>

#include "../../../core/Config.h"
#include "../../../core/common/SettingsController.h"
#include "../../../core/common/SettingsKeys.h"
#include "../../../ui/application/UpdateCoordinator.h"
#include "../../mocks/UiTestDoubles.h"

namespace {

using ui::application::UpdateInlinePhase;

class UpdateCoordinatorTest : public ::testing::Test {
protected:
    void SetUp() override {
        settingsController_ = std::make_unique<core::common::SettingsController>(&settingsService_);
        coordinator_ = std::make_unique<ui::application::UpdateCoordinator>(
            &view_,
            [this] { ++requestQuitCallCount; },
            &updateChecker_, &updateManager_, settingsController_.get());
    }

    int requestQuitCallCount = 0;

    tests::mocks::FakeSettingsService settingsService_;
    tests::mocks::FakeMainWindowView view_;
    tests::mocks::FakeUpdateChecker updateChecker_;
    tests::mocks::FakeUpdateManager updateManager_;
    std::unique_ptr<core::common::SettingsController> settingsController_;
    std::unique_ptr<ui::application::UpdateCoordinator> coordinator_;
};

TEST_F(UpdateCoordinatorTest, ManualCheckTransitionsToCheckingAndBlocksReentry) {
    coordinator_->checkForUpdates();

    EXPECT_EQ(updateChecker_.checkForUpdatesCallCount, 1);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Checking);
    EXPECT_FALSE(view_.lastUpdateState.canCheckNow);
    EXPECT_FALSE(settingsController_->lastUpdateCheckUtc().isEmpty());
    EXPECT_FALSE(view_.lastUpdateState.lastCheckUtc.isEmpty());

    // Re-entering while Checking must be ignored.
    coordinator_->checkForUpdates();
    EXPECT_EQ(updateChecker_.checkForUpdatesCallCount, 1);
}

TEST_F(UpdateCoordinatorTest, AutoCheckSkipsWhenDisabledAndLegacyReadsFallback) {
    settingsController_->setAutoCheckUpdate(false);

    coordinator_->triggerAutoCheckIfNeeded();

    EXPECT_EQ(updateChecker_.checkForUpdatesCallCount, 0);
    EXPECT_TRUE(settingsController_->lastUpdateCheckUtc().isEmpty());

    // Read-only legacy fallback when FakeSettingsService only holds old key.
    tests::mocks::FakeSettingsService legacyNeverSettings;
    legacyNeverSettings.setValue(QString::fromLatin1(core::common::settings_keys::legacy::kAppUpdateCheckFrequency),
                                 QStringLiteral("never"));
    const core::common::SettingsController legacyNeverCtrl(&legacyNeverSettings);
    EXPECT_FALSE(legacyNeverCtrl.autoCheckUpdate());

    tests::mocks::FakeSettingsService legacyWeeklySettings;
    legacyWeeklySettings.setValue(QString::fromLatin1(core::common::settings_keys::legacy::kAppUpdateCheckFrequency),
                                  QStringLiteral("weekly"));
    const core::common::SettingsController legacyWeeklyCtrl(&legacyWeeklySettings);
    EXPECT_TRUE(legacyWeeklyCtrl.autoCheckUpdate());
}

TEST_F(UpdateCoordinatorTest, WindowsAutoInstallLifecycleWaitsForUserInstallClickBeforeQuit) {
    coordinator_->setCurrentLocale(QStringLiteral("zh_CN"));
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);

    EXPECT_TRUE(coordinator_->updateAvailable());
    EXPECT_TRUE(view_.updateIndicatorVisible);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
    EXPECT_EQ(view_.lastUpdateState.installMode, core::update::UpdateInstallMode::AutomaticInstaller);
    EXPECT_TRUE(view_.lastUpdateState.canCheckNow);

    coordinator_->startSilentUpdate();
    EXPECT_EQ(updateManager_.startUpdateCallCount, 1);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Downloading);
    EXPECT_FALSE(view_.lastUpdateState.canCheckNow);

    updateManager_.emitDownloadProgress(65);
    EXPECT_EQ(view_.lastUpdateState.progressPercent, 65);

    updateManager_.emitVerifyingUpdate();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Verifying);

    // Verification completion must pause in ReadyToInstall — never auto-launch or quit.
    updateManager_.emitUpdateReadyToInstall(QStringLiteral("staged/update.exe"));
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::ReadyToInstall);
    EXPECT_FALSE(view_.lastUpdateState.canCheckNow);
    EXPECT_EQ(updateManager_.launchInstallerCallCount, 0);
    EXPECT_EQ(requestQuitCallCount, 0);

    // Re-check blocked while ReadyToInstall.
    coordinator_->checkForUpdates();
    EXPECT_EQ(updateChecker_.checkForUpdatesCallCount, 1);

    // User clicks "Install & Restart Now".
    coordinator_->installPreparedUpdate();
    EXPECT_EQ(updateManager_.launchInstallerCallCount, 1);
    EXPECT_EQ(updateManager_.lastLaunchedTaskFile, QStringLiteral("staged/update.exe"));
    EXPECT_EQ(updateManager_.lastLaunchedLangCode, QStringLiteral("zh_CN"));
    EXPECT_EQ(requestQuitCallCount, 1);
}

TEST_F(UpdateCoordinatorTest, ManualRecheckAfterAvailableQueriesFreshAndClearsIndicatorWhenUpToDate) {
    settingsController_->setAutoCheckUpdate(true);
    settingsController_->setUpdateChannel(core::update::UpdateChannel::Prerelease);
    coordinator_->triggerAutoCheckIfNeeded();
    EXPECT_EQ(updateChecker_.channel(), core::update::UpdateChannel::Prerelease);
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);
    ASSERT_TRUE(coordinator_->updateAvailable());
    ASSERT_TRUE(view_.updateIndicatorVisible);

    // Manual Check Now must perform a fresh query rather than short-circuiting.
    coordinator_->checkForUpdates();
    EXPECT_EQ(updateChecker_.checkForUpdatesCallCount, 2);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Checking);

    updateChecker_.emitNoUpdateAvailable(QStringLiteral("1.1.0"));
    EXPECT_FALSE(coordinator_->updateAvailable());
    EXPECT_FALSE(view_.updateIndicatorVisible);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::UpToDate);
    EXPECT_EQ(view_.lastUpdateState.currentVersion, QStringLiteral("1.1.0"));
    EXPECT_TRUE(view_.lastUpdateState.canCheckNow);
}

TEST_F(UpdateCoordinatorTest, DownloadOnlyPlatformFallsBackToOpenDownloadPage) {
    updateManager_.installMode_ = core::update::UpdateInstallMode::DownloadOnly;

    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.dmg"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);

    EXPECT_TRUE(coordinator_->updateAvailable());
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
    EXPECT_EQ(view_.lastUpdateState.installMode, core::update::UpdateInstallMode::DownloadOnly);
    EXPECT_EQ(view_.lastUpdateState.guidance, core::update::UpdateGuidance::OpenDownloadPage);
    EXPECT_EQ(view_.lastUpdateState.downloadUrl, QStringLiteral("https://example.com/setup.dmg"));
}

TEST_F(UpdateCoordinatorTest, TerminalCommandGuidancePopulatesLinuxCommandAndSha) {
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QString(),
                                       QString(),
                                       QString(),
                                       QStringLiteral("https://example.com/Modbus-Tools-v1.1.0-linux-x86_64.tar.gz"),
                                       QStringLiteral("https://example.com/releases/tag/v1.1.0"),
                                       core::update::UpdateGuidance::TerminalCommand,
                                       QStringLiteral("abc123"));

    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
    EXPECT_EQ(view_.lastUpdateState.guidance, core::update::UpdateGuidance::TerminalCommand);
    EXPECT_TRUE(view_.lastUpdateState.linuxCommand.contains(QStringLiteral("sha256sum -c")));
    EXPECT_TRUE(view_.lastUpdateState.linuxCommand.contains(QStringLiteral("abc123")));
    EXPECT_TRUE(view_.lastUpdateState.linuxCommand.contains(QCoreApplication::applicationDirPath()));
    EXPECT_EQ(view_.lastUpdateState.linuxSha256, QStringLiteral("abc123"));
    EXPECT_EQ(view_.lastUpdateState.downloadUrl, QStringLiteral("https://example.com/releases/tag/v1.1.0"));
}

TEST_F(UpdateCoordinatorTest, TerminalCommandWithoutPackageAssetDegradesToOpenDownloadPage) {
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QString(),
                                       QString(),
                                       QString(),
                                       QStringLiteral("https://example.com/releases/tag/v1.1.0"),
                                       QStringLiteral("https://example.com/releases/tag/v1.1.0"),
                                       core::update::UpdateGuidance::TerminalCommand);

    EXPECT_EQ(view_.lastUpdateState.guidance, core::update::UpdateGuidance::OpenDownloadPage);
    EXPECT_TRUE(view_.lastUpdateState.linuxCommand.isEmpty());
}

TEST_F(UpdateCoordinatorTest, TerminalCommandWithMissingDigestSurfacesWarningInCommand) {
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QString(),
                                       QString(),
                                       QString(),
                                       QStringLiteral("https://example.com/Modbus-Tools-v1.1.0-linux-x86_64.tar.gz"),
                                       QStringLiteral("https://example.com/releases/tag/v1.1.0"),
                                       core::update::UpdateGuidance::TerminalCommand,
                                       QString());

    EXPECT_EQ(view_.lastUpdateState.guidance, core::update::UpdateGuidance::TerminalCommand);
    EXPECT_TRUE(view_.lastUpdateState.linuxCommand.contains(QStringLiteral("WARNING")));
    EXPECT_TRUE(view_.lastUpdateState.linuxSha256.isEmpty());
}

TEST_F(UpdateCoordinatorTest, CancelDuringDownloadReturnsToAvailableAndIgnoresLateFailure) {
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);

    coordinator_->startSilentUpdate();
    ASSERT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Downloading);

    coordinator_->cancelUpdate();
    EXPECT_EQ(updateManager_.cancelUpdateCallCount, 1);

    updateManager_.emitUpdateCanceled();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
    EXPECT_TRUE(view_.lastUpdateState.canCheckNow);

    // Late failure after cancel must not transition into Error.
    updateManager_.emitUpdateFailed(QStringLiteral("Stale error"));
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
}

TEST_F(UpdateCoordinatorTest, DownloadAndLaunchFailuresSurfaceInlineError) {
    coordinator_->checkForUpdates();
    updateChecker_.emitCheckFailed(QStringLiteral("Network unreachable"));
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Error);
    EXPECT_EQ(view_.lastUpdateState.statusMessage, QStringLiteral("Network unreachable"));
    EXPECT_TRUE(view_.lastUpdateState.canCheckNow);

    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);
    coordinator_->startSilentUpdate();
    updateManager_.emitUpdateReadyToInstall(QStringLiteral("staged/update.exe"));

    updateManager_.launchInstallerResult = false;
    updateManager_.launchInstallerError = QStringLiteral("Elevation denied");
    coordinator_->installPreparedUpdate();
    EXPECT_EQ(requestQuitCallCount, 0);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Error);
    EXPECT_EQ(view_.lastUpdateState.statusMessage, QStringLiteral("Elevation denied"));
}

TEST_F(UpdateCoordinatorTest, ChannelChangeResetsStaleAvailableStateAndIgnoresBusyPhase) {
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);
    ASSERT_TRUE(coordinator_->updateAvailable());
    ASSERT_TRUE(view_.updateIndicatorVisible);
    ASSERT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);

    // Switching channels clears stale availability & badge from previous channel.
    coordinator_->onUpdateChannelChanged();
    EXPECT_FALSE(coordinator_->updateAvailable());
    EXPECT_FALSE(view_.updateIndicatorVisible);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Idle);
    EXPECT_TRUE(view_.lastUpdateState.canCheckNow);

    // Switching channels while Downloading does not clobber active transfer.
    coordinator_->checkForUpdates();
    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.0"),
                                       QStringLiteral("1.1.0"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller);
    coordinator_->startSilentUpdate();
    ASSERT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Downloading);
    coordinator_->onUpdateChannelChanged();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Downloading);
    EXPECT_FALSE(view_.lastUpdateState.canCheckNow);
}

TEST_F(UpdateCoordinatorTest, ReleaseNotesPropagateThroughActivePhasesAndClearOnResetOrChannelChange) {
    const QString notes = QStringLiteral("## Changes\n- Better diagnostics");
    coordinator_->checkForUpdates();
    EXPECT_TRUE(view_.lastUpdateState.releaseNotes.isEmpty());

    updateChecker_.emitUpdateAvailable(QStringLiteral("1.0.6"),
                                       QStringLiteral("1.0.8"),
                                       QStringLiteral("https://example.com/update-only.exe"),
                                       QStringLiteral("sha256"),
                                       QStringLiteral("https://example.com/checksums.txt"),
                                       QStringLiteral("https://example.com/setup.exe"),
                                       QStringLiteral("https://example.com/releases"),
                                       core::update::UpdateGuidance::AutomaticInstaller,
                                       QString(),
                                       notes);
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
    EXPECT_EQ(view_.lastUpdateState.releaseNotes, notes);

    coordinator_->startSilentUpdate();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Downloading);
    EXPECT_EQ(view_.lastUpdateState.releaseNotes, notes);

    updateManager_.emitVerifyingUpdate();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Verifying);
    EXPECT_EQ(view_.lastUpdateState.releaseNotes, notes);

    updateManager_.emitUpdateReadyToInstall(QStringLiteral("staged/update.exe"));
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::ReadyToInstall);
    EXPECT_EQ(view_.lastUpdateState.releaseNotes, notes);

    // Cancel returns to Available keeping notes; channel change clears notes cleanly.
    updateManager_.emitUpdateCanceled();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Available);
    EXPECT_EQ(view_.lastUpdateState.releaseNotes, notes);

    coordinator_->onUpdateChannelChanged();
    EXPECT_EQ(view_.lastUpdateState.phase, UpdateInlinePhase::Idle);
    EXPECT_TRUE(view_.lastUpdateState.releaseNotes.isEmpty());
}

} // namespace
