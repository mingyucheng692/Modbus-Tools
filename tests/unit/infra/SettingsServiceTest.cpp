// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "core/common/SettingsKeys.h"
#include "infra/config/SettingsService.h"
#include "infra/platform/PathResolver.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <iterator>
#include <functional>

namespace {

// Builds a PathResolver rooted at the supplied sandbox, so tests never
// touch the developer's real application directory (portable-only layout:
// config.ini lives directly in the resolver's application dir).
infra::platform::PathResolver makeIsolatedResolver(const QString& sandboxPath)
{
    return infra::platform::PathResolver(sandboxPath);
}

// RAII guard that backs up and restores the sandbox "config.ini" so each test
// starts from a clean state. Declared BEFORE the SettingsService instance in
// each test so the service (and its debounce QTimer child) is destroyed first,
// preventing a late timer fire from writing after restoration.
class ConfigFileGuard {
public:
    explicit ConfigFileGuard(const QString& configDir) {
        QDir().mkpath(configDir);
        path_ = QDir(configDir).filePath(QStringLiteral("config.ini"));
        if (QFile::exists(path_)) {
            backupPath_ = path_ + QStringLiteral(".test-bak");
            QFile::remove(backupPath_);
            QFile::rename(path_, backupPath_);
        }
    }
    ~ConfigFileGuard() {
        QFile::remove(path_);
        if (!backupPath_.isEmpty() && QFile::exists(backupPath_)) {
            QFile::rename(backupPath_, path_);
        }
    }
    const QString& path() const { return path_; }

private:
    QString path_;
    QString backupPath_;
};

} // namespace

TEST(SettingsService, LoadsValuesFromConfigFile)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());

    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    {
        QSettings writer(guard.path(), QSettings::IniFormat);
        writer.setValue(QString::fromLatin1(core::common::settings_keys::kAppThemeMode), QStringLiteral("dark"));
    }

    infra::config::SettingsService service(pathResolver);

    EXPECT_TRUE(service.configFilePath().endsWith(QStringLiteral("config.ini")));
    EXPECT_EQ(service.value(QString::fromLatin1(core::common::settings_keys::kAppThemeMode)).toString().toStdString(),
              std::string("dark"));
}

TEST(SettingsService, SyncPersistsDirtyValues)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());

    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    infra::config::SettingsService service(pathResolver);
    service.setValue(QString::fromLatin1(core::common::settings_keys::kAppThemeMode), QStringLiteral("dark"));
    service.sync();

    QSettings reader(guard.path(), QSettings::IniFormat);
    EXPECT_EQ(reader.value(QString::fromLatin1(core::common::settings_keys::kAppThemeMode)).toString().toStdString(),
              std::string("dark"));
    EXPECT_EQ(service.value(QString::fromLatin1(core::common::settings_keys::kModbusProtocol)).toString(),
              QStringLiteral("tcp"));
}

TEST(SettingsService, DefaultsCoverNetworkAndSerialNamespaces)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());

    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    infra::config::SettingsService service(pathResolver);

    using namespace core::common::settings_keys;
    const QStringList canonicalKeys = {
        QString::fromLatin1(kNetworkProtocol),
        QString::fromLatin1(kNetworkClientIp),
        QString::fromLatin1(kNetworkClientPort),
        QString::fromLatin1(kNetworkClientConnectionCollapsed),
        QString::fromLatin1(kNetworkClientTrafficAutoScroll),
        QString::fromLatin1(kNetworkClientInputFormat),
        QString::fromLatin1(kNetworkClientInputIntervalMs),
        QString::fromLatin1(kNetworkClientInputCollapsed),
        QString::fromLatin1(kNetworkUdpRemoteIp),
        QString::fromLatin1(kNetworkUdpRemotePort),
        QString::fromLatin1(kSerialBaudRate),
        QString::fromLatin1(kSerialDataBits),
        QString::fromLatin1(kSerialParity),
        QString::fromLatin1(kSerialStopBits),
        QString::fromLatin1(kSerialPortName),
        QString::fromLatin1(kSerialConnectionCollapsed),
        QString::fromLatin1(kSerialTrafficAutoScroll),
        QString::fromLatin1(kSerialInputFormat),
        QString::fromLatin1(kSerialInputIntervalMs),
        QString::fromLatin1(kSerialInputCollapsed),
        QString::fromLatin1(kSerialDtr),
        QString::fromLatin1(kSerialRts),
    };
    for (const QString& key : canonicalKeys) {
        EXPECT_FALSE(service.value(key).isNull()) << key.toStdString();
    }
}

