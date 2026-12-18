// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "views/settings/SettingsPage.h"
#include "views/settings/SettingsSectionWidgets.h"
#include "widgets/DisclaimerDialog.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QtTest/QTest>
#include <spdlog/common.h>

namespace {

using ui::application::UpdateInlinePhase;
using ui::application::UpdateInlineState;
using ui::common::Theme;
using ui::views::settings::ModbusSettingsSnapshot;
using ui::views::settings::SettingsItemRow;
using ui::views::settings::SettingsPage;
using ui::views::settings::SettingsSwitch;

void clickRow(SettingsItemRow* row) {
    ASSERT_NE(row, nullptr);
    row->resize(360, 48);
    QTest::mouseClick(row, Qt::LeftButton);
}

TEST(SettingsPageTest, TieredNavigationAndRadioSubpagesHandleLanguageThemeAndBackNavigation) {
    SettingsPage page;
    page.resize(640, 720);
    page.show();

    auto* backBtn = page.findChild<QToolButton*>(QStringLiteral("settingsBackButton"));
    auto* pageTitle = page.findChild<QLabel*>(QStringLiteral("settingsPageTitleLabel"));
    auto* stack = page.findChild<QStackedWidget*>(QStringLiteral("settingsSubpageStack"));
    auto* langRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsLanguageRow"));
    auto* themeRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsThemeRow"));
    auto* zhTwOption = page.findChild<SettingsItemRow*>(QStringLiteral("settingsLangOption_zh_TW"));
    auto* darkOption = page.findChild<SettingsItemRow*>(QStringLiteral("settingsThemeOption_Dark"));
    auto* lightOption = page.findChild<SettingsItemRow*>(QStringLiteral("settingsThemeOption_Light"));
    ASSERT_NE(backBtn, nullptr);
    ASSERT_NE(pageTitle, nullptr);
    ASSERT_NE(stack, nullptr);
    ASSERT_NE(langRow, nullptr);
    ASSERT_NE(themeRow, nullptr);
    ASSERT_NE(zhTwOption, nullptr);
    ASSERT_NE(darkOption, nullptr);
    ASSERT_NE(lightOption, nullptr);

    EXPECT_EQ(stack->count(), 7);
    EXPECT_EQ(stack->currentIndex(), 0);
    EXPECT_TRUE(backBtn->isHidden());
    EXPECT_EQ(pageTitle->text(), QStringLiteral("Settings"));

    QSignalSpy langSpy(&page, &SettingsPage::languageChanged);
    QSignalSpy themeSpy(&page, &SettingsPage::themeModeChanged);

    // Programmatic setters update summaries & checkmarks without emitting signals.
    page.setLanguage(QStringLiteral("zh_CN"));
    page.setThemeMode(Theme::Mode::Light);
    EXPECT_EQ(langSpy.count(), 0);
    EXPECT_EQ(themeSpy.count(), 0);

    auto* langSummary = langRow->findChild<QLabel*>(QStringLiteral("settingsRowSummaryLabel"));
    auto* lightCheck = lightOption->findChild<QLabel*>(QStringLiteral("settingsRowTrailingIconLabel"));
    ASSERT_NE(langSummary, nullptr);
    ASSERT_NE(lightCheck, nullptr);
    EXPECT_EQ(langSummary->text(), QStringLiteral("简体中文"));
    EXPECT_FALSE(lightCheck->isHidden());

    // Drill down to Language subpage -> select zh_TW -> back to Home.
    clickRow(langRow);
    EXPECT_EQ(stack->currentIndex(), 1);
    EXPECT_FALSE(backBtn->isHidden());
    EXPECT_EQ(pageTitle->text(), QStringLiteral("Language"));

    clickRow(zhTwOption);
    ASSERT_EQ(langSpy.count(), 1);
    EXPECT_EQ(langSpy.takeFirst().at(0).toString(), QStringLiteral("zh_TW"));
    EXPECT_EQ(langSummary->text(), QStringLiteral("繁體中文"));

    backBtn->click();
    EXPECT_EQ(stack->currentIndex(), 0);
    EXPECT_TRUE(backBtn->isHidden());

    // Drill down to Theme subpage -> select Dark -> preserves selection on retranslate.
    clickRow(themeRow);
    EXPECT_EQ(stack->currentIndex(), 2);
    clickRow(darkOption);
    ASSERT_EQ(themeSpy.count(), 1);
    EXPECT_EQ(themeSpy.takeFirst().at(0).value<Theme::Mode>(), Theme::Mode::Dark);

    page.retranslateUi();
    EXPECT_EQ(langSummary->text(), QStringLiteral("繁體中文"));
    EXPECT_EQ(langSpy.count(), 0);
    EXPECT_EQ(themeSpy.count(), 0);
}

TEST(SettingsPageTest, ModbusSubpageControlsSwitchAndSummarySyncWithSignalIsolation) {
    SettingsPage page;
    page.resize(640, 720);
    page.show();

    auto* modbusRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsModbusRow"));
    auto* timeoutSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsTimeoutSpin"));
    auto* retrySwitch = page.findChild<SettingsSwitch*>(QStringLiteral("settingsRetryEnableSwitch"));
    auto* retryCountSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsRetryCountSpin"));
    auto* retryIntervalSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsRetryIntervalSpin"));
    auto* addrCombo = page.findChild<QComboBox*>(QStringLiteral("settingsAddressBaseCombo"));
    ASSERT_NE(modbusRow, nullptr);
    ASSERT_NE(timeoutSpin, nullptr);
    ASSERT_NE(retrySwitch, nullptr);
    ASSERT_NE(retryCountSpin, nullptr);
    ASSERT_NE(retryIntervalSpin, nullptr);
    ASSERT_NE(addrCombo, nullptr);

    auto* modbusSummary = modbusRow->findChild<QLabel*>(QStringLiteral("settingsRowSummaryLabel"));
    ASSERT_NE(modbusSummary, nullptr);

    clickRow(modbusRow);

    QSignalSpy modbusSpy(&page, &SettingsPage::modbusSettingsChanged);
    QSignalSpy addrSpy(&page, &SettingsPage::addressBaseChanged);

    page.setModbusSettings(ModbusSettingsSnapshot{
        1500, 4, 250, false, ::modbus::address::AddressBase::Offset0Based
    });
    EXPECT_EQ(modbusSpy.count(), 0);
    EXPECT_EQ(addrSpy.count(), 0);
    EXPECT_FALSE(retryCountSpin->isEnabled());
    EXPECT_FALSE(retryIntervalSpin->isEnabled());
    EXPECT_TRUE(modbusSummary->text().contains(QStringLiteral("1500")));

    QTest::mouseClick(retrySwitch, Qt::LeftButton);
    EXPECT_TRUE(retryCountSpin->isEnabled());
    EXPECT_TRUE(retryIntervalSpin->isEnabled());
    ASSERT_EQ(modbusSpy.count(), 1);
    const auto args = modbusSpy.takeFirst();
    EXPECT_EQ(args.at(0).toInt(), 1500);
    EXPECT_EQ(args.at(1).toInt(), 4);
    EXPECT_EQ(args.at(2).toInt(), 250);
    EXPECT_TRUE(args.at(3).toBool());

    timeoutSpin->setValue(2000);
    ASSERT_EQ(modbusSpy.count(), 1);
    EXPECT_EQ(modbusSpy.takeFirst().at(0).toInt(), 2000);
    EXPECT_TRUE(modbusSummary->text().contains(QStringLiteral("2000")));

    addrCombo->setCurrentIndex(1);
    ASSERT_EQ(addrSpy.count(), 1);
    EXPECT_EQ(addrSpy.takeFirst().at(0).value<::modbus::address::AddressBase>(),
              ::modbus::address::AddressBase::PlcAddress1Based);

    page.setAddressBase(::modbus::address::AddressBase::Offset0Based);
    EXPECT_EQ(addrCombo->currentIndex(), 0);
    EXPECT_EQ(addrSpy.count(), 0);

    auto* thresholdSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsUnresponsiveThresholdSpin"));
    auto* sampleRateSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsPollFrameSampleRateSpin"));
    ASSERT_NE(thresholdSpin, nullptr);
    ASSERT_NE(sampleRateSpin, nullptr);
    QSignalSpy advSpy(&page, &SettingsPage::modbusAdvancedSettingsChanged);
    thresholdSpin->setValue(5);
    ASSERT_EQ(advSpy.count(), 1);
    EXPECT_EQ(advSpy.takeFirst().at(0).toInt(), 5);
    sampleRateSpin->setValue(1);
    ASSERT_EQ(advSpy.count(), 1);
    EXPECT_EQ(advSpy.takeFirst().at(1).toInt(), 1);
}

TEST(SettingsPageTest, DiagnosticsAndDisclaimerSubpagesHandleSignalsAndSsotText) {
    SettingsPage page;
    page.resize(640, 720);
    page.show();

    auto* diagRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsDiagnosticsRow"));
    auto* warnOption = page.findChild<SettingsItemRow*>(QStringLiteral("settingsLogLevelOption_warn"));
    auto* infoOption = page.findChild<SettingsItemRow*>(QStringLiteral("settingsLogLevelOption_info"));
    auto* openLogRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsOpenLogFolderRow"));
    auto* openConfigRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsOpenConfigFolderRow"));
    auto* resetLayoutRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsResetWindowLayoutRow"));
    auto* disclaimerRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsDisclaimerRow"));
    auto* disclaimerBody = page.findChild<QLabel*>(QStringLiteral("settingsDisclaimerBodyLabel"));
    auto* learnMoreRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsDisclaimerLearnMoreRow"));
    ASSERT_NE(diagRow, nullptr);
    ASSERT_NE(warnOption, nullptr);
    ASSERT_NE(infoOption, nullptr);
    ASSERT_NE(openLogRow, nullptr);
    ASSERT_NE(openConfigRow, nullptr);
    ASSERT_NE(resetLayoutRow, nullptr);
    ASSERT_NE(disclaimerRow, nullptr);
    ASSERT_NE(disclaimerBody, nullptr);
    ASSERT_NE(learnMoreRow, nullptr);

    // Out-of-range log level falls back to info.
    page.setLogLevel(999);
    auto* infoCheck = infoOption->findChild<QLabel*>(QStringLiteral("settingsRowTrailingIconLabel"));
    ASSERT_NE(infoCheck, nullptr);
    EXPECT_FALSE(infoCheck->isHidden());

    QSignalSpy logSpy(&page, &SettingsPage::logLevelChanged);
    QSignalSpy folderSpy(&page, &SettingsPage::openLogFolderRequested);
    QSignalSpy configFolderSpy(&page, &SettingsPage::openConfigFolderRequested);
    QSignalSpy resetLayoutSpy(&page, &SettingsPage::resetWindowLayoutRequested);
    QSignalSpy urlSpy(&page, &SettingsPage::openExternalUrlRequested);

    clickRow(diagRow);
    clickRow(warnOption);
    ASSERT_EQ(logSpy.count(), 1);
    EXPECT_EQ(logSpy.takeFirst().at(0).toInt(), static_cast<int>(spdlog::level::warn));

    clickRow(openLogRow);
    EXPECT_EQ(folderSpy.count(), 1);

    clickRow(openConfigRow);
    EXPECT_EQ(configFolderSpy.count(), 1);

    clickRow(resetLayoutRow);
    EXPECT_EQ(resetLayoutSpy.count(), 1);

    // Disclaimer subpage shares DisclaimerDialog SSOT text and URL signal.
    page.findChild<QToolButton*>(QStringLiteral("settingsBackButton"))->click();
    clickRow(disclaimerRow);
    EXPECT_EQ(disclaimerBody->text(), ui::widgets::DisclaimerDialog::disclaimerBodyText());

    clickRow(learnMoreRow);
    ASSERT_EQ(urlSpy.count(), 1);
    EXPECT_EQ(urlSpy.takeFirst().at(0).toString(), ui::widgets::DisclaimerDialog::repositoryUrl());
}

TEST(SettingsPageTest, AboutUpdateSubpageDelegatesThroughFacadeAndSyncsHomeBadge) {
    SettingsPage page;
    page.resize(640, 860);
    page.show();

    auto* aboutRow = page.findChild<SettingsItemRow*>(QStringLiteral("settingsAboutRow"));
    auto* aboutSummary = aboutRow->findChild<QLabel*>(QStringLiteral("settingsRowSummaryLabel"));
    auto* aboutBadge = aboutRow->findChild<QWidget*>(QStringLiteral("settingsRowBadgeDot"));
    auto* autoSwitch = page.findChild<SettingsSwitch*>(QStringLiteral("aboutAutoCheckSwitch"));
    auto* channelCombo = page.findChild<QComboBox*>(QStringLiteral("aboutUpdateChannelCombo"));
    auto* checkBtn = page.findChild<QPushButton*>(QStringLiteral("aboutCheckUpdatesBtn"));
    auto* updateNowBtn = page.findChild<QPushButton*>(QStringLiteral("aboutUpdateNowBtn"));
    ASSERT_NE(aboutRow, nullptr);
    ASSERT_NE(aboutSummary, nullptr);
    ASSERT_NE(aboutBadge, nullptr);
    ASSERT_NE(autoSwitch, nullptr);
    ASSERT_NE(channelCombo, nullptr);
    ASSERT_NE(checkBtn, nullptr);
    ASSERT_NE(updateNowBtn, nullptr);

    page.setAppVersion(QStringLiteral("2.3.4"));
    EXPECT_EQ(aboutSummary->text(), QStringLiteral("v2.3.4"));

    EXPECT_TRUE(aboutBadge->isHidden());
    page.setUpdateIndicatorVisible(true);
    EXPECT_FALSE(aboutBadge->isHidden());

    clickRow(aboutRow);

    QSignalSpy autoSpy(&page, &SettingsPage::autoCheckUpdateChanged);
    QSignalSpy channelSpy(&page, &SettingsPage::updateChannelChanged);
    QSignalSpy checkSpy(&page, &SettingsPage::checkForUpdatesRequested);
    QSignalSpy startSpy(&page, &SettingsPage::startSilentUpdateRequested);
    QSignalSpy urlSpy(&page, &SettingsPage::openExternalUrlRequested);

    page.setAutoCheckUpdate(false);
    page.setUpdateChannel(core::update::UpdateChannel::Prerelease);
    EXPECT_EQ(autoSpy.count(), 0);
    EXPECT_EQ(channelSpy.count(), 0);

    QTest::mouseClick(autoSwitch, Qt::LeftButton);
    ASSERT_EQ(autoSpy.count(), 1);
    EXPECT_TRUE(autoSpy.takeFirst().at(0).toBool());

    channelCombo->setCurrentIndex(0);
    ASSERT_EQ(channelSpy.count(), 1);
    EXPECT_EQ(channelSpy.takeFirst().at(0).value<core::update::UpdateChannel>(),
              core::update::UpdateChannel::Stable);

    QTest::mouseClick(checkBtn, Qt::LeftButton);
    EXPECT_EQ(checkSpy.count(), 1);

    UpdateInlineState avail;
    avail.phase = UpdateInlinePhase::Available;
    avail.installMode = core::update::UpdateInstallMode::AutomaticInstaller;
    avail.guidance = core::update::UpdateGuidance::AutomaticInstaller;
    avail.currentVersion = QStringLiteral("1.0.6");
    avail.latestVersion = QStringLiteral("1.0.8");
    avail.downloadUrl = QStringLiteral("https://example.invalid/setup.exe");
    page.setUpdateState(avail);
    QCoreApplication::processEvents();
    EXPECT_FALSE(updateNowBtn->isHidden());

    QTest::mouseClick(updateNowBtn, Qt::LeftButton);
    EXPECT_EQ(startSpy.count(), 1);

    auto* projectRow = page.findChild<SettingsItemRow*>(QStringLiteral("aboutMoreProjectRow"));
    ASSERT_NE(projectRow, nullptr);
    clickRow(projectRow);
    ASSERT_EQ(urlSpy.count(), 1);
    EXPECT_EQ(urlSpy.takeFirst().at(0).toString(),
              QStringLiteral("https://github.com/mingyucheng692/Modbus-Tools"));
}

TEST(SettingsPageTest, MinimumWindowViewportWidthHasZeroCardOverflow) {
    SettingsPage page;
    // Simulate MainWindow 720x480 with expanded sidebar (138px) -> 582x480 page viewport.
    page.resize(582, 480);
    page.show();
    QCoreApplication::processEvents();

    auto* container = page.findChild<QWidget*>(QStringLiteral("settingsCardsContainer"));
    ASSERT_NE(container, nullptr);
    EXPECT_LE(container->width(), page.width());
}

} // namespace
