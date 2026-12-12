// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "ui/widgets/ByteMonitorWidget.h"
#include "ui/widgets/LogListModel.h"
#include "ui/common/ThemeUi.h"
#include "core/Config.h"
#include "core/common/SettingsKeys.h"
#include "mocks/UiTestDoubles.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QCheckBox>
#include <QComboBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <functional>

namespace {

void pumpUntil(const std::function<bool()>& condition, int timeoutMs = 1000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
}

QPushButton* findButtonByText(QWidget& parent, const QString& text) {
    for (auto* btn : parent.findChildren<QPushButton*>()) {
        if (btn->text() == text) {
            return btn;
        }
    }
    return nullptr;
}

TEST(LogListModelTest, IsQObjectAndTruncatesOnReplace) {
    ui::widgets::LogListModel model(3);
    EXPECT_NE(qobject_cast<ui::widgets::LogListModel*>(&model), nullptr);

    QList<ui::widgets::LogEntry> batch;
    for (int i = 0; i < 5; ++i) {
        ui::widgets::LogEntry entry;
        entry.text = QStringLiteral("line-%1").arg(i);
        entry.message = entry.text;
        batch.append(entry);
    }
    model.replaceEntries(batch);
    ASSERT_EQ(model.rowCount(), 3);
    EXPECT_EQ(model.lineAt(0), QStringLiteral("line-2"));
    EXPECT_EQ(model.lineAt(2), QStringLiteral("line-4"));
    EXPECT_EQ(model.entryAt(1).message, QStringLiteral("line-3"));
}

TEST(ByteMonitorWidgetTest, ClientTagExcludedFromHexFormattingAndByteStats) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>();
    ASSERT_NE(listView, nullptr);
    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);

    widget.appendMessageWithClient(true, QByteArray::fromHex("4142"), 7);
    pumpUntil([&]() { return model->rowCount() >= 1; });

    ASSERT_EQ(model->rowCount(), 1);
    const QString hexLine = model->lineAt(0);
    EXPECT_TRUE(hexLine.contains(QStringLiteral("[Client 7] 41 42")));
    EXPECT_FALSE(hexLine.contains(QStringLiteral("5B 43 6C")));

    const auto entry = model->entryAt(0);
    EXPECT_EQ(entry.rawBytes, QByteArray::fromHex("4142"));
    EXPECT_EQ(entry.clientLabel, QStringLiteral("[Client 7]"));

    bool foundExactTxStats = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("TX: 2 B (1)")) {
            foundExactTxStats = true;
        }
    }
    EXPECT_TRUE(foundExactTxStats);

    auto* modeCombo = widget.findChild<QComboBox*>(QStringLiteral("byteMonitorDisplayModeCombo"));
    ASSERT_NE(modeCombo, nullptr);
    const int asciiIdx = modeCombo->findText(QStringLiteral("ASCII"));
    const int hexIdx = modeCombo->findText(QStringLiteral("HEX"));
    ASSERT_GE(asciiIdx, 0);
    ASSERT_GE(hexIdx, 0);

    modeCombo->setCurrentIndex(asciiIdx);
    EXPECT_TRUE(model->lineAt(0).contains(QStringLiteral("[Client 7] AB")));

    modeCombo->setCurrentIndex(hexIdx);
    EXPECT_TRUE(model->lineAt(0).contains(QStringLiteral("[Client 7] 41 42")));
}

TEST(ByteMonitorWidgetTest, PauseFreezesModelAndCapsPendingFlood) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>();
    ASSERT_NE(listView, nullptr);
    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);

    widget.appendInfo(QStringLiteral("initial"));
    pumpUntil([&]() { return model->rowCount() == 1; });

    auto* pauseBtn = findButtonByText(widget, QStringLiteral("Pause"));
    ASSERT_NE(pauseBtn, nullptr);
    pauseBtn->click();

    constexpr int kFloodCount = 2500;
    for (int i = 0; i < kFloodCount; ++i) {
        widget.appendInfo(QStringLiteral("flood-%1").arg(i));
    }
    pumpUntil([]() { return false; }, 160);
    EXPECT_EQ(model->rowCount(), 1);

    pauseBtn->click();
    EXPECT_GE(model->rowCount(), 2);
    EXPECT_LE(model->rowCount(), config::Ui::kTrafficMonitorMaxBlockCount + 2);
    EXPECT_TRUE(model->lineAt(1).contains(QStringLiteral("dropped")));
}

TEST(ByteMonitorWidgetTest, DestructorStopsTimerWithoutFlushingPending) {
    tests::mocks::FakeSettingsService settings;
    auto widget = std::make_unique<ui::widgets::ByteMonitorWidget>(&settings);
    widget->appendTx(QByteArray::fromHex("010203"));
    widget.reset();
    QCoreApplication::processEvents();
    SUCCEED();
}