TEST(SettingsService, LoadWithoutPendingSyncDoesNotScheduleSyncOrWriteFile)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());

    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    infra::config::SettingsService service(pathResolver);

    const auto* syncTimer = service.findChild<QTimer*>();
    ASSERT_NE(syncTimer, nullptr);
    EXPECT_FALSE(syncTimer->isActive());
    EXPECT_FALSE(QFile::exists(guard.path()));
}

TEST(SettingsService, DestructorFlushesPendingDirtyValuesWithoutExplicitSync)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());

    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    {
        infra::config::SettingsService service(pathResolver);
        service.setValue(QString::fromLatin1(core::common::settings_keys::kAppThemeMode),
                         QStringLiteral("light"));
        const auto* syncTimer = service.findChild<QTimer*>();
        ASSERT_NE(syncTimer, nullptr);
        EXPECT_TRUE(syncTimer->isActive());
    }

    QSettings reader(guard.path(), QSettings::IniFormat);
    EXPECT_EQ(reader.value(QString::fromLatin1(core::common::settings_keys::kAppThemeMode)).toString().toStdString(),
              std::string("light"));
}

TEST(SettingsService, DefaultsCoverModbusAsciiNamespace)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());

    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    infra::config::SettingsService service(pathResolver);

    using namespace core::common::settings_keys;
    for (const char* key : {
             kModbusAsciiBaudRate,
             kModbusAsciiDataBits,
             kModbusAsciiParity,
             kModbusAsciiStopBits,
             kModbusAsciiFlowControl,
             kModbusAsciiPortName,
             kModbusAsciiConnectionCollapsed,
         }) {
        EXPECT_FALSE(service.value(QString::fromLatin1(key)).isNull()) << key;
    }

    EXPECT_EQ(service.value(QString::fromLatin1(kModbusAsciiDataBits)).toString(), QStringLiteral("7"));
    EXPECT_EQ(service.value(QString::fromLatin1(kModbusAsciiParity)).toString(), QStringLiteral("even"));
    EXPECT_EQ(service.value(QString::fromLatin1(kModbusAsciiFlowControl)).toString(), QStringLiteral("none"));

    for (const char* key : {
             kLoggingLevel,
             kModbusAddressBase,
             kModbusUnresponsiveThreshold,
             kModbusPollFrameSampleRate,
             kModbusWorkbenchMode,
             kModbusWorkbenchSlaveId,
             kModbusWorkbenchFunctionCode,
             kModbusWorkbenchStartAddress,
             kModbusWorkbenchQuantity,
             kModbusWorkbenchRadix,
             kModbusWorkbenchDataRadix,
             kModbusWorkbenchPollIntervalMs,
             kModbusWorkbenchFc05Value,
             kModbusWorkbenchFc06Value,
             kModbusWorkbenchFc0fValue,
             kModbusWorkbenchFc10Value,
             kModbusWorkbenchRawText,
             kModbusBuilderProtocol,
             kModbusBuilderSlaveId,
             kModbusBuilderFunctionCode,
             kModbusBuilderStartAddress,
             kModbusBuilderQuantity,
             kModbusBuilderWriteData,
             kModbusBuilderDataFormat,
         }) {
        EXPECT_FALSE(service.value(QString::fromLatin1(key)).isNull()) << key;
    }
}

