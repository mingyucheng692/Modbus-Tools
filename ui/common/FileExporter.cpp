// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FileExporter.h"
#include "core/common/AtomicFileWriter.h"
#include <QCoreApplication>

namespace ui::common {

namespace {

bool exportAtomicOverwrite(const QString& filePath, const QStringList& lines, QString* error) {
    QString writerError;
    if (::core::common::writeLinesAtomic(filePath, lines, /*withUtf8Bom=*/false, &writerError)) {
        return true;
    }
    if (error) {
        if (writerError == QLatin1String("Failed while writing text stream")) {
            *error = QCoreApplication::translate("ui::common::FileExporter", "Failed while writing text stream");
        } else {
            *error = writerError;
        }
    }
    return false;
}

} // namespace

bool exportLinesToFile(const QString& filePath,
                       const QStringList& lines,
                       QString* error) {
    if (error) {
        error->clear();
    }
    return exportAtomicOverwrite(filePath, lines, error);
}

} // namespace ui::common
