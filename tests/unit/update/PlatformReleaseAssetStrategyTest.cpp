// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "core/update/PlatformReleaseAssetStrategy.h"
#include "core/update/ReleaseParser.h"
#include "core/update/UpdateManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using core::update::UpdateGuidance;
namespace ra = core::update::release_asset;

namespace {

/// Builds one GitHub release asset object.
QJsonObject makeAsset(const QString& name, const QString& url, const QString& digest = QString())
{
    QJsonObject asset;
    asset.insert(QStringLiteral("name"), name);
    asset.insert(QStringLiteral("browser_download_url"), url);
    if (!digest.isEmpty()) {
        asset.insert(QStringLiteral("digest"), digest);
    }
    return asset;
}

constexpr const char* kLinuxTarGzName = "Modbus-Tools-v1.2.3-linux-x86_64.tar.gz";
constexpr const char* kLinuxTarGzUrl = "https://example.com/Modbus-Tools-v1.2.3-linux-x86_64.tar.gz";

} // namespace

TEST(PlatformReleaseAssetStrategy, GuidanceValuesComeFromLayoutTable)
{
    EXPECT_EQ(ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("windows-x86_64")).guidance,
              UpdateGuidance::AutomaticInstaller);
    EXPECT_EQ(ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("linux-x86_64")).guidance,
              UpdateGuidance::TerminalCommand);
    EXPECT_EQ(ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("macos-arm64")).guidance,
              UpdateGuidance::OpenDownloadPage);
    // Unknown platforms fall back to the least intrusive, historical behavior.
    EXPECT_EQ(ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("freebsd-x86")).guidance,
              UpdateGuidance::OpenDownloadPage);
}

TEST(PlatformReleaseAssetStrategy, FullPackageDigestIsExtractedToLowercaseHex)
{
    const auto layout = ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("linux-x86_64"));
    QJsonArray assets;
    assets.append(makeAsset(QLatin1String(kLinuxTarGzName), QLatin1String(kLinuxTarGzUrl),
                            QStringLiteral("sha256:ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789")));

    const auto resolved = ra::resolveFullPackageUrl(assets, layout,
                                                    QStringLiteral("https://example.com/releases/tag/v1.2.3"));
    EXPECT_EQ(resolved.url, QLatin1String(kLinuxTarGzUrl));
    EXPECT_EQ(resolved.sha256,
              QStringLiteral("abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"));
}

TEST(PlatformReleaseAssetStrategy, FullPackageWithoutDigestKeepsUrlAndEmptySha)
{
    const auto layout = ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("linux-x86_64"));
    QJsonArray assets;
    assets.append(makeAsset(QLatin1String(kLinuxTarGzName), QLatin1String(kLinuxTarGzUrl)));

    const auto resolved = ra::resolveFullPackageUrl(assets, layout,
                                                    QStringLiteral("https://example.com/releases/tag/v1.2.3"));
    EXPECT_EQ(resolved.url, QLatin1String(kLinuxTarGzUrl));
    EXPECT_TRUE(resolved.sha256.isEmpty());
}

TEST(PlatformReleaseAssetStrategy, MalformedDigestYieldsEmptyShaNotGarbage)
{
    const auto layout = ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("linux-x86_64"));
    QJsonArray assets;
    // Truncated digest must not leak partial data into the command layer.
    // Only the tar.gz is offered, so the resolver matches it (priority order
    // would otherwise hit an earlier-format asset first).
    assets.append(makeAsset(QLatin1String(kLinuxTarGzName), QLatin1String(kLinuxTarGzUrl),
                            QStringLiteral("sha256:abc123")));

    const auto resolved = ra::resolveFullPackageUrl(assets, layout,
                                                    QStringLiteral("https://example.com/releases/tag/v1.2.3"));
    EXPECT_EQ(resolved.url, QLatin1String(kLinuxTarGzUrl));
    EXPECT_TRUE(resolved.sha256.isEmpty());
}

TEST(PlatformReleaseAssetStrategy, FallbackToReleasePageCarriesEmptySha)
{
    const auto layout = ra::layoutForPackage(QStringLiteral("1.2.3"), QStringLiteral("linux-x86_64"));
    QJsonArray assets;
    assets.append(makeAsset(QStringLiteral("Modbus-Tools-v1.2.3-windows-x86_64.zip"),
                            QStringLiteral("https://example.com/Modbus-Tools-v1.2.3-windows-x86_64.zip")));

    const QString releaseUrl = QStringLiteral("https://example.com/releases/tag/v1.2.3");
    const auto resolved = ra::resolveFullPackageUrl(assets, layout, releaseUrl);
    EXPECT_EQ(resolved.url, releaseUrl);
    EXPECT_TRUE(resolved.sha256.isEmpty());
}

TEST(PlatformReleaseAssetStrategy, BuildUpdateInfo_AssemblesUpdateOnlyChecksumsAndFallbackUrl)
{
    core::update::ReleaseInfo release;
    release.tagName = "v1.2.3";
    release.htmlUrl = ""; // Verify fallbackPageUrl is used when release.htmlUrl is empty
    const QJsonObject root{
        {QStringLiteral("assets"), QJsonArray{
            makeAsset(QStringLiteral("Modbus-Tools-v1.2.3-windows-x86_64-UpdateOnly.exe"),
                      QStringLiteral("https://example.com/UpdateOnly.exe"),
                      QStringLiteral("sha256:0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF")),
            makeAsset(QStringLiteral("Modbus-Tools-v1.2.3-windows-x86_64.zip"),
                      QStringLiteral("https://example.com/Modbus-Tools-v1.2.3-windows-x86_64.zip"),
                      QStringLiteral("sha256:FEDCBA9876543210FEDCBA9876543210FEDCBA9876543210FEDCBA9876543210")),
            makeAsset(QStringLiteral("sha256sums.txt"),
                      QStringLiteral("https://example.com/sha256sums.txt"))
        }}
    };
    release.jsonBody = QJsonDocument(root).toJson(QJsonDocument::Compact).toStdString();

    const auto info = core::update::buildUpdateInfo(
        release,
        QStringLiteral("1.0.0"),
        QStringLiteral("1.2.3"),
        QStringLiteral("windows-x86_64"),
        QStringLiteral("https://fallback.example.com/releases"));

    EXPECT_EQ(info.currentVersion, QStringLiteral("1.0.0"));
    EXPECT_EQ(info.latestVersion, QStringLiteral("1.2.3"));
    EXPECT_EQ(info.updateOnlyUrl, QStringLiteral("https://example.com/UpdateOnly.exe"));
    EXPECT_EQ(info.updateOnlySha256,
              QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    EXPECT_EQ(info.checksumsUrl, QStringLiteral("https://example.com/sha256sums.txt"));
    EXPECT_EQ(info.fullPackageUrl, QStringLiteral("https://example.com/Modbus-Tools-v1.2.3-windows-x86_64.zip"));
    EXPECT_EQ(info.fullPackageSha256,
              QStringLiteral("fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"));
    EXPECT_EQ(info.releaseUrl, QStringLiteral("https://fallback.example.com/releases"));
    EXPECT_EQ(info.guidance, UpdateGuidance::AutomaticInstaller);
}
