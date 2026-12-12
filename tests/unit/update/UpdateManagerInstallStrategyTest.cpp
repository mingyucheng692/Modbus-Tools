// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "core/update/PlatformUpdateInstallStrategy.h"
#include "core/update/PlatformReleaseAssetStrategy.h"
#include "core/update/UpdateManager.h"
#include "infra/platform/PathResolver.h"

#include <QCryptographicHash>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>

namespace {

class FakeProcessRunner final : public infra::platform::IPlatformProcessRunner {
public:
    [[nodiscard]] bool supportsElevatedLaunch() const noexcept override
    {
        return supportsElevatedLaunch_;
    }

    [[nodiscard]] bool startElevated(const QString& executablePath,
                                     const QStringList& arguments,
                                     QString* errorMessage) override
    {
        lastExecutablePath_ = executablePath;
        lastArguments_ = arguments;
        if (errorMessage != nullptr) {
            *errorMessage = errorMessage_;
        }
        return startElevatedResult_;
    }

    [[nodiscard]] bool startNonElevated(const QString& executablePath,
                                        const QStringList& arguments,
                                        QString* errorMessage) override
    {
        lastExecutablePath_ = executablePath;
        lastArguments_ = arguments;
        if (errorMessage != nullptr) {
            *errorMessage = errorMessage_;
        }
        return startNonElevatedResult_;
    }

    bool supportsElevatedLaunch_ = false;
    bool startElevatedResult_ = false;
    bool startNonElevatedResult_ = false;
    QString errorMessage_;
    QString lastExecutablePath_;
    QStringList lastArguments_;
};

class FakeInstallStrategy final : public core::update::PlatformUpdateInstallStrategy {
public:
    [[nodiscard]] core::update::UpdateInstallMode installMode(
        const infra::platform::IPlatformProcessRunner* processRunner) const noexcept override
    {
        lastInstallModeProcessRunner_ = processRunner;
        return installMode_;
    }

    [[nodiscard]] bool createInstallArtifact(const core::update::PreparedUpdateContext& context,
                                             QString& installArtifactPath,
                                             QString& errorMessage) const override
    {
        lastPreparedContext_ = context;
        installArtifactPath = installArtifactPath_;
        errorMessage = createArtifactError_;
        return createArtifactResult_;
    }

    [[nodiscard]] bool launchInstallArtifact(const QString& installArtifactPath,
                                             const QString& langCode,
                                             infra::platform::IPlatformProcessRunner* processRunner,
                                             QString& errorMessage) const override
    {
        lastLaunchInstallArtifactPath_ = installArtifactPath;
        lastLaunchLangCode_ = langCode;
        lastLaunchProcessRunner_ = processRunner;
        errorMessage = launchError_;
        return launchResult_;
    }

    mutable const infra::platform::IPlatformProcessRunner* lastInstallModeProcessRunner_ = nullptr;
    mutable core::update::PreparedUpdateContext lastPreparedContext_;
    mutable QString lastLaunchInstallArtifactPath_;
    mutable QString lastLaunchLangCode_;
    mutable infra::platform::IPlatformProcessRunner* lastLaunchProcessRunner_ = nullptr;
    core::update::UpdateInstallMode installMode_ = core::update::UpdateInstallMode::DownloadOnly;
    bool createArtifactResult_ = true;
    bool launchResult_ = false;
    QString installArtifactPath_ = QStringLiteral("prepared-artifact");
    QString createArtifactError_;
    QString launchError_;
};

} // namespace

TEST(UpdateManagerInstallStrategy, InstallModeDelegatesToInjectedStrategy)
{
    auto processRunner = std::make_unique<FakeProcessRunner>();
    FakeProcessRunner* processRunnerPtr = processRunner.get();

    auto installStrategy = std::make_unique<FakeInstallStrategy>();
    installStrategy->installMode_ = core::update::UpdateInstallMode::AutomaticInstaller;
    FakeInstallStrategy* installStrategyPtr = installStrategy.get();

    core::update::UpdateManager manager(nullptr, std::move(processRunner), std::move(installStrategy));

    EXPECT_EQ(manager.installMode(), core::update::UpdateInstallMode::AutomaticInstaller);
    EXPECT_EQ(installStrategyPtr->lastInstallModeProcessRunner_, processRunnerPtr);
}

TEST(UpdateManagerInstallStrategy, LaunchInstallerDelegatesToInjectedStrategy)
{
    auto processRunner = std::make_unique<FakeProcessRunner>();
    FakeProcessRunner* processRunnerPtr = processRunner.get();

    auto installStrategy = std::make_unique<FakeInstallStrategy>();
    installStrategy->launchResult_ = true;
    FakeInstallStrategy* installStrategyPtr = installStrategy.get();

    core::update::UpdateManager manager(nullptr, std::move(processRunner), std::move(installStrategy));

    QString errorMessage;
    EXPECT_TRUE(manager.launchInstaller(QStringLiteral("prepared-task.json"),
                                        QStringLiteral("zh_CN"),
                                        errorMessage));
    EXPECT_EQ(installStrategyPtr->lastLaunchInstallArtifactPath_, QStringLiteral("prepared-task.json"));
    EXPECT_EQ(installStrategyPtr->lastLaunchLangCode_, QStringLiteral("zh_CN"));
    EXPECT_EQ(installStrategyPtr->lastLaunchProcessRunner_, processRunnerPtr);
}

