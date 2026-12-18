// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../ui/views/settings/AboutUpdateView.h"
#include "../../../ui/views/settings/SettingsSectionWidgets.h"

#include <QComboBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>
#include <QtTest/QTest>
#include <array>

namespace {

using ui::application::UpdateInlinePhase;
using ui::application::UpdateInlineState;
using ui::views::settings::AboutUpdateView;
using ui::views::settings::SettingsItemRow;
using ui::views::settings::SettingsSwitch;

TEST(AboutUpdateViewTest, HeroSwitchAndChannelSignalsIsolateSettersAndLockDuringBusy) {
    AboutUpdateView view;
    view.setAppVersion(QStringLiteral("1.0.8"));

    auto* versionPill = view.findChild<QLabel*>(QStringLiteral("aboutVersionPillLabel"));
    auto* heroBtn = view.findChild<QPushButton*>(QStringLiteral("aboutCheckUpdatesBtn"));
    auto* autoSwitch = view.findChild<SettingsSwitch*>(QStringLiteral("aboutAutoCheckSwitch"));
    auto* channelCombo = view.findChild<QComboBox*>(QStringLiteral("aboutUpdateChannelCombo"));
    ASSERT_NE(versionPill, nullptr);
    ASSERT_NE(heroBtn, nullptr);
    ASSERT_NE(autoSwitch, nullptr);
    ASSERT_NE(channelCombo, nullptr);

    EXPECT_EQ(versionPill->text(), QStringLiteral("v1.0.8"));

    QSignalSpy checkSpy(&view, &AboutUpdateView::checkForUpdatesRequested);
    QSignalSpy autoSpy(&view, &AboutUpdateView::autoCheckUpdateChanged);
    QSignalSpy channelSpy(&view, &AboutUpdateView::updateChannelChanged);

    view.setAutoCheckUpdate(false);
    view.setUpdateChannel(core::update::UpdateChannel::Prerelease);
    EXPECT_FALSE(autoSwitch->isChecked());
    EXPECT_EQ(autoSpy.count(), 0);
    EXPECT_EQ(channelSpy.count(), 0);

    QTest::mouseClick(heroBtn, Qt::LeftButton);
    EXPECT_EQ(checkSpy.count(), 1);

    QTest::mouseClick(autoSwitch, Qt::LeftButton);
    ASSERT_EQ(autoSpy.count(), 1);
    EXPECT_TRUE(autoSpy.takeFirst().at(0).toBool());

    channelCombo->setCurrentIndex(0);
    ASSERT_EQ(channelSpy.count(), 1);
    EXPECT_EQ(channelSpy.takeFirst().at(0).value<core::update::UpdateChannel>(),
              core::update::UpdateChannel::Stable);

    UpdateInlineState downloading;
    downloading.phase = UpdateInlinePhase::Downloading;
    downloading.latestVersion = QStringLiteral("1.1.0");
    downloading.progressPercent = 40;
    downloading.canCheckNow = false;
    view.setUpdateState(downloading);
    EXPECT_FALSE(heroBtn->isEnabled());
    EXPECT_FALSE(channelCombo->isEnabled());
}

TEST(AboutUpdateViewTest, RendersWindowsLinuxMacBranchesWithoutPlatformMacros) {
    AboutUpdateView view;
    view.resize(760, 900);
    view.show();

    auto* statusLabel = view.findChild<QLabel*>(QStringLiteral("aboutUpdateStatusLabel"));
    auto* progressBar = view.findChild<QProgressBar*>(QStringLiteral("aboutUpdateProgressBar"));
    auto* updateNowBtn = view.findChild<QPushButton*>(QStringLiteral("aboutUpdateNowBtn"));
    auto* installBtn = view.findChild<QPushButton*>(QStringLiteral("aboutInstallRestartBtn"));
    auto* cancelBtn = view.findChild<QPushButton*>(QStringLiteral("aboutCancelUpdateBtn"));
    auto* openDownloadBtn = view.findChild<QPushButton*>(QStringLiteral("aboutOpenDownloadBtn"));
    auto* linuxArea = view.findChild<QWidget*>(QStringLiteral("aboutLinuxCommandArea"));
    auto* linuxEdit = view.findChild<QPlainTextEdit*>(QStringLiteral("aboutLinuxCommandEdit"));
    auto* linuxShaLabel = view.findChild<QLabel*>(QStringLiteral("aboutLinuxShaLabel"));
    auto* copyBtn = view.findChild<QPushButton*>(QStringLiteral("aboutCopyCommandBtn"));
    ASSERT_NE(statusLabel, nullptr);
    ASSERT_NE(progressBar, nullptr);
    ASSERT_NE(updateNowBtn, nullptr);
    ASSERT_NE(installBtn, nullptr);
    ASSERT_NE(cancelBtn, nullptr);
    ASSERT_NE(openDownloadBtn, nullptr);
    ASSERT_NE(linuxArea, nullptr);
    ASSERT_NE(linuxEdit, nullptr);
    ASSERT_NE(linuxShaLabel, nullptr);
    ASSERT_NE(copyBtn, nullptr);

    QSignalSpy urlSpy(&view, &AboutUpdateView::openExternalUrlRequested);
    QSignalSpy copySpy(&view, &AboutUpdateView::linuxCommandCopyRequested);

    // 1. Windows AutomaticInstaller branch
    UpdateInlineState winAvailable;
    winAvailable.phase = UpdateInlinePhase::Available;
    winAvailable.installMode = core::update::UpdateInstallMode::AutomaticInstaller;
    winAvailable.guidance = core::update::UpdateGuidance::AutomaticInstaller;
    winAvailable.currentVersion = QStringLiteral("1.0.6");
    winAvailable.latestVersion = QStringLiteral("1.0.8");
    winAvailable.downloadUrl = QStringLiteral("https://example.com/win.zip");
    view.setUpdateState(winAvailable);

    EXPECT_FALSE(updateNowBtn->isHidden());
    EXPECT_FALSE(openDownloadBtn->isHidden());
    EXPECT_TRUE(linuxArea->isHidden());
    EXPECT_TRUE(installBtn->isHidden());
    EXPECT_TRUE(cancelBtn->isHidden());

    // 2. Linux TerminalCommand branch + copy signal (zero system clipboard call)
    UpdateInlineState linuxAvailable;
    linuxAvailable.phase = UpdateInlinePhase::Available;
    linuxAvailable.installMode = core::update::UpdateInstallMode::DownloadOnly;
    linuxAvailable.guidance = core::update::UpdateGuidance::TerminalCommand;
    linuxAvailable.currentVersion = QStringLiteral("1.0.6");
    linuxAvailable.latestVersion = QStringLiteral("1.0.8");
    linuxAvailable.linuxCommand = QStringLiteral("curl -LO https://example.com/linux.tar.gz");
    linuxAvailable.downloadUrl = QStringLiteral("https://example.com/releases");
    view.setUpdateState(linuxAvailable);

    EXPECT_TRUE(updateNowBtn->isHidden());
    EXPECT_FALSE(linuxArea->isHidden());
    EXPECT_FALSE(openDownloadBtn->isHidden());
    EXPECT_EQ(linuxEdit->toPlainText(), linuxAvailable.linuxCommand);
    EXPECT_TRUE(linuxShaLabel->text().contains(QStringLiteral("unavailable")));

    QTest::mouseClick(copyBtn, Qt::LeftButton);
    ASSERT_EQ(copySpy.count(), 1);
    EXPECT_EQ(copySpy.takeFirst().at(0).toString(), linuxAvailable.linuxCommand);

    // 3. macOS OpenDownloadPage branch
    UpdateInlineState macAvailable;
    macAvailable.phase = UpdateInlinePhase::Available;
    macAvailable.installMode = core::update::UpdateInstallMode::DownloadOnly;
    macAvailable.guidance = core::update::UpdateGuidance::OpenDownloadPage;
    macAvailable.currentVersion = QStringLiteral("1.0.6");
    macAvailable.latestVersion = QStringLiteral("1.0.8");
    macAvailable.downloadUrl = QStringLiteral("https://example.com/mac.dmg");
    view.setUpdateState(macAvailable);

    EXPECT_TRUE(updateNowBtn->isHidden());
    EXPECT_TRUE(linuxArea->isHidden());
    EXPECT_FALSE(openDownloadBtn->isHidden());

    QTest::mouseClick(openDownloadBtn, Qt::LeftButton);
    ASSERT_EQ(urlSpy.count(), 1);
    EXPECT_EQ(urlSpy.takeFirst().at(0).toString(), macAvailable.downloadUrl);
}

TEST(AboutUpdateViewTest, ReleaseNotesDeduplicatesMarkdownAndFiltersUnsafeUrls) {
    AboutUpdateView view;
    auto* notesArea = view.findChild<QWidget*>(QStringLiteral("aboutReleaseNotesArea"));
    auto* notesBrowser = view.findChild<QTextBrowser*>(QStringLiteral("aboutReleaseNotesBrowser"));
    ASSERT_NE(notesArea, nullptr);
    ASSERT_NE(notesBrowser, nullptr);

    EXPECT_FALSE(notesBrowser->openExternalLinks());
    EXPECT_FALSE(notesBrowser->openLinks());
    EXPECT_TRUE(notesArea->isHidden());

    QSignalSpy urlSpy(&view, &AboutUpdateView::openExternalUrlRequested);
    QSignalSpy docChangeSpy(notesBrowser->document(), &QTextDocument::contentsChanged);

    UpdateInlineState available;
    available.phase = UpdateInlinePhase::Available;
    available.currentVersion = QStringLiteral("1.0.6");
    available.latestVersion = QStringLiteral("1.0.8-rc.5");
    available.releaseNotes = QStringLiteral("## Highlights\n- Faster frame decoding");
    view.setUpdateState(available);

    EXPECT_FALSE(notesArea->isHidden());
    EXPECT_TRUE(notesBrowser->toPlainText().contains(QStringLiteral("Faster frame decoding")));
    const int rendersAfterAvailable = docChangeSpy.count();
    EXPECT_GT(rendersAfterAvailable, 0);

    // Progress updates sharing identical releaseNotes must not re-parse Markdown.
    UpdateInlineState downloading = available;
    downloading.phase = UpdateInlinePhase::Downloading;
    downloading.canCheckNow = false;
    downloading.progressPercent = 15;
    view.setUpdateState(downloading);
    downloading.progressPercent = 75;
    view.setUpdateState(downloading);
    EXPECT_EQ(docChangeSpy.count(), rendersAfterAvailable);
    EXPECT_FALSE(notesArea->isHidden());

    // Allowed HTTP/HTTPS anchor clicks emit openExternalUrlRequested; non-HTTP are ignored.
    emit notesBrowser->anchorClicked(QUrl(QStringLiteral("javascript:alert(1)")));
    emit notesBrowser->anchorClicked(QUrl(QStringLiteral("file:///C:/Windows/System32")));
    emit notesBrowser->anchorClicked(QUrl(QStringLiteral("#section")));
    EXPECT_EQ(urlSpy.count(), 0);

    emit notesBrowser->anchorClicked(QUrl(QStringLiteral("https://github.com/mingyucheng692/Modbus-Tools/pull/42")));
    ASSERT_EQ(urlSpy.count(), 1);
    EXPECT_EQ(urlSpy.takeFirst().at(0).toString(),
              QStringLiteral("https://github.com/mingyucheng692/Modbus-Tools/pull/42"));

    // Non-update phases hide release notes cleanly.
    UpdateInlineState upToDate;
    upToDate.phase = UpdateInlinePhase::UpToDate;
    upToDate.currentVersion = QStringLiteral("1.0.8");
    view.setUpdateState(upToDate);
    EXPECT_TRUE(notesArea->isHidden());
}

TEST(AboutUpdateViewTest, MoreSectionEmitsAllFiveOpenSourceUrls) {
    AboutUpdateView view;
    QSignalSpy urlSpy(&view, &AboutUpdateView::openExternalUrlRequested);

    struct ExpectedLink {
        const char* objectName;
        const char* expectedUrl;
    };
    constexpr std::array<ExpectedLink, 5> kExpectedLinks = {{
        {"aboutMoreProjectRow", "https://github.com/mingyucheng692/Modbus-Tools"},
        {"aboutMoreIssuesRow", "https://github.com/mingyucheng692/Modbus-Tools/issues"},
        {"aboutMoreQtRow", "https://www.qt.io/"},
        {"aboutMoreSpdlogRow", "https://github.com/gabime/spdlog"},
        {"aboutMoreLucideRow", "https://lucide.dev/"},
    }};

    for (const auto& entry : kExpectedLinks) {
        auto* row = view.findChild<SettingsItemRow*>(QString::fromLatin1(entry.objectName));
        ASSERT_NE(row, nullptr);
        row->resize(360, 48);
        QTest::mouseClick(row, Qt::LeftButton);
        ASSERT_EQ(urlSpy.count(), 1);
        EXPECT_EQ(urlSpy.takeFirst().at(0).toString(), QString::fromLatin1(entry.expectedUrl));
    }
}

} // namespace
