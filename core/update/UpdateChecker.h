// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QJsonArray>
#include <QObject>
#include <QPointer>

class QNetworkAccessManager;
class QNetworkReply;
class QString;

namespace core::update {

struct ReleaseInfo;
struct UpdateInfo;

/// Role: Fetches GitHub release metadata over QtNetwork and emits update availability signals.
/// Thread-safety: Single-threaded (bound to owner thread; QNetworkReply callbacks delivered on owner thread).
/// Ownership: QObject-owned by caller (MainWindow) or test harness.
class UpdateChecker : public QObject {
    Q_OBJECT

public:
    explicit UpdateChecker(QObject* parent = nullptr);
    /// Virtual test seam: unit tests substitute FakeUpdateChecker to
    /// intercept checks without touching the network.
    virtual void checkForUpdates();

    /// Parses GitHub releases JSON payload and emits updateAvailable, noUpdateAvailable, or checkFailed.
    void handleReleasesPayload(const QByteArray& rawData);
    [[nodiscard]] bool isCheckInProgress() const noexcept { return !activeReply_.isNull(); }

    static QString currentVersion();
    static QString packagePlatform();
    static QString releasePageUrl();

    /// Runtime opt-in gate for the prerelease update channel: re-reads the
    /// MODBUS_TOOLS_PRERELEASE environment variable on every check. Returns
    /// true only when the variable is set to "1" or "true" (case-insensitive);
    /// unset, empty, "0" and "false" all resolve to false. This replaces the
    /// retired MODBUS_TOOLS_INCLUDE_PRERELEASE compile-time option, which
    /// permanently burned the channel choice into the distributed binary.
    static bool includePrereleaseOptIn();

signals:
    void updateAvailable(const core::update::UpdateInfo& info);
    void noUpdateAvailable(const QString& currentVersion);
    void checkFailed(const QString& reason);

private:
    QNetworkAccessManager* networkManager_ = nullptr;
    QPointer<QNetworkReply> activeReply_;
};

} // namespace core::update
