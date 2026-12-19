// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "UpdateCommandTemplate.h"

#include <QCoreApplication>

namespace core::update {

namespace {

// Portable install root for Linux application updates. The generated
// comment tells users to adjust it when they installed elsewhere.
const QString kDefaultInstallDir = QStringLiteral("~/.local/opt/modbus-tools");

/// The asset the URL points at; drives both the checksum line and the tar
/// input path. Derived from the URL so callers cannot pass a mismatched name.
QString assetNameFromUrl(const QUrl& downloadUrl)
{
    return downloadUrl.fileName();
}

/// POSIX single-quote escaping so paths containing spaces, unicode, or quotes
/// remain a single literal argument in sh/bash/zsh.
QString shellSingleQuote(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

} // namespace

QString buildLinuxUpdateCommand(const QUrl& downloadUrl,
                                const QString& expectedSha256,
                                const QString& installDir)
{
    const QString url = downloadUrl.toString(QUrl::FullyEncoded);
    const QString assetName = assetNameFromUrl(downloadUrl);
    const QString trimmedSha = expectedSha256.trimmed();

    // Segment 2: verification. An absent checksum emits an explicit warning
    // comment line rather than omitting the verification step silently.
    const QString checksumSegment = trimmedSha.isEmpty()
        ? QCoreApplication::translate("core::update::UpdateCommandTemplate",
              "# WARNING: no checksum was published for this release; "
              "verify the download source manually before continuing.")
        : QStringLiteral("echo \"%1  %2\" | sha256sum -c")
              .arg(trimmedSha, assetName);

    QString command;
    command += QCoreApplication::translate("core::update::UpdateCommandTemplate",
                                           "# 1) Download\n");
    // Start from a known directory: curl -LO writes the asset here and the
    // later segments reference it via "~/".
    command += QStringLiteral("cd ~\n");
    command += QStringLiteral("curl -LO %1\n\n").arg(url);

    command += QCoreApplication::translate("core::update::UpdateCommandTemplate",
                                           "# 2) Verify checksum (do not continue on failure)\n");
    command += checksumSegment;
    command += QStringLiteral("\n\n");

    const QString trimmedInstallDir = installDir.trimmed();
    // Keep the fallback unquoted so the shell expands `~`.
    const QString cdTarget = trimmedInstallDir.isEmpty()
        ? kDefaultInstallDir
        : shellSingleQuote(trimmedInstallDir);

    command += QCoreApplication::translate("core::update::UpdateCommandTemplate",
              "# 3) Replace (quit Modbus-Tools first; adjust the path below if you "
              "installed elsewhere)\n");
    command += QStringLiteral("cd %1\n").arg(cdTarget);
    command += QStringLiteral("cp Modbus-Tools Modbus-Tools.old\n");
    command += QStringLiteral("tar -xzf ~/%1 --strip-components=1\n").arg(assetName);

    return command;
}

} // namespace core::update
