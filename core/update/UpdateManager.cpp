// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "UpdateManager.h"
#include "../Config.h"
#include "PlatformUpdateInstallStrategy.h"
#include "ReleaseParser.h"
#include "infra/platform/PathResolver.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QStringList>
#include <QtConcurrent/QtConcurrent>
#include <QFutureWatcher>
#include <spdlog/spdlog.h>

namespace core::update {

UpdateInfo buildUpdateInfo(const ReleaseInfo& release,
                           const QString& currentVer,
                           const QString& latestVersion,
                           const QString& platform,
                           const QString& fallbackPageUrl) {
    QString releaseUrl = QString::fromStdString(release.htmlUrl);
    if (releaseUrl.isEmpty()) {
        releaseUrl = fallbackPageUrl;
    }

    const QJsonDocument document = QJsonDocument::fromJson(QByteArray::fromStdString(release.jsonBody));
    const QJsonObject releaseObj = document.object();
    const QJsonArray assets = releaseObj.value(QStringLiteral("assets")).toArray();
    const QString releaseNotes = releaseObj.value(QStringLiteral("body")).toString().trimmed();
    const auto artifactLayout = release_asset::layoutForPackage(latestVersion, platform);

    QString updateOnlyUrl;
    QString updateOnlySha256;
    QString checksumsUrl;
    for (const QJsonValue& assetValue : assets) {
        if (!assetValue.isObject()) {
            continue;
        }
        const QJsonObject asset = assetValue.toObject();
        const QString assetName = asset.value(QStringLiteral("name")).toString();
        const QString assetUrl = asset.value(QStringLiteral("browser_download_url")).toString();
        if (!artifactLayout.updateOnlyAssetName.isEmpty() &&
            assetName.compare(artifactLayout.updateOnlyAssetName, Qt::CaseInsensitive) == 0) {
            updateOnlyUrl = assetUrl;
            updateOnlySha256 = release_asset::digestSha256(asset);
        } else if (assetName.compare(QStringLiteral("sha256sums.txt"), Qt::CaseInsensitive) == 0) {
            checksumsUrl = assetUrl;
        }
    }

    const auto fullPkg = release_asset::resolveFullPackageUrl(assets, artifactLayout, releaseUrl);
    return UpdateInfo{
        currentVer, latestVersion, updateOnlyUrl, updateOnlySha256, checksumsUrl,
        fullPkg.url, releaseUrl, fullPkg.sha256, artifactLayout.guidance, releaseNotes
    };
}

namespace {

struct ChecksumResult {
    bool success = false;
    QString error;
    QString expected;
    QString actual;
};

ChecksumResult computeSha256WithCancel(const QString& filePath,
                                       const QString& expectedSha,
                                       const QString& checksumsPath,
                                       const QString& targetFileName,
                                       const std::shared_ptr<std::atomic_bool>& cancelToken) {
    QString actualSha;
    QString resolvedExpectedSha = expectedSha.trimmed().toLower();

    // Resolve expected SHA from file if needed
    if (resolvedExpectedSha.isEmpty() && !checksumsPath.isEmpty()) {
        QFile file(checksumsPath);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
            const QRegularExpression pattern(QStringLiteral("^\\s*([a-fA-F0-9]{64})\\s+\\*?(.+?)\\s*$"));
            for (const QString& line : lines) {
                const QRegularExpressionMatch match = pattern.match(line);
                if (match.hasMatch()) {
                    const QString fileName = QFileInfo(match.captured(2).trimmed()).fileName();
                    if (fileName.compare(targetFileName, Qt::CaseInsensitive) == 0) {
                        resolvedExpectedSha = match.captured(1).toLower();
                        break;
                    }
                }
            }
        }
    }

    if (resolvedExpectedSha.isEmpty()) {
        return {false, UpdateManager::tr("Missing or invalid expected checksum"), {}, {}};
    }

    if (cancelToken && cancelToken->load(std::memory_order_relaxed)) {
        return {false, UpdateManager::tr("Canceled"), {}, {}};
    }

    // Calculate actual SHA with block-by-block reading for responsive cancellation
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {false, UpdateManager::tr("Failed to open file for checksum calculation"), {}, {}};
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    constexpr qint64 kChunkSize = 64 * 1024;
    while (!file.atEnd()) {
        if (cancelToken && cancelToken->load(std::memory_order_relaxed)) {
            return {false, UpdateManager::tr("Canceled"), {}, {}};
        }
        const QByteArray chunk = file.read(kChunkSize);
        if (chunk.isEmpty() && !file.atEnd()) {
            return {false, UpdateManager::tr("Failed to read file chunk"), {}, {}};
        }
        hash.addData(chunk);
    }

    actualSha = hash.result().toHex();
    if (actualSha.isEmpty()) {
        return {false, UpdateManager::tr("Failed to calculate file checksum"), {}, {}};
    }

    if (actualSha.compare(resolvedExpectedSha, Qt::CaseInsensitive) != 0) {
        return {false,
                UpdateManager::tr("Checksum mismatch. Expected: %1, Actual: %2").arg(resolvedExpectedSha, actualSha),
                resolvedExpectedSha,
                actualSha};
    }

