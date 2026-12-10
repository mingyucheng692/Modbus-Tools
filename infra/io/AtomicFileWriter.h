// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArrayView>
#include <QString>
#include <QStringList>

namespace infra::io {

/// Role: Stateless QSaveFile-backed atomic file overwrite helpers.
/// Thread-safety: Reentrant; no mutable shared state.
/// Ownership: Value inputs only; target path is replaced atomically on commit.

/// Atomically writes raw bytes to `path`. When `textMode` is false (default), binary payloads keep LF endings.
[[nodiscard]] bool writeBytesAtomic(const QString& path,
                                    QByteArrayView bytes,
                                    bool textMode = false,
                                    QString* error = nullptr);

/// Atomically writes UTF-8 text lines using QIODevice::Text (platform EOL on write).
[[nodiscard]] bool writeLinesAtomic(const QString& path,
                                    const QStringList& lines,
                                    bool withUtf8Bom = false,
                                    QString* error = nullptr);

} // namespace infra::io
