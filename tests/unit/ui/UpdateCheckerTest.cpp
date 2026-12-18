// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../core/update/PlatformReleaseAssetStrategy.h"
#include "../../../core/update/ReleaseParser.h"
#include "../../../core/update/UpdateChecker.h"
#include "../../../core/update/UpdateManager.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QtGlobal>

// Prerelease channel runtime gate (R1): MODBUS_TOOLS_PRERELEASE env var,
// replacing the retired MODBUS_TOOLS_INCLUDE_PRERELEASE compile-time option.
TEST(UpdateCheckerPrereleaseGate, UnsetVariableDefaultsToStableChannel)
{
    qunsetenv("MODBUS_TOOLS_PRERELEASE");
    EXPECT_FALSE(core::update::UpdateChecker::includePrereleaseOptIn());
}

TEST(UpdateCheckerPrereleaseGate, ZeroDisablesPrereleaseChannel)
{
    qputenv("MODBUS_TOOLS_PRERELEASE", "0");
    EXPECT_FALSE(core::update::UpdateChecker::includePrereleaseOptIn());
    qputenv("MODBUS_TOOLS_PRERELEASE", "false");
    EXPECT_FALSE(core::update::UpdateChecker::includePrereleaseOptIn());
    qputenv("MODBUS_TOOLS_PRERELEASE", "");
    EXPECT_FALSE(core::update::UpdateChecker::includePrereleaseOptIn());
}

TEST(UpdateCheckerPrereleaseGate, OneAndTrueEnablePrereleaseChannel)
{
    qputenv("MODBUS_TOOLS_PRERELEASE", "1");
    EXPECT_TRUE(core::update::UpdateChecker::includePrereleaseOptIn());
    qputenv("MODBUS_TOOLS_PRERELEASE", "true");
    EXPECT_TRUE(core::update::UpdateChecker::includePrereleaseOptIn());
    // Case-insensitive opt-in values.
    qputenv("MODBUS_TOOLS_PRERELEASE", "TRUE");
    EXPECT_TRUE(core::update::UpdateChecker::includePrereleaseOptIn());
}

TEST(UpdateCheckerPrereleaseGate, RestoresEnvironmentAfterTests)
{
    // Keep the process environment pristine for other tests regardless of the
    // order gtest discovers these cases in.
    qunsetenv("MODBUS_TOOLS_PRERELEASE");
    SUCCEED();
}

TEST(UpdateCheckerPrereleaseGate, ChannelSettingControlsPrereleaseWhenEnvUnsetAndEnvOverrides)
{
    using core::update::UpdateChannel;
    using core::update::UpdateChecker;

    qunsetenv("MODBUS_TOOLS_PRERELEASE");
    EXPECT_FALSE(UpdateChecker::resolveIncludePrerelease(UpdateChannel::Stable));
    EXPECT_TRUE(UpdateChecker::resolveIncludePrerelease(UpdateChannel::Prerelease));
    EXPECT_EQ(core::update::updateChannelFromKey(QStringLiteral("prerelease")), UpdateChannel::Prerelease);
    EXPECT_EQ(core::update::updateChannelFromKey(QStringLiteral("unknown")), UpdateChannel::Stable);

    qputenv("MODBUS_TOOLS_PRERELEASE", "0");
    EXPECT_FALSE(UpdateChecker::resolveIncludePrerelease(UpdateChannel::Prerelease));

    qputenv("MODBUS_TOOLS_PRERELEASE", "1");
    EXPECT_TRUE(UpdateChecker::resolveIncludePrerelease(UpdateChannel::Stable));
    qunsetenv("MODBUS_TOOLS_PRERELEASE");
}

TEST(UpdateCheckerPayloadHandling, SetChannelSelectsOrSkipsPrereleasesDynamically)
{
    qunsetenv("MODBUS_TOOLS_PRERELEASE");
    const QByteArray payload = QByteArrayLiteral(R"([
        {
            "tag_name": "v99.0.0-rc1",
            "html_url": "https://example.invalid/releases/v99.0.0-rc1",
            "draft": false,
            "prerelease": true,
            "assets": []
        }
    ])");

    core::update::UpdateChecker checker;
    QSignalSpy availableSpy(&checker, &core::update::UpdateChecker::updateAvailable);
    QSignalSpy noUpdateSpy(&checker, &core::update::UpdateChecker::noUpdateAvailable);

    checker.setChannel(core::update::UpdateChannel::Stable);
    checker.handleReleasesPayload(payload);
    EXPECT_EQ(availableSpy.count(), 0);
    EXPECT_EQ(noUpdateSpy.count(), 1);

    availableSpy.clear();
    noUpdateSpy.clear();
    checker.setChannel(core::update::UpdateChannel::Prerelease);
    checker.handleReleasesPayload(payload);
    EXPECT_EQ(availableSpy.count(), 1);
    EXPECT_EQ(noUpdateSpy.count(), 0);
}

