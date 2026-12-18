// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QObject>
#include <QString>
#include <functional>
#include "update/UpdateManager.h"

namespace core::common {
class SettingsController;
}

namespace core::update {
class UpdateChecker;
}

namespace ui::application {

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
    QString releaseNotes;
    bool canCheckNow = true;
};

// Role: View contract for sidebar update indicator and inline update status rendering.
// Thread-safety: Must be called exclusively from the GUI thread.
// Ownership: Interface only; implementers owned by UI hierarchy.
class IUpdateInteractionView {
public:
    virtual ~IUpdateInteractionView() = default;

    virtual void setUpdateIndicatorVisible(bool visible) = 0;
    virtual void setUpdateState(const UpdateInlineState& state) = 0;
};

// Role: Coordinates update checking, asynchronous inline state transitions, download/verification, and install launch.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Owned by MainWindow via unique_ptr.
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
    virtual void onUpdateChannelChanged();

    void startSilentUpdate();
    void cancelUpdate();
    void installPreparedUpdate();

    [[nodiscard]] bool updateAvailable() const;
    [[nodiscard]] UpdateInlineState currentState() const;

private:
    [[nodiscard]] bool isBusyPhase() const noexcept;
    [[nodiscard]] UpdateInlineState buildAvailableState() const;
    void pushState(UpdateInlineState nextState);
    void performUpdateCheck(bool manual);
    [[nodiscard]] bool shouldAutoCheckUpdates() const;
    void handleUpdateAvailable(const core::update::UpdateInfo& info);
    void handleNoUpdateAvailable(const QString& currentVersion);
    void handleCheckFailed(const QString& reason);
    void handleUpdateReadyToInstall(const QString& taskFile);
    void handleUpdateFailed(const QString& error);
    void handleUpdateCanceled();

    IUpdateInteractionView* view_ = nullptr;
    std::function<void()> requestQuit_;
    core::update::UpdateChecker* updateChecker_ = nullptr;
    core::update::UpdateManager* updateManager_ = nullptr;
    core::common::SettingsController* settingsController_ = nullptr;
    QString currentLocale_ = QStringLiteral("en_US");
    bool updateAvailable_ = false;
    bool checkingUpdateManually_ = false;
    core::update::UpdateInfo pendingUpdateInfo_;
    QString pendingTaskFile_;
    UpdateInlineState currentState_;
};

} // namespace ui::application
