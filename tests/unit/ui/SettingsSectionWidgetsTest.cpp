// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../ui/common/AppIcons.h"
#include "../../../ui/views/settings/SettingsSectionWidgets.h"

#include <QApplication>
#include <QFrame>
#include <QLabel>
#include <QPalette>
#include <QSignalBlocker>
#include <QSignalSpy>
#include <QtTest/QTest>

namespace {

using ui::common::AppIcon;
using ui::views::settings::SettingsGroupCard;
using ui::views::settings::SettingsItemRow;
using ui::views::settings::SettingsSwitch;

TEST(SettingsSectionWidgetsTest, SwitchTogglesSynchronouslyWithoutAnimationDelay) {
    SettingsSwitch toggle;
    EXPECT_FALSE(toggle.isChecked());

    QSignalSpy toggledSpy(&toggle, &SettingsSwitch::toggled);
    QTest::mouseClick(&toggle, Qt::LeftButton);
    EXPECT_TRUE(toggle.isChecked());
    EXPECT_EQ(toggledSpy.count(), 1);
    EXPECT_TRUE(toggledSpy.takeFirst().at(0).toBool());

    {
        const QSignalBlocker blocker(&toggle);
        toggle.setChecked(false);
    }
    EXPECT_FALSE(toggle.isChecked());
    EXPECT_EQ(toggledSpy.count(), 0);

    toggle.setEnabled(false);
    QTest::mouseClick(&toggle, Qt::LeftButton);
    EXPECT_FALSE(toggle.isChecked());
    EXPECT_EQ(toggledSpy.count(), 0);

    // Ensure paintEvent runs cleanly under both light and dark palettes.
    QPalette darkPal;
    darkPal.setColor(QPalette::Window, QColor(0x1E, 0x22, 0x28));
    toggle.setPalette(darkPal);
    EXPECT_FALSE(toggle.grab().isNull());
}

TEST(SettingsSectionWidgetsTest, ItemRowHandlesClickKeyboardSummaryBadgeAndIcons) {
    SettingsItemRow row;
    row.setIcon(AppIcon::Language);
    row.setTitle(QStringLiteral("Language"));
    row.setSubtitle(QStringLiteral("Choose interface language"));
    row.setSummaryText(QStringLiteral("English"));
    row.setBadgeVisible(true);
    row.setTrailingIcon(AppIcon::ChevronRight);

    auto* iconLabel = row.findChild<QLabel*>(QStringLiteral("settingsRowIconLabel"));
    auto* titleLabel = row.findChild<QLabel*>(QStringLiteral("settingsRowTitleLabel"));
    auto* subtitleLabel = row.findChild<QLabel*>(QStringLiteral("settingsRowSubtitleLabel"));
    auto* summaryLabel = row.findChild<QLabel*>(QStringLiteral("settingsRowSummaryLabel"));
    auto* badgeDot = row.findChild<QWidget*>(QStringLiteral("settingsRowBadgeDot"));
    auto* trailingLabel = row.findChild<QLabel*>(QStringLiteral("settingsRowTrailingIconLabel"));

    ASSERT_NE(iconLabel, nullptr);
    ASSERT_NE(titleLabel, nullptr);
    ASSERT_NE(subtitleLabel, nullptr);
    ASSERT_NE(summaryLabel, nullptr);
    ASSERT_NE(badgeDot, nullptr);
    ASSERT_NE(trailingLabel, nullptr);

    EXPECT_FALSE(iconLabel->pixmap(Qt::ReturnByValue).isNull());
    EXPECT_FALSE(trailingLabel->pixmap(Qt::ReturnByValue).isNull());
    EXPECT_EQ(titleLabel->text(), QStringLiteral("Language"));
    EXPECT_EQ(subtitleLabel->text(), QStringLiteral("Choose interface language"));
    EXPECT_EQ(summaryLabel->text(), QStringLiteral("English"));
    EXPECT_FALSE(badgeDot->isHidden());

    // Non-clickable rows must ignore clicks.
    QSignalSpy clickSpy(&row, &SettingsItemRow::clicked);
    row.resize(320, 48);
    QTest::mouseClick(&row, Qt::LeftButton);
    EXPECT_EQ(clickSpy.count(), 0);

    // Clickable rows emit clicked() on both pointer click and keyboard activation.
    row.setClickable(true);
    QTest::mouseClick(&row, Qt::LeftButton);
    EXPECT_EQ(clickSpy.count(), 1);

    QTest::keyClick(&row, Qt::Key_Return);
    QTest::keyClick(&row, Qt::Key_Space);
    EXPECT_EQ(clickSpy.count(), 3);

    // Child control clicks do not emit row clicked() when event is accepted by the control.
    auto* rightSwitch = new SettingsSwitch(&row);
    row.setRightWidget(rightSwitch);
    row.show();
    QTest::mouseClick(rightSwitch, Qt::LeftButton);
    EXPECT_TRUE(rightSwitch->isChecked());
    EXPECT_EQ(clickSpy.count(), 3);
}

TEST(SettingsSectionWidgetsTest, GroupCardInsertsDividersBetweenRowsAndFormatsHeader) {
    SettingsGroupCard card;
    EXPECT_EQ(card.rowCount(), 0);

    auto* row1 = new SettingsItemRow();
    auto* row2 = new SettingsItemRow();
    auto* row3 = new SettingsItemRow();
    card.addRowWidget(row1);
    EXPECT_EQ(card.rowCount(), 1);
    EXPECT_EQ(card.findChildren<QFrame*>(QStringLiteral("settingsGroupDivider")).size(), 0);

    card.addRowWidget(row2);
    card.addRowWidget(row3);
    EXPECT_EQ(card.rowCount(), 3);
    EXPECT_EQ(card.findChildren<QFrame*>(QStringLiteral("settingsGroupDivider")).size(), 2);

    QPalette darkPal;
    darkPal.setColor(QPalette::Window, QColor(0x1E, 0x22, 0x28));
    card.setPalette(darkPal);
    EXPECT_FALSE(card.grab().isNull());

    auto* header = ui::views::settings::createSettingsSectionHeader(QStringLiteral("General"));
    ASSERT_NE(header, nullptr);
    EXPECT_EQ(header->text(), QStringLiteral("General"));
    EXPECT_GE(header->font().weight(), QFont::DemiBold);
    delete header;
}

} // namespace
