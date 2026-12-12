// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../core/Config.h"
#include "../../../core/common/SettingsController.h"
#include "../../../ui/application/LanguageCoordinator.h"
#include "../../mocks/UiTestDoubles.h"

#include <QLocale>

namespace {

using ui::application::LanguageCoordinator;

TEST(LanguageCoordinatorTest, SupportedLanguagesRegistryIsCompleteAndConsistent) {
    const auto languages = LanguageCoordinator::supportedLanguages();
    ASSERT_EQ(languages.size(), 4u);

    const auto* systemDesc = LanguageCoordinator::findLanguageDescriptor(QStringLiteral("system"));
    ASSERT_NE(systemDesc, nullptr);
    EXPECT_EQ(systemDesc->nativeName, nullptr);
    EXPECT_TRUE(systemDesc->qtBaseName.isEmpty());
    EXPECT_TRUE(systemDesc->appQmFileName.isEmpty());

    const auto* enDesc = LanguageCoordinator::findLanguageDescriptor(QStringLiteral("en_US"));
    ASSERT_NE(enDesc, nullptr);
    EXPECT_STREQ(enDesc->nativeName, "English");
    EXPECT_TRUE(enDesc->qtBaseName.isEmpty());
    EXPECT_TRUE(enDesc->appQmFileName.isEmpty());

    const auto* zhCnDesc = LanguageCoordinator::findLanguageDescriptor(QStringLiteral("zh_CN"));
    ASSERT_NE(zhCnDesc, nullptr);
    EXPECT_EQ(QString::fromUtf8(zhCnDesc->nativeName), QStringLiteral("简体中文"));
    EXPECT_EQ(zhCnDesc->qtBaseName, QLatin1StringView("qtbase_zh_CN"));
    EXPECT_EQ(zhCnDesc->appQmFileName, QLatin1StringView("Modbus-Tools_zh_CN.qm"));

    const auto* zhTwDesc = LanguageCoordinator::findLanguageDescriptor(QStringLiteral("zh_TW"));
    ASSERT_NE(zhTwDesc, nullptr);
    EXPECT_EQ(QString::fromUtf8(zhTwDesc->nativeName), QStringLiteral("繁體中文"));
    EXPECT_EQ(zhTwDesc->qtBaseName, QLatin1StringView("qtbase_zh_TW"));
    EXPECT_EQ(zhTwDesc->appQmFileName, QLatin1StringView("Modbus-Tools_zh_TW.qm"));
}

TEST(LanguageCoordinatorTest, ResolveSystemLocaleMapsUiLanguagesAccurately) {
    const QLocale neutralFallback(QLocale::English, QLocale::UnitedStates);

    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-SG")}, neutralFallback),
              QStringLiteral("zh_CN"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-CN")}, neutralFallback),
              QStringLiteral("zh_CN"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-Hans-CN")}, neutralFallback),
              QStringLiteral("zh_CN"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-HK")}, neutralFallback),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-MO")}, neutralFallback),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-Hant")}, neutralFallback),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("zh-TW")}, neutralFallback),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("en-GB")}, neutralFallback),
              QStringLiteral("en_US"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("ja-JP")}, neutralFallback),
              QStringLiteral("en_US"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("ja-JP"), QStringLiteral("zh-HK")},
                                                       neutralFallback),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({QStringLiteral("en-GB"), QStringLiteral("zh-CN")},
                                                       neutralFallback),
              QStringLiteral("en_US"));
}

TEST(LanguageCoordinatorTest, ResolveSystemLocaleFallsBackToQLocaleWhenUiLanguagesEmpty) {
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({}, QLocale(QLocale::Chinese, QLocale::Taiwan)),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({}, QLocale(QLocale::Chinese, QLocale::HongKong)),
              QStringLiteral("zh_TW"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({}, QLocale(QLocale::Chinese, QLocale::China)),
              QStringLiteral("zh_CN"));
    EXPECT_EQ(LanguageCoordinator::resolveSystemLocale({}, QLocale(QLocale::French, QLocale::France)),
              QStringLiteral("en_US"));
}

TEST(LanguageCoordinatorTest, ApplyLanguageNormalizesUnknownLocaleAndPersists) {
    tests::mocks::FakeSettingsService settingsService;
    core::common::SettingsController settingsController(&settingsService);
    LanguageCoordinator coordinator(&settingsController);

    coordinator.applyLanguage(QStringLiteral("  zh_TW  "));
    EXPECT_EQ(coordinator.currentLocale(), QStringLiteral("zh_TW"));
    EXPECT_EQ(coordinator.effectiveLocale(), QStringLiteral("zh_TW"));
    EXPECT_EQ(settingsController.language(), QStringLiteral("zh_TW"));

    coordinator.applyLanguage(QStringLiteral("fr_FR"));
    EXPECT_EQ(coordinator.currentLocale(), QString::fromLatin1(config::App::kLocaleSystem));
    EXPECT_EQ(settingsController.language(), QString::fromLatin1(config::App::kLocaleSystem));
    EXPECT_EQ(LanguageCoordinator::translationFileNameForLocale(QStringLiteral("en_US")), QString());
    EXPECT_EQ(LanguageCoordinator::translationFileNameForLocale(QStringLiteral("zh_CN")),
              QStringLiteral("Modbus-Tools_zh_CN.qm"));
}

} // namespace