TEST(SettingsService, CompositeKeysMatchReusableGroupFlatConstantsAndMigrationContracts)
{
    using namespace core::common::settings_keys;

    // Exact 39 reusable-group flat constants verified against makeKey(groups::, suffixes::)
    struct Pair {
        const char* flat;
        QString composed;
    };
    const Pair pairs[] = {
        // modbus/tcp (3)
        {kModbusTcpIp, makeKey(QLatin1StringView(groups::kModbusTcp), QLatin1StringView(suffixes::kIp))},
        {kModbusTcpPort, makeKey(QLatin1StringView(groups::kModbusTcp), QLatin1StringView(suffixes::kPort))},
        {kModbusTcpConnectionCollapsed, makeKey(QLatin1StringView(groups::kModbusTcp), QLatin1StringView(suffixes::kConnectionCollapsed))},
        // modbus/rtu/serial (6)
        {kModbusRtuBaudRate, makeKey(QLatin1StringView(groups::kModbusRtuSerial), QLatin1StringView(suffixes::kBaudRate))},
        {kModbusRtuDataBits, makeKey(QLatin1StringView(groups::kModbusRtuSerial), QLatin1StringView(suffixes::kDataBits))},
        {kModbusRtuParity, makeKey(QLatin1StringView(groups::kModbusRtuSerial), QLatin1StringView(suffixes::kParity))},
        {kModbusRtuStopBits, makeKey(QLatin1StringView(groups::kModbusRtuSerial), QLatin1StringView(suffixes::kStopBits))},
        {kModbusRtuPortName, makeKey(QLatin1StringView(groups::kModbusRtuSerial), QLatin1StringView(suffixes::kPortName))},
        {kModbusRtuConnectionCollapsed, makeKey(QLatin1StringView(groups::kModbusRtuSerial), QLatin1StringView(suffixes::kConnectionCollapsed))},
        // network/client + network/udp (9)
        {kNetworkClientIp, makeKey(QLatin1StringView(groups::kNetworkClient), QLatin1StringView(suffixes::kIp))},
        {kNetworkClientPort, makeKey(QLatin1StringView(groups::kNetworkClient), QLatin1StringView(suffixes::kPort))},
        {kNetworkClientConnectionCollapsed, makeKey(QLatin1StringView(groups::kNetworkClient), QLatin1StringView(suffixes::kConnectionCollapsed))},
        {kNetworkClientTrafficAutoScroll, makeKey(QLatin1StringView(groups::kNetworkClientTraffic), QLatin1StringView(suffixes::kAutoScroll))},
        {kNetworkClientInputFormat, makeKey(QLatin1StringView(groups::kNetworkClientInput), QLatin1StringView(suffixes::kFormat))},
        {kNetworkClientInputIntervalMs, makeKey(QLatin1StringView(groups::kNetworkClientInput), QLatin1StringView(suffixes::kIntervalMs))},
        {kNetworkClientInputCollapsed, makeKey(QLatin1StringView(groups::kNetworkClient), QLatin1StringView(suffixes::kInputCollapsed))},
        {kNetworkUdpRemoteIp, makeKey(QLatin1StringView(groups::kNetworkUdp), QLatin1StringView(suffixes::kRemoteIp))},
        {kNetworkUdpRemotePort, makeKey(QLatin1StringView(groups::kNetworkUdp), QLatin1StringView(suffixes::kRemotePort))},
        // serial (10)
        {kSerialBaudRate, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kBaudRate))},
        {kSerialDataBits, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kDataBits))},
        {kSerialParity, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kParity))},
        {kSerialStopBits, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kStopBits))},
        {kSerialPortName, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kPortName))},
        {kSerialConnectionCollapsed, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kConnectionCollapsed))},
        {kSerialTrafficAutoScroll, makeKey(QLatin1StringView(groups::kSerialTraffic), QLatin1StringView(suffixes::kAutoScroll))},
        {kSerialInputFormat, makeKey(QLatin1StringView(groups::kSerialInput), QLatin1StringView(suffixes::kFormat))},
        {kSerialInputIntervalMs, makeKey(QLatin1StringView(groups::kSerialInput), QLatin1StringView(suffixes::kIntervalMs))},
        {kSerialInputCollapsed, makeKey(QLatin1StringView(groups::kSerial), QLatin1StringView(suffixes::kInputCollapsed))},
        // modbus/ascii/serial (7)
        {kModbusAsciiBaudRate, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kBaudRate))},
        {kModbusAsciiDataBits, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kDataBits))},
        {kModbusAsciiParity, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kParity))},
        {kModbusAsciiStopBits, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kStopBits))},
        {kModbusAsciiFlowControl, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kFlowControl))},
        {kModbusAsciiPortName, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kPortName))},
        {kModbusAsciiConnectionCollapsed, makeKey(QLatin1StringView(groups::kModbusAsciiSerial), QLatin1StringView(suffixes::kConnectionCollapsed))},
    };
    static_assert(std::size(pairs) == 35);
    for (const auto& pair : pairs) {
        EXPECT_EQ(pair.composed, QString::fromLatin1(pair.flat)) << pair.flat;
    }

    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
    ConfigFileGuard guard(pathResolver.resolveConfigDir());
    infra::config::SettingsService service(pathResolver);

    // Traffic groups register autoScroll defaults, never legacy showTx/showRx/showSys
    // so ByteMonitorWidget legacy migration can still distinguish absent keys.
    EXPECT_TRUE(service.value(makeKey(QLatin1StringView(groups::kNetworkServerTraffic), QLatin1StringView(suffixes::kAutoScroll))).toBool());
    EXPECT_TRUE(service.value(makeKey(QLatin1StringView(groups::kNetworkUdpTraffic), QLatin1StringView(suffixes::kAutoScroll))).toBool());
    EXPECT_FALSE(service.contains(makeKey(QLatin1StringView(groups::kNetworkClientTraffic), QLatin1StringView(suffixes::kLegacyShowTx))));
    EXPECT_FALSE(service.contains(makeKey(QLatin1StringView(groups::kSerialTraffic), QLatin1StringView(suffixes::kLegacyShowRx))));
    EXPECT_FALSE(service.contains(makeKey(QLatin1StringView(groups::kNetworkServerTraffic), QLatin1StringView(suffixes::kLegacyShowTx))));
    EXPECT_FALSE(service.contains(makeKey(QLatin1StringView(groups::kNetworkUdpTraffic), QLatin1StringView(suffixes::kLegacyShowSys))));
}

