// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QObject>
#include <QString>
#include <functional>
#include "update/UpdateManager.h"

class QUrl;

namespace core::common {
class SettingsController;
}

namespace core::update {
class UpdateChecker;
}

namespace ui::application {

enum class UpdatePromptChoice {
    Cancel,
    StartSilentUpdate,
    DownloadFullPackage,
    OpenDownloadPage
};

enum class UpdateInlinePhase {
    Idle,
    Checking,
    UpToDate,
    Available,
    Downloading,
    Verifying,
    ReadyToInstall,
    Error
};

// Role: Immutable snapshot pushed from UpdateCoordinator to inline update UI.
// Thread-safety: Value type; safe to pass by value/const-ref on GUI thread.
// Ownership: Self-contained value object.
struct UpdateInlineState {
    UpdateInlinePhase phase = UpdateInlinePhase::Idle;
    core::update::UpdateGuidance guidance = core::update::UpdateGuidance::OpenDownloadPage;
    core::update::UpdateInstallMode installMode = core::update::UpdateInstallMode::DownloadOnly;
    QString currentVersion;
    QString latestVersion;
    int progressPercent = 0;
    QString statusMessage;
    QString lastCheckUtc;
    QString linuxCommand;
    QString linuxSha256;
    QString downloadUrl;
    bool canCheckNow = true;
};

// Role: View contract for update prompt dialogs and progress indication.
// Thread-safety: Must be called exclusively from the GUI thread.
// Ownership: Interface only; implementers owned by UI hierarchy.
class IUpdateInteractionView {
public:
    virtual ~IUpdateInteractionView() = default;

    virtual void setUpdateCheckActionEnabled(bool enabled) = 0;
    virtual void setUpdateIndicatorVisible(bool visible) = 0;
    virtual void showUpdateInfoMessage(const QString& title, const QString& message) = 0;
    virtual void showUpdateWarningMessage(const QString& title, const QString& message) = 0;
    virtual void showUpdateCriticalMessage(const QString& title, const QString& message) = 0;
    virtual bool confirmOpenDownloadPage(const QString& latestVersion) = 0;
    /// Presents the copy-ready terminal command sequence for applying the
    /// update in place (guidance == TerminalCommand). |releaseUrl| backs the
    /// "open download page" fallback action inside the dialog.
    virtual void showUpdateCommandDialog(const QString& latestVersion,
                                         const QString& command,
                                         const QString& releaseUrl) = 0;
    virtual UpdatePromptChoice promptUpdateAction(const QString& currentVersion, const QString& latestVersion) = 0;
    virtual void showUpdateProgress(std::function<void()> onCancel) = 0;
    virtual void updateProgress(int percent, const QString& message) = 0;
    virtual void hideUpdateProgress() = 0;
};

// Role: Coordinates update checking, user prompts, download progress, and restart dispatch.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Owned by MainWindow via QObject parent-child hierarchy.
class UpdateCoordinator : public QObject {
    Q_OBJECT

public:
    // requestQuit: Callback invoked on GUI thread after updater launch; target must outlive coordinator.
    explicit UpdateCoordinator(IUpdateInteractionView* view,
                               std::function<void()> requestQuit,
                               core::update::UpdateChecker* updateChecker,
                               core::update::UpdateManager* updateManager,
                               core::common::SettingsController* settingsController,
                               QObject* parent = nullptr);

    /// Virtual test seam: AppLifecycleCoordinatorTest mocks these entry
    /// points to verify delegation without driving real update flows.
    virtual void setCurrentLocale(const QString& locale);
    virtual void checkForUpdates();
    virtual void triggerAutoCheckIfNeeded();
    virtual void refreshIndicators();

    [[nodiscard]] bool updateAvailable() const;

private:
    void performUpdateCheck(bool manual);
    bool shouldAutoCheckUpdates() const;
    void handleUpdateAvailable(const core::update::UpdateInfo& info);
    void handleNoUpdateAvailable(const QString& currentVersion);
    void handleCheckFailed(const QString& reason);
    void handleUpdateReadyToInstall(const QString& taskFile);
    void handleUpdateFailed(const QString& error);
    void promptUpdateAction(const QString& currentVersion);
    void startSilentUpdate();

    IUpdateInteractionView* view_ = nullptr;
    std::function<void()> requestQuit_;
    core::update::UpdateChecker* updateChecker_ = nullptr;
    core::update::UpdateManager* updateManager_ = nullptr;
    core::common::SettingsController* settingsController_ = nullptr;
    QString currentLocale_ = QStringLiteral("en_US");
    bool updateAvailable_ = false;
    bool checkingUpdateManually_ = false;
    core::update::UpdateInfo pendingUpdateInfo_;
};

} // namespace ui::application