    return {true, {}, resolvedExpectedSha, actualSha};
}

} // anonymous namespace

UpdateManager::UpdateManager(QObject* parent,
                             std::unique_ptr<infra::platform::IPlatformProcessRunner> processRunner,
                             std::unique_ptr<PlatformUpdateInstallStrategy> installStrategy,
                             const infra::platform::PathResolver* pathResolver)
    : QObject(parent),
      networkManager_(new QNetworkAccessManager(this)),
      cancelToken_(std::make_shared<std::atomic_bool>(false)),
      processRunner_(std::move(processRunner)),
      installStrategy_(std::move(installStrategy)),
      pathResolver_(pathResolver) {
    if (!processRunner_) {
        processRunner_ = infra::platform::createDefaultPlatformProcessRunner();
    }
    if (!installStrategy_) {
        installStrategy_ = createPlatformUpdateInstallStrategy(pathResolver);
    }
}

UpdateManager::~UpdateManager() {
    cancelToken_->store(true);
    if (currentReply_) {
        currentReply_->disconnect(this);
        currentReply_->abort();
        currentReply_ = nullptr;
    }
}

UpdateInstallMode UpdateManager::installMode() const noexcept
{
    if (!installStrategy_) {
        return UpdateInstallMode::DownloadOnly;
    }
    return installStrategy_->installMode(processRunner_.get());
}

void UpdateManager::startUpdate(const QUrl& updateUrl,
                                const QString& expectedSha,
                                const QString& checksumsUrl,
                                const QString& latestVersion) {
    if (cancelToken_) {
        cancelToken_->store(true);
    }
    const QPointer<QNetworkReply> previousReply = currentReply_;
    currentReply_.clear();
    if (previousReply) {
        previousReply->disconnect(this);
        previousReply->abort();
        previousReply->deleteLater();
    }
    if (outputFile_ && outputFile_->isOpen()) {
        outputFile_->close();
    }
    cancelToken_ = std::make_shared<std::atomic_bool>(false);
    const auto runToken = cancelToken_;
    pendingLatestVersion_ = latestVersion;

    // Staging area lives next to the executable (portable-only deployment,
    // PathResolver facade); a null resolver (unit tests) falls back to the
    // default resolver rooted at QCoreApplication::applicationDirPath().
    const QDir workingDir(updateStagingDir());
    if (!workingDir.exists() && !workingDir.mkpath(QStringLiteral("."))) {
        emit updateFailed(tr("Failed to create update directory"));
        return;
    }

    const QString updateFileName = QFileInfo(updateUrl.path()).fileName();
    if (updateFileName.isEmpty()) {
        emit updateFailed(tr("Invalid update URL"));
        return;
    }

    const QString updateFilePath = workingDir.filePath(updateFileName);

    SPDLOG_INFO("UpdateManager: Starting download from {}", updateUrl.toString().toStdString());

    downloadAsset(updateUrl, updateFilePath, runToken,
                  [this, updateFilePath, expectedSha, checksumsUrl, runToken](bool success, const QString& error) {
        if (runToken != cancelToken_) {
            return;
        }
        if (!success) {
            if (!runToken->load()) {
                emit updateFailed(error);
            }
            return;
        }

        if (expectedSha.isEmpty() && !checksumsUrl.isEmpty()) {
            const QString checksumsPath = QFileInfo(updateFilePath).dir().filePath("sha256sums.txt");
            downloadAsset(QUrl(checksumsUrl), checksumsPath, runToken,
                          [this, updateFilePath, checksumsPath, runToken](bool csSuccess, const QString& csError) {
                if (runToken != cancelToken_) {
                    return;
                }
                if (!csSuccess) {
                    if (!runToken->load()) {
                        emit updateFailed(csError);
                    }
                    return;
                }
                processDownloadedUpdate(updateFilePath, QString(), checksumsPath, runToken);
            });
            return;
        }

        SPDLOG_INFO("UpdateManager: Download finished, starting verification...");
        processDownloadedUpdate(updateFilePath, expectedSha, QString(), runToken);
    });
}

void UpdateManager::cancelUpdate() {
    if (cancelToken_) {
        cancelToken_->store(true);
    }
    if (currentReply_) {
        currentReply_->abort();
    }
}

void UpdateManager::downloadAsset(const QUrl& url,
                                  const QString& filePath,
                                  const std::shared_ptr<std::atomic_bool>& runToken,
                                  const std::function<void(bool, const QString&)>& onFinished) {
    if (currentReply_) {
        const QPointer<QNetworkReply> staleReply = currentReply_;
        currentReply_.clear();
        staleReply->disconnect(this);
        staleReply->abort();
        staleReply->deleteLater();
    }

    outputFile_ = std::make_unique<QFile>(filePath);
    if (!outputFile_->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        onFinished(false, tr("Failed to open local file for writing"));
        return;
    }

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QPointer<QNetworkReply> reply = networkManager_->get(request);
    currentReply_ = reply;

    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (reply && reply == currentReply_ && outputFile_) {
            outputFile_->write(reply->readAll());
        }
    });

    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64 total) {
        if (reply && reply == currentReply_ && total > 0) {
            emit downloadProgress(static_cast<int>((received * 100) / total));
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, runToken, onFinished]() {
        onDownloadFinished(reply, runToken, onFinished);
    });
}