// Bundled updater binary name shares the release-asset family
// dispatch — Windows appends ".exe", other families stay extension-less.
TEST(BundledUpdaterBinaryName, WindowsFamilyAppendsExeSuffix)
{
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(
                  QStringLiteral("windows-x86_64")),
              QStringLiteral("updater.exe"));
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(
                  QStringLiteral("Windows-ARM64")),
              QStringLiteral("updater.exe"));
}

TEST(BundledUpdaterBinaryName, NonWindowsFamiliesStayExtensionLess)
{
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(
                  QStringLiteral("macos-arm64")),
              QStringLiteral("updater"));
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(
                  QStringLiteral("linux-x86_64")),
              QStringLiteral("updater"));
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(
                  QStringLiteral("linux-arm64")),
              QStringLiteral("updater"));
}

TEST(BundledUpdaterBinaryName, UnknownFamilyFallsBackToPlainUpdater)
{
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(QString()),
              QStringLiteral("updater"));
    EXPECT_EQ(core::update::release_asset::bundledUpdaterBinaryName(
                  QStringLiteral("plan9-amd64")),
              QStringLiteral("updater"));
}

// A minimal stub strategy (the shape a future Linux strategy would
// take) must be instantiable and keep UpdateManager usable in DownloadOnly.
TEST(UpdateManagerInstallStrategy, StubStrategyRunsDownloadOnly)
{
    auto processRunner = std::make_unique<FakeProcessRunner>();

    class StubLinuxStrategy final : public core::update::PlatformUpdateInstallStrategy {
    public:
        [[nodiscard]] core::update::UpdateInstallMode installMode(
            const infra::platform::IPlatformProcessRunner*) const noexcept override
        {
            return core::update::UpdateInstallMode::DownloadOnly;
        }
        [[nodiscard]] bool createInstallArtifact(const core::update::PreparedUpdateContext&,
                                                 QString&, QString& errorMessage) const override
        {
            errorMessage = QStringLiteral("not supported");
            return false;
        }
        [[nodiscard]] bool launchInstallArtifact(const QString&, const QString&,
                                                 infra::platform::IPlatformProcessRunner*,
                                                 QString& errorMessage) const override
        {
            errorMessage = QStringLiteral("not supported");
            return false;
        }
    };

    core::update::UpdateManager manager(nullptr, std::move(processRunner),
                                         std::make_unique<StubLinuxStrategy>());

    EXPECT_EQ(manager.installMode(), core::update::UpdateInstallMode::DownloadOnly);
}

TEST(UpdateManagerLifecycle, RestartingUpdateSupersedesPreviousRunAndCompletesLatest)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString v1Path = tempDir.filePath(QStringLiteral("payload-v1.bin"));
    const QString v2Path = tempDir.filePath(QStringLiteral("payload-v2.bin"));
    {
        QFile f1(v1Path);
        ASSERT_TRUE(f1.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f1.write(QByteArray(1024, 'A'));
    }
    const QByteArray v2Bytes(1024, 'B');
    {
        QFile f2(v2Path);
        ASSERT_TRUE(f2.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f2.write(v2Bytes);
    }
    const QString v2Sha = QString::fromLatin1(
        QCryptographicHash::hash(v2Bytes, QCryptographicHash::Sha256).toHex());

    const infra::platform::PathResolver resolver(tempDir.path());
    auto processRunner = std::make_unique<FakeProcessRunner>();
    auto installStrategy = std::make_unique<FakeInstallStrategy>();
    installStrategy->installMode_ = core::update::UpdateInstallMode::AutomaticInstaller;
    installStrategy->installArtifactPath_ = tempDir.filePath(QStringLiteral("task-v2.json"));
    FakeInstallStrategy* installStrategyPtr = installStrategy.get();

    core::update::UpdateManager manager(
        nullptr, std::move(processRunner), std::move(installStrategy), &resolver);
    QSignalSpy readySpy(&manager, &core::update::UpdateManager::updateReadyToInstall);
    QSignalSpy failedSpy(&manager, &core::update::UpdateManager::updateFailed);
    QSignalSpy canceledSpy(&manager, &core::update::UpdateManager::updateCanceled);

    // Start run #1 with a deliberately mismatched SHA, then immediately supersede with valid run #2.
    manager.startUpdate(QUrl::fromLocalFile(v1Path),
                        QStringLiteral("0000000000000000000000000000000000000000000000000000000000000000"),
                        QString(),
                        QStringLiteral("1.0.0"));
    manager.startUpdate(QUrl::fromLocalFile(v2Path),
                        v2Sha,
                        QString(),
                        QStringLiteral("2.0.0"));

    ASSERT_TRUE(readySpy.count() > 0 || readySpy.wait(5000));
    EXPECT_EQ(readySpy.count(), 1);
    EXPECT_EQ(failedSpy.count(), 0);
    EXPECT_EQ(canceledSpy.count(), 0);
    EXPECT_EQ(installStrategyPtr->lastPreparedContext_.latestVersion, QStringLiteral("2.0.0"));
    EXPECT_EQ(installStrategyPtr->lastPreparedContext_.expectedSha256, v2Sha);
}
