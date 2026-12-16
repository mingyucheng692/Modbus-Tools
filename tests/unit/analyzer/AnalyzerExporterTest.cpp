// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "analyzer/AnalyzerExporter.h"
#include <QDir>
#include <QTemporaryDir>
#include <QFile>
#include <QOperatingSystemVersion>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

using namespace modbus::analyzer;

TEST(AnalyzerExporterTest, WriteCsvFile_WritesAndReportsSuccess) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    QString error;
    const bool ok = exporter::writeCsvFile(tempDir.filePath("out.csv"),
                                           {QStringLiteral("a,b"), QStringLiteral("\"q\"")},
                                           &error);
    ASSERT_TRUE(ok) << error.toStdString();

    QFile file(tempDir.filePath("out.csv"));
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    // The exporter opens the file in Text mode, so line endings are the
    // platform EOL (CRLF on Windows); compare EOL-agnostically.
    const QString text = QString::fromUtf8(file.readAll())
                             .replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    EXPECT_TRUE(text.contains("a,b\n"));
    EXPECT_TRUE(text.contains("\"q\"\n"));
}

TEST(AnalyzerExporterTest, EscapeCsvValue_NeutralizesFormulaInjection) {
    // CWE-1236: leading formula triggers are defused with a tick prefix.
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("=1+1")), QStringLiteral("\"'=1+1\""));
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("@SUM(A1)")), QStringLiteral("\"'@SUM(A1)\""));
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("-cmd")), QStringLiteral("\"'-cmd\""));
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("+cmd")), QStringLiteral("\"'+cmd\""));
    // Leading whitespace before a trigger is still defused.
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral(" =cmd")), QStringLiteral("\"' =cmd\""));

    // Plain signed numbers stay numeric.
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("-5.2")), QStringLiteral("\"-5.2\""));
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("+3")), QStringLiteral("\"+3\""));

    // Normal text and quote escaping unchanged.
    EXPECT_EQ(exporter::escapeCsvValue(QStringLiteral("a\"b")), QStringLiteral("\"a\"\"b\""));
}

TEST(AnalyzerExporterTest, RoundtripWithCustomTypes) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString filePath = tempDir.filePath("test_config.json");

    QMap<uint16_t, DataMetadata> metadata;
    DataMetadata m1;
    m1.customType = RegisterDataType::Float32;
    m1.scale = 0.1;
    m1.description = "Temperature Sensor";
    metadata.insert(100, m1);

    DataMetadata m2;
    m2.customType = RegisterDataType::Float64;
    m2.scale = 1.0;
    m2.description = "Power Accumulator";
    metadata.insert(200, m2);

    DataMetadata m3; // Default type (nullopt)
    m3.customType = std::nullopt;
    m3.scale = 2.5;
    m3.description = "Speed RPM";
    metadata.insert(300, m3);

    QString error;
    bool saveOk = exporter::saveMetadataJson(filePath, "40001", "Float32", metadata, &error);
    ASSERT_TRUE(saveOk) << error.toStdString();

    ImportResult result = exporter::loadMetadataJson(filePath);
    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(result.startAddress, "40001");
    EXPECT_EQ(result.displayMode, "float32");
    ASSERT_EQ(result.metadata.size(), 3);

    EXPECT_TRUE(result.metadata.contains(100));
    EXPECT_EQ(result.metadata[100].customType, RegisterDataType::Float32);
    EXPECT_DOUBLE_EQ(result.metadata[100].scale, 0.1);
    EXPECT_EQ(result.metadata[100].description, "Temperature Sensor");

    EXPECT_TRUE(result.metadata.contains(200));
    EXPECT_EQ(result.metadata[200].customType, RegisterDataType::Float64);
    EXPECT_DOUBLE_EQ(result.metadata[200].scale, 1.0);
    EXPECT_EQ(result.metadata[200].description, "Power Accumulator");

    EXPECT_TRUE(result.metadata.contains(300));
    EXPECT_FALSE(result.metadata[300].customType.has_value());
    EXPECT_DOUBLE_EQ(result.metadata[300].scale, 2.5);
    EXPECT_EQ(result.metadata[300].description, "Speed RPM");
}

TEST(AnalyzerExporterTest, BackwardCompatibilityWithoutType) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString filePath = tempDir.filePath("legacy_config.json");

    // Construct a legacy JSON without "type" field
    QJsonObject root;
    root["version"] = 1;
    root["startAddress"] = "0";
    root["displayMode"] = "signed";

    QJsonArray items;
    QJsonObject item;
    item["address"] = 10;
    item["description"] = "Legacy Item";
    item["scale"] = 1.0;
    items.append(item);
    root["items"] = items;

    QFile file(filePath);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(root).toJson());
    file.close();

    ImportResult result = exporter::loadMetadataJson(filePath);
    ASSERT_TRUE(result.success);
    EXPECT_EQ(result.startAddress, "0");
    EXPECT_EQ(result.displayMode, "signed");
    ASSERT_EQ(result.metadata.size(), 1);
    EXPECT_TRUE(result.metadata.contains(10));
    EXPECT_FALSE(result.metadata[10].customType.has_value());
    EXPECT_EQ(result.metadata[10].description, "Legacy Item");
}

namespace {

QString writeMbmapFile(const QTemporaryDir& dir, const QByteArray& json) {
    const QString path = dir.filePath("device.mbmap.json");
    QFile file(path);
    EXPECT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(json);
    return path;
}

} // namespace