TEST(UpdateCheckerAssetSelection, WindowsLayoutKeepsDedicatedUpdateOnlyAndSetupContracts)
{
    const auto layout = core::update::release_asset::layoutForPackage(
        QStringLiteral("1.2.3"), QStringLiteral("windows-x86_64"));

    EXPECT_EQ(layout.updateOnlyAssetName,
              QStringLiteral("Modbus-Tools-v1.2.3-windows-x86_64-UpdateOnly.exe"));
    EXPECT_EQ(layout.fullPackageAssetNames, QStringList({
                  QStringLiteral("Modbus-Tools-v1.2.3-windows-x86_64-Setup.exe")
              }));
}

TEST(UpdateCheckerAssetSelection, MacOsAssetsPreferDiskImageBeforeArchiveFallback)
{
    const auto layout = core::update::release_asset::layoutForPackage(
        QStringLiteral("1.2.3"), QStringLiteral("macos-arm64"));

    EXPECT_TRUE(layout.updateOnlyAssetName.isEmpty());
    EXPECT_EQ(layout.fullPackageAssetNames,
              QStringList({
                  QStringLiteral("Modbus-Tools-v1.2.3-macos-arm64.dmg"),
                  QStringLiteral("Modbus-Tools-v1.2.3-macos-arm64.pkg"),
                  QStringLiteral("Modbus-Tools-v1.2.3-macos-arm64.zip")
              }));

    QJsonArray assets;
    QJsonObject zipAsset;
    zipAsset.insert(QStringLiteral("name"), QStringLiteral("Modbus-Tools-v1.2.3-macos-arm64.zip"));
    zipAsset.insert(QStringLiteral("browser_download_url"), QStringLiteral("https://example.com/macos-arm64.zip"));
    assets.append(zipAsset);

    QJsonObject dmgAsset;
    dmgAsset.insert(QStringLiteral("name"), QStringLiteral("Modbus-Tools-v1.2.3-macos-arm64.dmg"));
    dmgAsset.insert(QStringLiteral("browser_download_url"), QStringLiteral("https://example.com/macos-arm64.dmg"));
    assets.append(dmgAsset);

    const QString resolvedUrl = core::update::release_asset::resolveFullPackageUrl(
        assets,
        layout,
        QStringLiteral("https://example.com/releases/tag/v1.2.3")).url;

    EXPECT_EQ(resolvedUrl, QStringLiteral("https://example.com/macos-arm64.dmg"));
}

TEST(UpdateCheckerAssetSelection, LinuxAssetsAcceptPlatformPackageMatrix)
{
    const auto layout = core::update::release_asset::layoutForPackage(
        QStringLiteral("1.2.3"), QStringLiteral("linux-x86_64"));

    EXPECT_TRUE(layout.updateOnlyAssetName.isEmpty());
    EXPECT_EQ(layout.fullPackageAssetNames,
              QStringList({
                  QStringLiteral("Modbus-Tools-v1.2.3-linux-x86_64.AppImage"),
                  QStringLiteral("Modbus-Tools-v1.2.3-linux-x86_64.deb"),
                  QStringLiteral("Modbus-Tools-v1.2.3-linux-x86_64.rpm"),
                  QStringLiteral("Modbus-Tools-v1.2.3-linux-x86_64.tar.gz")
              }));

    QJsonArray assets;
    QJsonObject rpmAsset;
    rpmAsset.insert(QStringLiteral("name"), QStringLiteral("Modbus-Tools-v1.2.3-linux-x86_64.rpm"));
    rpmAsset.insert(QStringLiteral("browser_download_url"), QStringLiteral("https://example.com/linux-x86_64.rpm"));
    assets.append(rpmAsset);

    const QString releaseUrl = QStringLiteral("https://example.com/releases/tag/v1.2.3");
    const QString resolvedUrl = core::update::release_asset::resolveFullPackageUrl(
        assets,
        layout,
        releaseUrl).url;

    EXPECT_EQ(resolvedUrl, QStringLiteral("https://example.com/linux-x86_64.rpm"));
}