TEST(ByteMonitorWidgetTest, StatsUpdateEvenWhenTxOrRxHidden) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>();
    ASSERT_NE(listView, nullptr);
    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);

    // Select RX-only filter preset so TX is hidden in view
    auto* filterCombo = widget.findChild<QComboBox*>(QStringLiteral("byteMonitorFilterCombo"));
    ASSERT_NE(filterCombo, nullptr);
    const int rxIdx = filterCombo->findText(QStringLiteral("RX"));
    ASSERT_GE(rxIdx, 0);
    filterCombo->setCurrentIndex(rxIdx);

    // Send TX data while TX is hidden in view
    widget.appendTx(QByteArray::fromHex("01020304"));
    const auto hasTxStats = [&widget]() {
        for (auto* label : widget.findChildren<QLabel*>()) {
            if (label->text() == QStringLiteral("TX: 4 B (1)")) {
                return true;
            }
        }
        return false;
    };
    pumpUntil(hasTxStats, 500);

    // Log view should not show it
    EXPECT_EQ(model->rowCount(), 0);

    // But stats label must reflect 4 bytes
    EXPECT_TRUE(hasTxStats());
}

TEST(ByteMonitorWidgetTest, EmptyDataDoesNotEnqueueRow) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>();
    ASSERT_NE(listView, nullptr);
    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);

    widget.appendTx(QByteArray());
    widget.appendRx(QByteArray());
    pumpUntil([]() { return false; }, 150);

    EXPECT_EQ(model->rowCount(), 0);
}

TEST(ByteMonitorWidgetTest, LogCopiedSignalEmittedWithoutReadingClipboard) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>();
    ASSERT_NE(listView, nullptr);
    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);

    widget.appendInfo(QStringLiteral("test-log-entry"));
    pumpUntil([&]() { return model->rowCount() == 1; });

    listView->selectAll();

    QString copiedText;
    QObject::connect(&widget, &ui::widgets::ByteMonitorWidget::logCopied,
                     [&copiedText](const QString& text) {
                         copiedText = text;
                     });

    // Trigger copy slot
    QMetaObject::invokeMethod(&widget, "onCopyClicked");

    EXPECT_FALSE(copiedText.isEmpty());
    EXPECT_TRUE(copiedText.contains(QStringLiteral("test-log-entry")));
}

TEST(ByteMonitorWidgetTest, PaletteChangeUpdatesThemeUiEntryAndStatsColors) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>();
    ASSERT_NE(listView, nullptr);
    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);

    widget.appendTx(QByteArray::fromHex("AA"));
    pumpUntil([&]() { return model->rowCount() == 1; });

    QPalette darkPal = widget.palette();
    darkPal.setColor(QPalette::Window, QColor(0x1E, 0x1E, 0x1E));
    widget.setPalette(darkPal);
    QCoreApplication::processEvents();

    const QColor expectedDarkInfo = ui::common::theme_ui::infoTextColor(widget.palette());
    EXPECT_EQ(model->entryAt(0).color, expectedDarkInfo);
    bool foundDarkStatsStyle = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->styleSheet().contains(expectedDarkInfo.name(QColor::HexRgb))) {
            foundDarkStatsStyle = true;
            break;
        }
    }
    EXPECT_TRUE(foundDarkStatsStyle);
}

TEST(LogListModelTest, FilteredEvictionMaintainsAccurateVisibleIndices) {
    ui::widgets::LogListModel model(4);
    model.setFilter(true, false, true, QStringLiteral("keep"));

    QList<ui::widgets::LogEntry> batch;
    auto makeEntry = [](ui::widgets::LogEntry::Kind kind, const QString& text) {
        ui::widgets::LogEntry e;
        e.kind = kind;
        e.text = text;
        return e;
    };
    batch << makeEntry(ui::widgets::LogEntry::Kind::Tx, QStringLiteral("keep-1"))
          << makeEntry(ui::widgets::LogEntry::Kind::Rx, QStringLiteral("keep-rx"))
          << makeEntry(ui::widgets::LogEntry::Kind::Tx, QStringLiteral("drop-2"))
          << makeEntry(ui::widgets::LogEntry::Kind::Tx, QStringLiteral("keep-3"));
    model.appendEntries(batch);
    ASSERT_EQ(model.rowCount(), 2);
    EXPECT_EQ(model.lineAt(0), QStringLiteral("keep-1"));
    EXPECT_EQ(model.lineAt(1), QStringLiteral("keep-3"));

    // Append 2 more items -> evicts first 2 entries ("keep-1" and "keep-rx")
    QList<ui::widgets::LogEntry> more;
    more << makeEntry(ui::widgets::LogEntry::Kind::Info, QStringLiteral("keep-4"))
         << makeEntry(ui::widgets::LogEntry::Kind::Tx, QStringLiteral("other-5"));
    model.appendEntries(more);
    ASSERT_EQ(model.rowCount(), 2);
    EXPECT_EQ(model.lineAt(0), QStringLiteral("keep-3"));
    EXPECT_EQ(model.lineAt(1), QStringLiteral("keep-4"));
}