TEST(SettingsService, MigratesLegacyUpdateFrequencyOnDiskAndRemovesObsoleteKey)
{
    using namespace core::common::settings_keys;

    // 1. "never" -> autoCheckUpdate=false and removes legacy key from config.ini.
    {
        QTemporaryDir sandbox;
        ASSERT_TRUE(sandbox.isValid());
        infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
        ConfigFileGuard guard(pathResolver.resolveConfigDir());
        {
            QSettings writer(guard.path(), QSettings::IniFormat);
            writer.setValue(QString::fromLatin1(legacy::kAppUpdateCheckFrequency), QStringLiteral("never"));
        }

        infra::config::SettingsService service(pathResolver);
        EXPECT_FALSE(service.value(QString::fromLatin1(kAppUpdateAutoCheck)).toBool());
        EXPECT_EQ(service.value(QString::fromLatin1(kAppUpdateChannel)).toString(),
                  QStringLiteral("stable"));
        EXPECT_FALSE(service.contains(QString::fromLatin1(legacy::kAppUpdateCheckFrequency)));

        QSettings reader(guard.path(), QSettings::IniFormat);
        EXPECT_TRUE(reader.contains(QString::fromLatin1(kAppUpdateAutoCheck)));
        EXPECT_FALSE(reader.value(QString::fromLatin1(kAppUpdateAutoCheck)).toBool());
        EXPECT_FALSE(reader.contains(QString::fromLatin1(legacy::kAppUpdateCheckFrequency)));
    }

    // 2. "weekly" -> autoCheckUpdate=true and removes legacy key from config.ini.
    {
        QTemporaryDir sandbox;
        ASSERT_TRUE(sandbox.isValid());
        infra::platform::PathResolver pathResolver = makeIsolatedResolver(sandbox.path());
        ConfigFileGuard guard(pathResolver.resolveConfigDir());
        {
            QSettings writer(guard.path(), QSettings::IniFormat);
            writer.setValue(QString::fromLatin1(legacy::kAppUpdateCheckFrequency), QStringLiteral("weekly"));
        }

        infra::config::SettingsService service(pathResolver);
        EXPECT_TRUE(service.value(QString::fromLatin1(kAppUpdateAutoCheck)).toBool());
        EXPECT_FALSE(service.contains(QString::fromLatin1(legacy::kAppUpdateCheckFrequency)));

        QSettings reader(guard.path(), QSettings::IniFormat);
        EXPECT_TRUE(reader.value(QString::fromLatin1(kAppUpdateAutoCheck)).toBool());
        EXPECT_FALSE(reader.contains(QString::fromLatin1(legacy::kAppUpdateCheckFrequency)));
    }
}