TEST(AnalyzerExporterTest, MbmapImportMapsTypesScalesAndDescriptions) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString path = writeMbmapFile(tempDir, R"({
      "mbmap": 2, "address_base": 1, "vendor": "Acme", "model": "T-100",
      "registers": [
        {"name": "Temperature", "area": "input", "address": 1, "type": "int16", "scale": 0.1, "unit": "C"},
        {"name": "Energy", "area": "holding", "address": 11, "type": "uint32", "description": "Total"},
        {"name": "Voltage", "area": "holding", "address": 21, "type": "float32"},
        {"name": "Run", "area": "coil", "address": 31, "type": "bool"}
      ]})");

    const ImportResult result = exporter::loadMetadataJson(path);
    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.startAddress.isEmpty());
    ASSERT_EQ(result.metadata.size(), 4);

    // address_base 1: the file's address 1 is wire address 0.
    ASSERT_TRUE(result.metadata.contains(0));
    EXPECT_EQ(result.metadata[0].customType, RegisterDataType::Int16);
    EXPECT_DOUBLE_EQ(result.metadata[0].scale, 0.1);
    EXPECT_EQ(result.metadata[0].description, "Temperature");
    EXPECT_EQ(result.metadata[10].customType, RegisterDataType::UInt32);
    EXPECT_EQ(result.metadata[10].description, "Energy - Total");
    EXPECT_EQ(result.metadata[20].customType, RegisterDataType::Float32);
    EXPECT_FALSE(result.metadata[30].customType.has_value());
    EXPECT_EQ(result.metadata[30].description, "Run");
}

TEST(AnalyzerExporterTest, MbmapImportReportsWhatItCannotHold) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString path = writeMbmapFile(tempDir, R"({
      "mbmap": 2, "word_order": "little",
      "registers": [
        {"name": "Counter", "area": "holding", "address": 0, "type": "uint64"},
        {"name": "Label", "area": "holding", "address": 4, "type": "string", "length": 4},
        {"name": "Mode", "area": "holding", "address": 8, "type": "uint16", "bit": 0, "bits": 3},
        {"name": "Flow", "area": "holding", "address": 9, "type": "int16", "scale_factor": "Exp"},
        {"name": "Same", "area": "input", "address": 20, "type": "uint16"},
        {"name": "Twin", "area": "holding", "address": 20, "type": "uint16"},
        {"name": "Far", "area": "holding", "address": 70000, "type": "uint16"},
        {"name": "Level", "area": "holding", "address": 30, "type": "uint16", "offset": -40}
      ]})");

    const ImportResult result = exporter::loadMetadataJson(path);
    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(result.metadata.keys(), (QList<uint16_t>{20, 30}));
    const QString all = result.warnings.join('\n');
    EXPECT_TRUE(all.contains("Counter, Label"));
    EXPECT_TRUE(all.contains("Mode"));
    EXPECT_TRUE(all.contains("Flow"));
    EXPECT_TRUE(all.contains("Twin"));
    EXPECT_TRUE(all.contains("Far"));
    EXPECT_TRUE(all.contains("Imported without its offset: Level"));
    EXPECT_TRUE(all.contains("word order little"));
}

TEST(AnalyzerExporterTest, MbmapImportRefusesOtherVersionsAndBrokenFiles) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    EXPECT_FALSE(exporter::loadMetadataJson(writeMbmapFile(tempDir, R"({"mbmap": 1, "registers": []})")).success);
    EXPECT_FALSE(exporter::loadMetadataJson(writeMbmapFile(tempDir, R"({"mbmap": 2})")).success);
}

TEST(AnalyzerExporterTest, CsvExportAndEscape) {
    EXPECT_EQ(exporter::escapeCsvValue("normal"), "\"normal\"");
    EXPECT_EQ(exporter::escapeCsvValue("with \"quotes\""), "\"with \"\"quotes\"\"\"");

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString csvPath = tempDir.filePath("test.csv");

    QStringList lines = {"col1,col2", "val1,val2"};
    QString error;
    bool writeOk = exporter::writeCsvFile(csvPath, lines, &error);
    EXPECT_TRUE(writeOk) << error.toStdString();
}

TEST(AnalyzerExporterTest, WriteCsvFile_FailureLeavesExistingFileUntouched) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString subDir = tempDir.filePath(QStringLiteral("locked"));
    ASSERT_TRUE(QDir().mkpath(subDir));
    const QString csvPath = subDir + QStringLiteral("/existing.csv");
    ASSERT_TRUE(exporter::writeCsvFile(csvPath, {QStringLiteral("keep,me"), QStringLiteral("row,2")}, nullptr));

    QFile beforeFile(csvPath);
    ASSERT_TRUE(beforeFile.open(QIODevice::ReadOnly));
    const QByteArray originalBytes = beforeFile.readAll();
    beforeFile.close();

    const bool isWindows = (QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows);
    const QString lockPath = isWindows ? csvPath : subDir;
    const QFileDevice::Permissions savedPerms = QFile::permissions(lockPath);
    struct PermGuard {
        QString path;
        QFileDevice::Permissions perms;
        ~PermGuard() { QFile::setPermissions(path, perms); }
    } permGuard{lockPath, savedPerms};

    if (isWindows) {
        ASSERT_TRUE(QFile::setPermissions(
            csvPath, QFileDevice::ReadOwner | QFileDevice::ReadUser | QFileDevice::ReadGroup | QFileDevice::ReadOther));
    } else {
        ASSERT_TRUE(QFile::setPermissions(
            subDir, QFileDevice::ReadOwner | QFileDevice::ExeOwner | QFileDevice::ReadUser | QFileDevice::ExeUser));
    }

    QString error;
    // Overwriting the exact same locked target path must fail without truncating or corrupting it.
    EXPECT_FALSE(exporter::writeCsvFile(csvPath, {QStringLiteral("bad,overwrite")}, &error));
    EXPECT_FALSE(error.isEmpty());

    QFile verifyFile(csvPath);
    ASSERT_TRUE(verifyFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(verifyFile.readAll(), originalBytes);
}