TEST(ByteMonitorWidgetTest, SpaceShortcutDoesNotHijackFilterEdit) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    widget.show();
    QCoreApplication::processEvents();

    auto* filterEdit = widget.findChild<QLineEdit*>(QStringLiteral("byteMonitorFilterEdit"));
    auto* pauseBtn = widget.findChild<QPushButton*>(QStringLiteral("byteMonitorPauseBtn"));
    auto* listView = widget.findChild<QListView*>(QStringLiteral("byteMonitorLogView"));
    ASSERT_NE(filterEdit, nullptr);
    ASSERT_NE(pauseBtn, nullptr);
    ASSERT_NE(listView, nullptr);

    filterEdit->setFocus();
    QCoreApplication::processEvents();
    QKeyEvent spacePress(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QApplication::sendEvent(filterEdit, &spacePress);
    EXPECT_FALSE(pauseBtn->isChecked());

    listView->setFocus();
    QCoreApplication::processEvents();
    QKeyEvent listSpace(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QApplication::sendEvent(listView, &listSpace);
    EXPECT_TRUE(pauseBtn->isChecked());
}

TEST(ByteMonitorWidgetTest, FilterComboWarnErrAndAutoScrollButtonThemeToggle) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::ByteMonitorWidget widget(&settings);
    auto* listView = widget.findChild<QListView*>(QStringLiteral("byteMonitorLogView"));
    auto* filterCombo = widget.findChild<QComboBox*>(QStringLiteral("byteMonitorFilterCombo"));
    auto* autoScrollBtn = widget.findChild<QPushButton*>(QStringLiteral("byteMonitorAutoScrollBtn"));
    auto* pauseBtn = widget.findChild<QPushButton*>(QStringLiteral("byteMonitorPauseBtn"));
    auto* pausedBadge = widget.findChild<QLabel*>(QStringLiteral("byteMonitorPausedBadge"));
    ASSERT_NE(listView, nullptr);
    ASSERT_NE(filterCombo, nullptr);
    ASSERT_NE(autoScrollBtn, nullptr);
    ASSERT_NE(pauseBtn, nullptr);
    ASSERT_NE(pausedBadge, nullptr);

    auto* model = qobject_cast<ui::widgets::LogListModel*>(listView->model());
    ASSERT_NE(model, nullptr);
    EXPECT_TRUE(autoScrollBtn->isCheckable());
    EXPECT_TRUE(autoScrollBtn->isChecked());
    EXPECT_FALSE(pausedBadge->isVisible());

    widget.appendInfo(QStringLiteral("info-msg"));
    widget.appendWarn(QStringLiteral("warn-msg"));
    widget.appendError(QStringLiteral("err-msg"));
    pumpUntil([&]() { return model->rowCount() == 3; });

    const int warnErrIdx = filterCombo->findText(QStringLiteral("Warn & Err"));
    ASSERT_GE(warnErrIdx, 0);
    filterCombo->setCurrentIndex(warnErrIdx);
    EXPECT_EQ(model->rowCount(), 2);
    EXPECT_TRUE(model->lineAt(0).contains(QStringLiteral("warn-msg")));
    EXPECT_TRUE(model->lineAt(1).contains(QStringLiteral("err-msg")));

    pauseBtn->click();
    EXPECT_FALSE(pausedBadge->isHidden());
    const QString expectedWarnHex = ui::common::theme_ui::warningTextColor(widget.palette()).name(QColor::HexRgb);
    EXPECT_TRUE(pauseBtn->styleSheet().contains(expectedWarnHex));
}

TEST(ByteMonitorWidgetTest, LegacyShowTxRxSysFlagsMigrateToFilterPresetWhenPresetMissing) {
    tests::mocks::FakeSettingsService settings;
    using namespace core::common::settings_keys;
    const QString group = QString::fromLatin1(groups::kNetworkServerTraffic);
    settings.setValue(makeKey(group, QLatin1StringView(suffixes::kLegacyShowTx)), true);
    settings.setValue(makeKey(group, QLatin1StringView(suffixes::kLegacyShowRx)), false);
    settings.setValue(makeKey(group, QLatin1StringView(suffixes::kLegacyShowSys)), false);

    ui::widgets::ByteMonitorWidget widget(&settings);
    widget.setSettingsGroup(group);

    auto* filterCombo = widget.findChild<QComboBox*>(QStringLiteral("byteMonitorFilterCombo"));
    ASSERT_NE(filterCombo, nullptr);
    EXPECT_EQ(filterCombo->currentData().toInt(), 1); // TX only derived from legacy flags
}

} // namespace
