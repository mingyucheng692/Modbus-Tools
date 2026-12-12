// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "infra/io/AtomicFileWriter.h"
#include <QDir>
#include <QFile>
#include <QOperatingSystemVersion>
#include <QTemporaryDir>

namespace {

TEST(AtomicFileWriterTest, WriteBytesAtomic_PreservesLfAndOverwritesCleanly) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString targetPath = tempDir.filePath(QStringLiteral("payload.json"));

    const QByteArray binaryPayload("{\n  \"k\": \"v\"\n}\n");
    QString error;
    ASSERT_TRUE(infra::io::writeBytesAtomic(targetPath, binaryPayload, false, &error))
        << error.toStdString();
    EXPECT_TRUE(error.isEmpty());

    QFile in(targetPath);
    ASSERT_TRUE(in.open(QIODevice::ReadOnly));
    EXPECT_EQ(in.readAll(), binaryPayload);
}

TEST(AtomicFileWriterTest, WriteLinesAtomic_UsesPlatformEolUtf8AndOptionalBom) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString targetPath = tempDir.filePath(QStringLiteral("lines.csv"));

    QString error;
    const QStringList lines = {QStringLiteral("col1,温度"), QStringLiteral("1,25")};
    ASSERT_TRUE(infra::io::writeLinesAtomic(targetPath, lines, /*withUtf8Bom=*/true, &error))
        << error.toStdString();

    QFile in(targetPath);
    ASSERT_TRUE(in.open(QIODevice::ReadOnly));
    const QByteArray raw = in.readAll();
    ASSERT_GE(raw.size(), 3);
    EXPECT_EQ(static_cast<unsigned char>(raw[0]), 0xEF);
    EXPECT_EQ(static_cast<unsigned char>(raw[1]), 0xBB);
    EXPECT_EQ(static_cast<unsigned char>(raw[2]), 0xBF);
    if (QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows) {
        EXPECT_TRUE(raw.contains("\r\n"));
    }
    const QString decoded = QString::fromUtf8(raw.mid(3)).replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    EXPECT_EQ(decoded, QStringLiteral("col1,温度\n1,25\n"));
}

TEST(AtomicFileWriterTest, WriteFailuresLeaveExistingTargetUntouched) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString subDir = tempDir.filePath(QStringLiteral("locked"));
    ASSERT_TRUE(QDir().mkpath(subDir));
    const QString existingPath = subDir + QStringLiteral("/existing.txt");
    const QByteArray originalBytes("original\nline2\n");
    ASSERT_TRUE(infra::io::writeBytesAtomic(existingPath, originalBytes, false, nullptr));

    const bool isWindows = (QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows);
    const QString lockPath = isWindows ? existingPath : subDir;
    const QFileDevice::Permissions savedPerms = QFile::permissions(lockPath);
    struct PermGuard {
        QString path;
        QFileDevice::Permissions perms;
        ~PermGuard() { QFile::setPermissions(path, perms); }
    } permGuard{lockPath, savedPerms};

    if (isWindows) {
        ASSERT_TRUE(QFile::setPermissions(
            existingPath, QFileDevice::ReadOwner | QFileDevice::ReadUser | QFileDevice::ReadGroup | QFileDevice::ReadOther));
    } else {
        ASSERT_TRUE(QFile::setPermissions(
            subDir, QFileDevice::ReadOwner | QFileDevice::ExeOwner | QFileDevice::ReadUser | QFileDevice::ExeUser));
    }

    // Attempt to overwrite the exact same existing target path; failure must leave original bytes intact.
    QString error;
    EXPECT_FALSE(infra::io::writeBytesAtomic(existingPath, QByteArrayView("corrupted-partial"), false, &error));
    EXPECT_FALSE(error.isEmpty());

    error.clear();
    EXPECT_FALSE(infra::io::writeLinesAtomic(existingPath, {QStringLiteral("corrupted-row")}, true, &error));
    EXPECT_FALSE(error.isEmpty());

    // Missing parent directory also fails without creating stray files.
    error.clear();
    infra::io::AtomicWriteError errorCode = infra::io::AtomicWriteError::None;
    const QString missingParentTarget = tempDir.filePath(QStringLiteral("missing_dir/file.txt"));
    EXPECT_FALSE(infra::io::writeLinesAtomic(missingParentTarget, {QStringLiteral("row")}, false, &error, &errorCode));
    EXPECT_FALSE(error.isEmpty());
    EXPECT_EQ(errorCode, infra::io::AtomicWriteError::OpenFailed);
    EXPECT_FALSE(QFile::exists(missingParentTarget));

    QFile verifyExisting(existingPath);
    ASSERT_TRUE(verifyExisting.open(QIODevice::ReadOnly));
    EXPECT_EQ(verifyExisting.readAll(), originalBytes);
}

TEST(AtomicFileWriterTest, WriteLinesAtomic_NoBomSuccessClearsErrorCode) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString targetPath = tempDir.filePath(QStringLiteral("plain.csv"));

    QString error = QStringLiteral("stale");
    infra::io::AtomicWriteError errorCode = infra::io::AtomicWriteError::WriteFailed;
    ASSERT_TRUE(infra::io::writeLinesAtomic(
        targetPath, {QStringLiteral("col1,col2"), QStringLiteral("hello,world")}, false, &error, &errorCode))
        << error.toStdString();
    EXPECT_TRUE(error.isEmpty());
    EXPECT_EQ(errorCode, infra::io::AtomicWriteError::None);
}

} // namespace
