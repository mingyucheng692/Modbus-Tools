// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QUrl>
#include <QString>

namespace core::update {

// Role: Pure generator producing Linux terminal command sequences for application updates.
// Thread-safety: Thread-safe (stateless pure functions).
// Ownership: Value semantics; produces QString without persistent resource ownership.

/// Generates the three-segment Linux terminal command sequence that applies a
/// full-package update in place:
///   1) download (cd ~ + curl -LO <url>)
///   2) verify checksum (echo "<sha>  <asset>" | sha256sum -c)
///   3) replace (cd <installDir> + cp backup + tar --strip-components=1)
///
/// When `installDir` is empty or whitespace-only, falls back to the unquoted
/// default `~/.local/opt/modbus-tools` so the shell expands `~`. Non-empty
/// paths are POSIX single-quote escaped to handle spaces and special chars.
///
/// Pure function over its inputs; the asset name is derived via
/// QUrl::fileName(), so `downloadUrl` expects a file asset path (matching
/// GitHub `browser_download_url`).
///
/// An empty `expectedSha256` emits an explicit warning comment line rather
/// than omitting verification, and output avoids shell pipes (e.g. `| sh`).
///
/// Paths match the packaged layout produced by
/// scripts/packaging/deploy-linux.sh: the binary sits at the package root
/// (no bin/ prefix), hence "cp Modbus-Tools Modbus-Tools.old".
[[nodiscard]] QString buildLinuxUpdateCommand(const QUrl& downloadUrl,
                                              const QString& expectedSha256,
                                              const QString& installDir = {});

} // namespace core::update