TEST(UpdateCheckerAssetSelection, ForeignPlatformAssetsFallBackToReleasePage)
{
    const auto layout = core::update::release_asset::layoutForPackage(
        QStringLiteral("1.2.3"), QStringLiteral("macos-arm64"));

    QJsonArray assets;
    QJsonObject foreignAsset;
    foreignAsset.insert(QStringLiteral("name"), QStringLiteral("Modbus-Tools-v1.2.3-windows-x86_64-Setup.exe"));
    foreignAsset.insert(QStringLiteral("browser_download_url"), QStringLiteral("https://example.com/windows-x86_64-setup.exe"));
    assets.append(foreignAsset);

    const QString releaseUrl = QStringLiteral("https://example.com/releases/tag/v1.2.3");
    const QString resolvedUrl = core::update::release_asset::resolveFullPackageUrl(
        assets,
        layout,
        releaseUrl).url;

    EXPECT_EQ(resolvedUrl, releaseUrl);
}

TEST(UpdateCheckerPayloadHandling, MalformedAndNonArrayPayloadsEmitCheckFailed)
{
    core::update::UpdateChecker checker;
    QSignalSpy failedSpy(&checker, &core::update::UpdateChecker::checkFailed);
    QSignalSpy noUpdateSpy(&checker, &core::update::UpdateChecker::noUpdateAvailable);

    checker.handleReleasesPayload(QByteArrayLiteral("{invalid json"));
    EXPECT_EQ(failedSpy.count(), 1);
    EXPECT_EQ(noUpdateSpy.count(), 0);

    failedSpy.clear();
    checker.handleReleasesPayload(QByteArrayLiteral(R"({"message":"API rate limit exceeded"})"));
    EXPECT_EQ(failedSpy.count(), 1);
    EXPECT_EQ(noUpdateSpy.count(), 0);

    failedSpy.clear();
    checker.handleReleasesPayload(QByteArrayLiteral("[]"));
    EXPECT_EQ(failedSpy.count(), 0);
    EXPECT_EQ(noUpdateSpy.count(), 1);
}

TEST(UpdateCheckerInFlightGuard, DuplicateCheckWhileInFlightIsIgnored)
{
    core::update::UpdateChecker checker;
    EXPECT_FALSE(checker.isCheckInProgress());

    checker.checkForUpdates();
    EXPECT_TRUE(checker.isCheckInProgress());
    const auto repliesAfterFirst = checker.findChildren<QNetworkReply*>();
    ASSERT_EQ(repliesAfterFirst.size(), 1);

    checker.checkForUpdates();
    EXPECT_EQ(checker.findChildren<QNetworkReply*>().size(), 1);

    repliesAfterFirst.first()->abort();
}

TEST(UpdateCheckerPayloadHandling, BuildUpdateInfoExtractsAndTrimsReleaseNotesBody)
{
    core::update::ReleaseInfo withBody;
    withBody.tagName = "v1.2.0";
    withBody.htmlUrl = "https://github.com/mingyucheng692/Modbus-Tools/releases/tag/v1.2.0";
    withBody.jsonBody = R"({"tag_name":"v1.2.0","body":"  ### Highlights\n- Fix polling  \n","assets":[]})";

    const auto info = core::update::buildUpdateInfo(
        withBody,
        QStringLiteral("1.0.0"),
        QStringLiteral("1.2.0"),
        QStringLiteral("windows-x86_64"),
        QStringLiteral("https://example.com/releases"));
    EXPECT_EQ(info.releaseNotes, QStringLiteral("### Highlights\n- Fix polling"));

    core::update::ReleaseInfo nullBody;
    nullBody.tagName = "v1.2.0";
    nullBody.htmlUrl = "https://github.com/mingyucheng692/Modbus-Tools/releases/tag/v1.2.0";
    nullBody.jsonBody = R"({"tag_name":"v1.2.0","body":null,"assets":[]})";

    const auto emptyInfo = core::update::buildUpdateInfo(
        nullBody,
        QStringLiteral("1.0.0"),
        QStringLiteral("1.2.0"),
        QStringLiteral("windows-x86_64"),
        QStringLiteral("https://example.com/releases"));
    EXPECT_TRUE(emptyInfo.releaseNotes.isEmpty());
}
