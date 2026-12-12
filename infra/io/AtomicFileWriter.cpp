// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "AtomicFileWriter.h"
#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>

namespace infra::io {

bool writeBytesAtomic(const QString& path,
                      QByteArrayView bytes,
                      bool textMode,
                      QString* error,
                      AtomicWriteError* errorCode)
{
    if (error) {
        error->clear();
    }
    if (errorCode) {
        *errorCode = AtomicWriteError::None;
    }

    QSaveFile file(path);
    QIODevice::OpenMode mode = QIODevice::WriteOnly;
    if (textMode) {
        mode |= QIODevice::Text;
    }
    if (!file.open(mode)) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::OpenFailed;
        }
        return false;
    }

    if (!bytes.isEmpty() && file.write(bytes.data(), bytes.size()) != bytes.size()) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::WriteFailed;
        }
        file.cancelWriting();
        return false;
    }

    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::WriteFailed;
        }
        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::CommitFailed;
        }
        return false;
    }
    return true;
}

bool writeLinesAtomic(const QString& path,
                      const QStringList& lines,
                      bool withUtf8Bom,
                      QString* error,
                      AtomicWriteError* errorCode)
{
    if (error) {
        error->clear();
    }
    if (errorCode) {
        *errorCode = AtomicWriteError::None;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::OpenFailed;
        }
        return false;
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    if (withUtf8Bom) {
        out.setGenerateByteOrderMark(true);
    }
    for (const QString& line : lines) {
        out << line << '\n';
    }
    out.flush();

    if (out.status() != QTextStream::Ok) {
        if (error) {
            *error = QStringLiteral("Failed while writing text stream");
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::WriteFailed;
        }
        file.cancelWriting();
        return false;
    }

    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::WriteFailed;
        }
        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        if (errorCode) {
            *errorCode = AtomicWriteError::CommitFailed;
        }
        return false;
    }
    return true;
}

} // namespace infra::io
