// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "UpdateChecker.h"

#include "Config.h"
#include "PlatformReleaseAssetStrategy.h"
#include "ReleaseParser.h"
#include "UpdateManager.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStringList>
#include <QUrl>
#include <QtGlobal>
#include <algorithm>
#include <spdlog/spdlog.h>

namespace {

#ifndef MODBUS_TOOLS_APP_VERSION
#error "MODBUS_TOOLS_APP_VERSION must be defined by CMake"
#endif

#ifndef MODBUS_TOOLS_RELEASES_API_URL
#define MODBUS_TOOLS_RELEASES_API_URL "https://api.github.com/repos/mingyucheng692/Modbus-Tools/releases"
#endif

#ifndef MODBUS_TOOLS_RELEASES_PAGE_URL
#define MODBUS_TOOLS_RELEASES_PAGE_URL "https://github.com/mingyucheng692/Modbus-Tools/releases"
#endif

#ifndef MODBUS_TOOLS_PLATFORM
#define MODBUS_TOOLS_PLATFORM "windows-x86_64"
#endif

} // namespace

namespace core::update {

QString updateChannelToKey(UpdateChannel channel) noexcept {
    switch (channel) {
    case UpdateChannel::Prerelease:
        return QString::fromLatin1(config::App::kUpdateChannelPrerelease);
    case UpdateChannel::Stable:
    default:
        return QString::fromLatin1(config::App::kUpdateChannelStable);
    }
}

UpdateChannel updateChannelFromKey(const QString& key) noexcept {
    const QString normalized = key.trimmed();
    if (normalized.compare(QLatin1StringView(config::App::kUpdateChannelPrerelease), Qt::CaseInsensitive) == 0) {
        return UpdateChannel::Prerelease;
    }
    return UpdateChannel::Stable;
}

UpdateChecker::UpdateChecker(QObject* parent)
    : QObject(parent),
      networkManager_(new QNetworkAccessManager(this)) {
}

void UpdateChecker::checkForUpdates() {
    if (activeReply_) {
        SPDLOG_DEBUG("UpdateChecker: Update check already in flight; ignoring duplicate request.");
        return;
    }

    const UpdateChannel requestChannel = channel_;
    const bool includePrerelease = resolveIncludePrerelease(requestChannel);
    SPDLOG_INFO("UpdateChecker: Checking for updates at {} (channel={}, includePrerelease={})",
                MODBUS_TOOLS_RELEASES_API_URL,
                updateChannelToKey(requestChannel).toStdString(),
                includePrerelease);
    QNetworkRequest request(QUrl(QStringLiteral(MODBUS_TOOLS_RELEASES_API_URL)));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Modbus-Tools/%1").arg(currentVersion()));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(config::Update::kCheckTransferTimeoutMs);

    QNetworkReply* reply = networkManager_->get(request);
    activeReply_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, requestChannel]() {
        if (activeReply_ == reply) {
            activeReply_.clear();
        }
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const QString error = reply->errorString();
            SPDLOG_ERROR("UpdateChecker: Network error checking for updates: {}", error.toStdString());
            emit checkFailed(error);
            return;
        }
        handleReleasesPayloadForChannel(reply->readAll(), requestChannel);
    });
}

void UpdateChecker::handleReleasesPayload(const QByteArray& rawData) {
    handleReleasesPayloadForChannel(rawData, channel_);
}

void UpdateChecker::handleReleasesPayloadForChannel(const QByteArray& rawData, UpdateChannel requestChannel) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(rawData, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        const QString reason = (parseError.error != QJsonParseError::NoError)
            ? tr("Invalid release metadata JSON: %1").arg(parseError.errorString())
            : tr("Invalid release metadata format");
        SPDLOG_ERROR("UpdateChecker: Payload parse error: {}", reason.toStdString());
        emit checkFailed(reason);
        return;
    }

    const std::string jsonStr(rawData.constData(), rawData.size());
    const bool includePrerelease = resolveIncludePrerelease(requestChannel);
    const std::string channelName = updateChannelToKey(requestChannel).toStdString();
    const auto releases = release_parser::parseReleases(jsonStr, includePrerelease);
    if (releases.empty()) {
        SPDLOG_INFO("UpdateChecker: No matching releases found (Current: v{}, channel={}, includePrerelease={})",
                    currentVersion().toStdString(), channelName, includePrerelease);
        emit noUpdateAvailable(currentVersion());
        return;
    }

    const auto latestRelease = std::max_element(
        releases.cbegin(), releases.cend(),
        [](const ReleaseInfo& lhs, const ReleaseInfo& rhs) {
            return release_parser::compareVersions(lhs.tagName, rhs.tagName) < 0;
        });

    const QString latestVersion = QString::fromStdString(
        release_parser::normalizeVersion(latestRelease->tagName));
    if (latestVersion.isEmpty()) {
        emit checkFailed(tr("Release tag is missing"));
        return;
    }

    const QString curVer = currentVersion();
    const int cmp = release_parser::compareVersions(latestRelease->tagName, curVer.toStdString());
    if (cmp > 0) {
        SPDLOG_INFO("UpdateChecker: New version available: v{} (Current: v{}, channel={})",
                    latestVersion.toStdString(), curVer.toStdString(), channelName);
        emit updateAvailable(buildUpdateInfo(
            *latestRelease, curVer, latestVersion, packagePlatform(), releasePageUrl()));
        return;
    }

    SPDLOG_INFO("UpdateChecker: No new version available (Current: v{}, Latest matched: v{}, channel={})",
                curVer.toStdString(), latestVersion.toStdString(), channelName);
    emit noUpdateAvailable(curVer);
}

QString UpdateChecker::currentVersion() {
    QString appVersion = QCoreApplication::applicationVersion().trimmed();
    if (!appVersion.isEmpty()) {
        return appVersion;
    }
    return QStringLiteral(MODBUS_TOOLS_APP_VERSION);
}

QString UpdateChecker::packagePlatform() {
    return QStringLiteral(MODBUS_TOOLS_PLATFORM);
}

QString UpdateChecker::releasePageUrl() {
    return QStringLiteral(MODBUS_TOOLS_RELEASES_PAGE_URL);
}

bool UpdateChecker::includePrereleaseOptIn() {
    if (!qEnvironmentVariableIsSet("MODBUS_TOOLS_PRERELEASE")) {
        return false;
    }
    const QString value = qEnvironmentVariable("MODBUS_TOOLS_PRERELEASE").trimmed();
    return value.compare(QLatin1String("1"), Qt::CaseInsensitive) == 0 ||
           value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
}

bool UpdateChecker::resolveIncludePrerelease(UpdateChannel channel) {
    if (qEnvironmentVariableIsSet("MODBUS_TOOLS_PRERELEASE")) {
        return includePrereleaseOptIn();
    }
    return includesPrerelease(channel);
}

} // namespace core::update
