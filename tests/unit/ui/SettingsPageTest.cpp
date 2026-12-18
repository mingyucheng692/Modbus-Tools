// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "views/settings/SettingsPage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <spdlog/common.h>

namespace {

using ui::application::UpdateInlinePhase;
using ui::application::UpdateInlineState;
using ui::common::Theme;
using ui::views::settings::ModbusSettingsSnapshot;
using ui::views::settings::SettingsPage;

TEST(SettingsPageTest, GeneralCardEmitsLanguageAndThemeChangesAndPreservesSelectionOnRetranslate) {
    SettingsPage page;
    auto* langCombo = page.findChild<QComboBox*>(QStringLiteral("settingsLanguageCombo"));
    auto* darkBtn = page.findChild<QPushButton*>(QStringLiteral("settingsThemeDarkBtn"));
    auto* lightBtn = page.findChild<QPushButton*>(QStringLiteral("settingsThemeLightBtn"));
    ASSERT_NE(langCombo, nullptr);
    ASSERT_NE(darkBtn, nullptr);
    ASSERT_NE(lightBtn, nullptr);

    QSignalSpy langSpy(&page, &SettingsPage::languageChanged);
    QSignalSpy themeSpy(&page, &SettingsPage::themeModeChanged);

    // Programmatic setters must not emit signals.
    page.setLanguage(QStringLiteral("zh_CN"));
    page.setThemeMode(Theme::Mode::Light);
    EXPECT_EQ(langSpy.count(), 0);
    EXPECT_EQ(themeSpy.count(), 0);
    EXPECT_TRUE(lightBtn->isChecked());

    // User interactions emit immediately (Instant-Apply).
    const int zhTwIdx = langCombo->findData(QStringLiteral("zh_TW"));
    ASSERT_GE(zhTwIdx, 0);
    langCombo->setCurrentIndex(zhTwIdx);
    ASSERT_EQ(langSpy.count(), 1);
    EXPECT_EQ(langSpy.takeFirst().at(0).toString(), QStringLiteral("zh_TW"));

    darkBtn->click();
    ASSERT_EQ(themeSpy.count(), 1);
    EXPECT_EQ(themeSpy.takeFirst().at(0).value<Theme::Mode>(), Theme::Mode::Dark);

    // Retranslation preserves selected combo values without emitting spurious signals.
    page.retranslateUi();
    EXPECT_EQ(langCombo->currentData().toString(), QStringLiteral("zh_TW"));
    EXPECT_EQ(langSpy.count(), 0);
}

TEST(SettingsPageTest, ModbusCardRetryControlsToggleAndInstantApplySignals) {
    SettingsPage page;
    auto* timeoutSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsTimeoutSpin"));
    auto* retryCheck = page.findChild<QCheckBox*>(QStringLiteral("settingsRetryEnableCheck"));
    auto* retryCountSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsRetryCountSpin"));
    auto* retryIntervalSpin = page.findChild<QSpinBox*>(QStringLiteral("settingsRetryIntervalSpin"));
    auto* addrCombo = page.findChild<QComboBox*>(QStringLiteral("settingsAddressBaseCombo"));
    ASSERT_NE(timeoutSpin, nullptr);
    ASSERT_NE(retryCheck, nullptr);
    ASSERT_NE(retryCountSpin, nullptr);
    ASSERT_NE(retryIntervalSpin, nullptr);
    ASSERT_NE(addrCombo, nullptr);

    QSignalSpy modbusSpy(&page, &SettingsPage::modbusSettingsChanged);
    QSignalSpy addrSpy(&page, &SettingsPage::addressBaseChanged);

    page.setModbusSettings(ModbusSettingsSnapshot{
        1500, 4, 250, false, ::modbus::address::AddressBase::Offset0Based
    });
    EXPECT_EQ(modbusSpy.count(), 0);
    EXPECT_EQ(addrSpy.count(), 0);
    EXPECT_FALSE(retryCountSpin->isEnabled());
    EXPECT_FALSE(retryIntervalSpin->isEnabled());

    retryCheck->setChecked(true);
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

    addrCombo->setCurrentIndex(1);
    ASSERT_EQ(addrSpy.count(), 1);
    EXPECT_EQ(addrSpy.takeFirst().at(0).value<::modbus::address::AddressBase>(),
              ::modbus::address::AddressBase::PlcAddress1Based);

    // Reverse sync from external ModbusPage must not re-emit.
    page.setAddressBase(::modbus::address::AddressBase::Offset0Based);
    EXPECT_EQ(addrCombo->currentIndex(), 0);
    EXPECT_EQ(addrSpy.count(), 0);
}

TEST(SettingsPageTest, DiagnosticsAndAboutCardsHandleLogLevelFallbackAndActions) {
    SettingsPage page;
    auto* logCombo = page.findChild<QComboBox*>(QStringLiteral("settingsLogLevelCombo"));
    auto* openLogsBtn = page.findChild<QPushButton*>(QStringLiteral("settingsOpenLogFolderBtn"));
    auto* aboutLabel = page.findChild<QLabel*>(QStringLiteral("settingsAboutBodyLabel"));
    auto* disclaimerBtn = page.findChild<QPushButton*>(QStringLiteral("settingsReviewDisclaimerBtn"));
    ASSERT_NE(logCombo, nullptr);
    ASSERT_NE(openLogsBtn, nullptr);
    ASSERT_NE(aboutLabel, nullptr);
    ASSERT_NE(disclaimerBtn, nullptr);

    // Out-of-range log level falls back to info.
    page.setLogLevel(999);
    EXPECT_EQ(logCombo->currentData().toInt(), static_cast<int>(spdlog::level::info));

    QSignalSpy logSpy(&page, &SettingsPage::logLevelChanged);
    QSignalSpy folderSpy(&page, &SettingsPage::openLogFolderRequested);
    QSignalSpy disclaimerSpy(&page, &SettingsPage::reviewDisclaimerRequested);

    const int warnIdx = logCombo->findData(static_cast<int>(spdlog::level::warn));
    ASSERT_GE(warnIdx, 0);
    logCombo->setCurrentIndex(warnIdx);
    ASSERT_EQ(logSpy.count(), 1);
    EXPECT_EQ(logSpy.takeFirst().at(0).toInt(), static_cast<int>(spdlog::level::warn));

    openLogsBtn->click();
    EXPECT_EQ(folderSpy.count(), 1);

    disclaimerBtn->click();
    EXPECT_EQ(disclaimerSpy.count(), 1);

    page.setAppVersion(QStringLiteral("2.3.4"));
    const QString aboutHtml = aboutLabel->text();
    EXPECT_TRUE(aboutHtml.contains(QStringLiteral("v2.3.4")));
    EXPECT_TRUE(aboutHtml.contains(QStringLiteral("mingyucheng692")));
    EXPECT_TRUE(aboutHtml.contains(QStringLiteral("Lucide")));
    EXPECT_TRUE(aboutHtml.contains(QStringLiteral("issues")));
}

TEST(SettingsPageTest, UpdatesCardControlsAutoCheckAndChannelWithSignalIsolation) {
    SettingsPage page;
    auto* autoCheck = page.findChild<QCheckBox*>(QStringLiteral("settingsAutoCheckUpdateCheck"));
    auto* channelCombo = page.findChild<QComboBox*>(QStringLiteral("settingsUpdateChannelCombo"));
    ASSERT_NE(autoCheck, nullptr);
    ASSERT_NE(channelCombo, nullptr);

    QSignalSpy autoSpy(&page, &SettingsPage::autoCheckUpdateChanged);
    QSignalSpy channelSpy(&page, &SettingsPage::updateChannelChanged);

    page.setAutoCheckUpdate(false);
    page.setUpdateChannel(core::update::UpdateChannel::Prerelease);
    EXPECT_EQ(autoSpy.count(), 0);
    EXPECT_EQ(channelSpy.count(), 0);
    EXPECT_FALSE(autoCheck->isChecked());
    EXPECT_EQ(channelCombo->currentData().toInt(), static_cast<int>(core::update::UpdateChannel::Prerelease));

    autoCheck->setChecked(true);
    ASSERT_EQ(autoSpy.count(), 1);
    EXPECT_TRUE(autoSpy.takeFirst().at(0).toBool());

    const int stableIdx = channelCombo->findData(static_cast<int>(core::update::UpdateChannel::Stable));
    ASSERT_GE(stableIdx, 0);
    channelCombo->setCurrentIndex(stableIdx);
    ASSERT_EQ(channelSpy.count(), 1);
    EXPECT_EQ(channelSpy.takeFirst().at(0).value<core::update::UpdateChannel>(),
              core::update::UpdateChannel::Stable);

    page.retranslateUi();
    EXPECT_EQ(channelCombo->currentData().toInt(), static_cast<int>(core::update::UpdateChannel::Stable));
    EXPECT_EQ(channelSpy.count(), 0);
}

TEST(SettingsPageTest, UpdatesCardRendersAllPlatformInlinePhasesWithoutClipboardAccess) {
    SettingsPage page;
    auto* checkBtn = page.findChild<QPushButton*>(QStringLiteral("settingsCheckUpdatesBtn"));
    auto* inlineArea = page.findChild<QWidget*>(QStringLiteral("settingsUpdateInlineArea"));
    auto* progressBar = page.findChild<QProgressBar*>(QStringLiteral("settingsUpdateProgressBar"));
    auto* updateNowBtn = page.findChild<QPushButton*>(QStringLiteral("settingsUpdateNowBtn"));
    auto* installBtn = page.findChild<QPushButton*>(QStringLiteral("settingsInstallRestartBtn"));
    auto* cancelBtn = page.findChild<QPushButton*>(QStringLiteral("settingsCancelUpdateBtn"));
    auto* openBtn = page.findChild<QPushButton*>(QStringLiteral("settingsOpenDownloadBtn"));
    auto* linuxArea = page.findChild<QWidget*>(QStringLiteral("settingsLinuxCommandArea"));
    auto* linuxEdit = page.findChild<QPlainTextEdit*>(QStringLiteral("settingsLinuxCommandEdit"));
    auto* linuxSha = page.findChild<QLabel*>(QStringLiteral("settingsLinuxShaLabel"));
    auto* copyBtn = page.findChild<QPushButton*>(QStringLiteral("settingsCopyCommandBtn"));
    ASSERT_NE(checkBtn, nullptr);
    ASSERT_NE(inlineArea, nullptr);
    ASSERT_NE(progressBar, nullptr);
    ASSERT_NE(updateNowBtn, nullptr);
    ASSERT_NE(installBtn, nullptr);
    ASSERT_NE(cancelBtn, nullptr);
    ASSERT_NE(openBtn, nullptr);
    ASSERT_NE(linuxArea, nullptr);
    ASSERT_NE(linuxEdit, nullptr);
    ASSERT_NE(linuxSha, nullptr);
    ASSERT_NE(copyBtn, nullptr);

    // Idle hides inline area.
    EXPECT_TRUE(inlineArea->isHidden());

    // Windows Available -> shows Update Main Program + Download Full Package.
    UpdateInlineState winAvail;
    winAvail.phase = UpdateInlinePhase::Available;
    winAvail.guidance = core::update::UpdateGuidance::AutomaticInstaller;
    winAvail.installMode = core::update::UpdateInstallMode::AutomaticInstaller;
    winAvail.currentVersion = QStringLiteral("1.0.0");
    winAvail.latestVersion = QStringLiteral("1.1.0");
    winAvail.downloadUrl = QStringLiteral("https://example.invalid/release");
    page.setUpdateState(winAvail);
    EXPECT_FALSE(inlineArea->isHidden());
    EXPECT_FALSE(updateNowBtn->isHidden());
    EXPECT_FALSE(openBtn->isHidden());
    EXPECT_TRUE(installBtn->isHidden());
    EXPECT_TRUE(cancelBtn->isHidden());
    EXPECT_TRUE(linuxArea->isHidden());

    QSignalSpy startSpy(&page, &SettingsPage::startSilentUpdateRequested);
    updateNowBtn->click();
    EXPECT_EQ(startSpy.count(), 1);

    // Downloading -> disables Check Now and Channel combo, shows progress + cancel.
    UpdateInlineState dl = winAvail;
    dl.phase = UpdateInlinePhase::Downloading;
    dl.progressPercent = 42;
    dl.canCheckNow = false;
    page.setUpdateState(dl);
    auto* channelCombo = page.findChild<QComboBox*>(QStringLiteral("settingsUpdateChannelCombo"));
    ASSERT_NE(channelCombo, nullptr);
    EXPECT_FALSE(checkBtn->isEnabled());
    EXPECT_FALSE(channelCombo->isEnabled());
    EXPECT_FALSE(progressBar->isHidden());
    EXPECT_EQ(progressBar->value(), 42);
    EXPECT_FALSE(cancelBtn->isHidden());

    QSignalSpy cancelSpy(&page, &SettingsPage::cancelUpdateRequested);
    cancelBtn->click();
    EXPECT_EQ(cancelSpy.count(), 1);

    // Verifying -> indeterminate progress bar.
    UpdateInlineState verifying = dl;
    verifying.phase = UpdateInlinePhase::Verifying;
    page.setUpdateState(verifying);
    EXPECT_EQ(progressBar->minimum(), 0);
    EXPECT_EQ(progressBar->maximum(), 0);

    // ReadyToInstall -> shows Install & Restart Now.
    UpdateInlineState ready = winAvail;
    ready.phase = UpdateInlinePhase::ReadyToInstall;
    ready.canCheckNow = false;
    page.setUpdateState(ready);
    EXPECT_FALSE(installBtn->isHidden());
    EXPECT_TRUE(progressBar->isHidden());

    QSignalSpy installSpy(&page, &SettingsPage::installPreparedUpdateRequested);
    installBtn->click();
    EXPECT_EQ(installSpy.count(), 1);

    // Linux TerminalCommand -> shows command box, SHA-256, and emits copy signal without clipboard access.
    UpdateInlineState linuxAvail;
    linuxAvail.phase = UpdateInlinePhase::Available;
    linuxAvail.guidance = core::update::UpdateGuidance::TerminalCommand;
    linuxAvail.installMode = core::update::UpdateInstallMode::DownloadOnly;
    linuxAvail.currentVersion = QStringLiteral("1.0.0");
    linuxAvail.latestVersion = QStringLiteral("1.1.0");
    linuxAvail.linuxCommand = QStringLiteral("curl -LO https://example.invalid/app.AppImage");
    linuxAvail.linuxSha256 = QStringLiteral("deadbeef");
    linuxAvail.downloadUrl = QStringLiteral("https://example.invalid/releases");
    page.setUpdateState(linuxAvail);
    EXPECT_FALSE(linuxArea->isHidden());
    EXPECT_TRUE(updateNowBtn->isHidden());
    EXPECT_EQ(linuxEdit->toPlainText(), linuxAvail.linuxCommand);
    EXPECT_TRUE(linuxSha->text().contains(QStringLiteral("deadbeef")));

    QSignalSpy copySpy(&page, &SettingsPage::linuxCommandCopyRequested);
    copyBtn->click();
    ASSERT_EQ(copySpy.count(), 1);
    EXPECT_EQ(copySpy.takeFirst().at(0).toString(), linuxAvail.linuxCommand);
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