void UpdateManager::onDownloadFinished(const QPointer<QNetworkReply>& reply,
                                       const std::shared_ptr<std::atomic_bool>& runToken,
                                       const std::function<void(bool, const QString&)>& onFinished) {
    if (!reply) return;
    const bool isCurrent = (reply == currentReply_) && (runToken == cancelToken_);
    if (reply == currentReply_) {
        currentReply_.clear();
    }
    reply->deleteLater();
    if (!isCurrent) {
        return;
    }

    const bool canceled = (runToken && runToken->load()) ||
                          (reply->error() == QNetworkReply::OperationCanceledError);
    if (reply->error() != QNetworkReply::NoError) {
        const QString error = reply->errorString();
        if (outputFile_) {
            outputFile_->close();
        }
        if (canceled) {
            emit updateCanceled();
        } else {
            onFinished(false, error);
        }
        return;
    }
    if (outputFile_) {
        outputFile_->write(reply->readAll());
        outputFile_->close();
    }
    onFinished(true, {});
}

void UpdateManager::processDownloadedUpdate(const QString& updateFilePath,
                                            const QString& expectedSha,
                                            const QString& checksumsPath,
                                            const std::shared_ptr<std::atomic_bool>& runToken) {
    emit verifyingUpdate();
    const QString fileName = QFileInfo(updateFilePath).fileName();
    const QString latestVersion = pendingLatestVersion_;
    auto* watcher = new QFutureWatcher<ChecksumResult>(this);
    const QPointer<UpdateManager> weakThis(this);

    connect(watcher, &QFutureWatcher<ChecksumResult>::finished, this,
            [this, watcher, weakThis, updateFilePath, latestVersion, runToken]() {
        const ChecksumResult res = watcher->result();
        watcher->deleteLater();
        if (!weakThis) {
            return;
        }
        if (runToken != cancelToken_) {
            return;
        }

        if (runToken && runToken->load(std::memory_order_relaxed)) {
            emit updateCanceled();
            return;
        }

        if (!res.success) {
            SPDLOG_ERROR("UpdateManager: Update verification failed: {}", res.error.toStdString());
            emit updateFailed(res.error);
            return;
        }

        SPDLOG_INFO("UpdateManager: Verification successful. Expected: {}, Actual: {}",
                     res.expected.toStdString(), res.actual.toStdString());

        if (!installStrategy_) {
            emit updateFailed(tr("No update install strategy available"));
            return;
        }

        PreparedUpdateContext context;
        context.updateFilePath = updateFilePath;
        context.latestVersion = latestVersion;
        context.expectedSha256 = res.expected;
        context.applicationFilePath = QCoreApplication::applicationFilePath();

        QString installArtifactPath;
        QString errorMessage;
        if (!installStrategy_->createInstallArtifact(context, installArtifactPath, errorMessage)) {
            emit updateFailed(errorMessage);
            return;
        }

        SPDLOG_INFO("UpdateManager: Update install artifact created at {}",
                     installArtifactPath.toStdString());
        emit updateReadyToInstall(installArtifactPath);
    });

    watcher->setFuture(QtConcurrent::run([updateFilePath, expectedSha, checksumsPath, fileName, runToken]() {
        return computeSha256WithCancel(updateFilePath, expectedSha, checksumsPath, fileName, runToken);
    }));
}

bool UpdateManager::launchInstaller(const QString& installArtifactPath, const QString& langCode, QString& errorMessage) {
    if (!installStrategy_) {
        errorMessage = tr("No update install strategy available");
        return false;
    }

    const bool launched = installStrategy_->launchInstallArtifact(
        installArtifactPath, langCode, processRunner_.get(), errorMessage);
    if (launched) {
        SPDLOG_INFO("UpdateManager: Installer launched successfully. Artifact: {}",
                     installArtifactPath.toStdString());
    }
    return launched;
}

void UpdateManager::cleanupUpdateArtifacts() {
    SPDLOG_INFO("UpdateManager: Cleaning up temporary update artifacts...");

    // Static context: no member resolver available; a default-constructed
    // resolver roots at QCoreApplication::applicationDirPath() — the same
    // staging location UpdateManager instances resolve to in production.
    const QString stagingDir = infra::platform::PathResolver{}.resolveUpdateStagingDir();
    if (!stagingDir.isEmpty()) {
        QDir(stagingDir).removeRecursively();
    }
}

QString UpdateManager::updateStagingDir() const
{
    if (pathResolver_ != nullptr) {
        return pathResolver_->resolveUpdateStagingDir();
    }
    return infra::platform::PathResolver{}.resolveUpdateStagingDir();
}

} // namespace core::update
