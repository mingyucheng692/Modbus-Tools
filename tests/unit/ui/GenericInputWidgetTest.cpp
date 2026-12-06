// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "Config.h"
#include "common/ThemeUi.h"
#include "mocks/UiTestDoubles.h"
#include "widgets/GenericInputWidget.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTextEdit>
#include <QToolButton>
#include <QTranslator>

namespace ui::widgets {

TEST(GenericInputWidgetTest, UnsetIntervalFallsBackToDefaultConfigAndGroupSwitchClearsHistory) {
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("groupA/sendHistory"),
                      QStringList{QStringLiteral("AA BB"), QStringLiteral("CC DD")});

    GenericInputWidget widget(&settings);
    widget.setSettingsGroup(QStringLiteral("groupA"));

    auto* intervalSpin = widget.findChild<QSpinBox*>(QStringLiteral("genericInputIntervalSpin"));
    ASSERT_NE(intervalSpin, nullptr);
    EXPECT_EQ(intervalSpin->value(), ::config::GenericIo::kDefaultInputIntervalMs);

    auto* historyBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputHistoryBtn"));
    ASSERT_NE(historyBtn, nullptr);
    ASSERT_NE(historyBtn->menu(), nullptr);
    EXPECT_TRUE(historyBtn->isEnabled());
    EXPECT_EQ(historyBtn->menu()->actions().count(), 2);

    // Switching to another group with no saved history must clear prior items.
    widget.setSettingsGroup(QStringLiteral("groupB"));
    EXPECT_EQ(historyBtn->menu()->actions().count(), 0);
    EXPECT_FALSE(historyBtn->isEnabled());
}

TEST(GenericInputWidgetTest, ModeSwitchIsLosslessAndFormatButtonNormalizesValidHex) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);

    auto* inputEdit = widget.findChild<QTextEdit*>(QStringLiteral("genericInputEdit"));
    auto* hexBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputHexBtn"));
    auto* asciiBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAsciiBtn"));
    auto* formatBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputFormatBtn"));
    ASSERT_NE(inputEdit, nullptr);
    ASSERT_NE(hexBtn, nullptr);
    ASSERT_NE(asciiBtn, nullptr);
    ASSERT_NE(formatBtn, nullptr);

    // Switching HEX <-> ASCII must not overwrite user text even when invalid HEX is present.
    hexBtn->setChecked(true);
    inputEdit->setPlainText(QStringLiteral("12 Z"));
    asciiBtn->click();
    EXPECT_TRUE(asciiBtn->isChecked());
    EXPECT_EQ(inputEdit->toPlainText(), QStringLiteral("12 Z"));

    hexBtn->click();
    EXPECT_TRUE(hexBtn->isChecked());
    EXPECT_EQ(inputEdit->toPlainText(), QStringLiteral("12 Z"));

    // Format button normalizes valid lowercase/compact hex into uppercase spaced pairs.
    inputEdit->setPlainText(QStringLiteral("0a1b2c"));
    formatBtn->click();
    EXPECT_EQ(inputEdit->toPlainText(), QStringLiteral("0A 1B 2C"));
}

TEST(GenericInputWidgetTest, RetranslateUiUpdatesComboItemsAndTooltips) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);

    auto* lineEndingCombo = widget.findChild<QComboBox*>(QStringLiteral("genericInputLineEndingCombo"));
    auto* encodingCombo = widget.findChild<QComboBox*>(QStringLiteral("genericInputEncodingCombo"));
    ASSERT_NE(lineEndingCombo, nullptr);
    ASSERT_NE(encodingCombo, nullptr);
    EXPECT_FALSE(lineEndingCombo->toolTip().isEmpty());
    EXPECT_FALSE(encodingCombo->toolTip().isEmpty());
    EXPECT_EQ(lineEndingCombo->itemText(0), QStringLiteral("No LF"));

    QTranslator translator;
    const QDir appDir(QCoreApplication::applicationDirPath());
    const bool loaded = translator.load(QStringLiteral(":/i18n/Modbus-Tools_zh_CN.qm")) ||
                        translator.load(appDir.filePath(QStringLiteral("../../translations/Modbus-Tools_zh_CN.qm")));
    ASSERT_TRUE(loaded);
    QApplication::installTranslator(&translator);
    QEvent langEvent(QEvent::LanguageChange);
    QApplication::sendEvent(&widget, &langEvent);

    EXPECT_NE(lineEndingCombo->itemText(0), QStringLiteral("No LF"));
    EXPECT_FALSE(lineEndingCombo->toolTip().isEmpty());
    EXPECT_FALSE(encodingCombo->toolTip().isEmpty());
    QApplication::removeTranslator(&translator);
}

TEST(GenericInputWidgetTest, InvalidHexBlocksSendAndEmitsValidationFailed) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);

    auto* inputEdit = widget.findChild<QTextEdit*>(QStringLiteral("genericInputEdit"));
    auto* sendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputSendBtn"));
    ASSERT_NE(inputEdit, nullptr);
    ASSERT_NE(sendBtn, nullptr);
    inputEdit->setPlainText(QStringLiteral("01 02 3")); // odd length

    QString errorReceived;
    QObject::connect(&widget, &GenericInputWidget::validationFailed,
                     [&errorReceived](const QString& reason) {
                         errorReceived = reason;
                     });

    bool sendRequestedCalled = false;
    QObject::connect(&widget, &GenericInputWidget::sendRequested,
                     [&sendRequestedCalled](const QByteArray&) {
                         sendRequestedCalled = true;
                     });

    sendBtn->click();
    EXPECT_FALSE(sendRequestedCalled);
    EXPECT_FALSE(errorReceived.isEmpty());
}

TEST(GenericInputWidgetTest, PokaYokeDisablesSendControlsWhileKeepingEditorEditable) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);

    auto* inputEdit = widget.findChild<QTextEdit*>(QStringLiteral("genericInputEdit"));
    auto* sendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputSendBtn"));
    auto* autoSendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAutoSendBtn"));
    ASSERT_NE(inputEdit, nullptr);
    ASSERT_NE(sendBtn, nullptr);
    ASSERT_NE(autoSendBtn, nullptr);

    widget.setSendControlsEnabled(false, QStringLiteral("Channel not connected"));
    EXPECT_FALSE(sendBtn->isEnabled());
    EXPECT_FALSE(autoSendBtn->isEnabled());
    EXPECT_FALSE(inputEdit->isReadOnly());

    autoSendBtn->setChecked(true);
    EXPECT_FALSE(sendBtn->isEnabled());
}

TEST(GenericInputWidgetTest, LoadSettingsNeverRestoresAutoSendChecked) {
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("testGroup/autoSend"), true);

    GenericInputWidget widget(&settings);
    widget.setSettingsGroup(QStringLiteral("testGroup"));

    auto* autoSendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAutoSendBtn"));
    ASSERT_NE(autoSendBtn, nullptr);
    EXPECT_FALSE(autoSendBtn->isChecked());
}

TEST(GenericInputWidgetTest, InvalidInputErrorBorderAdaptsToPaletteChange) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);

    auto* inputEdit = widget.findChild<QTextEdit*>(QStringLiteral("genericInputEdit"));
    auto* sendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputSendBtn"));
    ASSERT_NE(inputEdit, nullptr);
    ASSERT_NE(sendBtn, nullptr);
    inputEdit->setPlainText(QStringLiteral("ZZ"));
    sendBtn->click();

    QPalette darkPal = widget.palette();
    darkPal.setColor(QPalette::Window, QColor(0x1E, 0x1E, 0x1E));
    widget.setPalette(darkPal);
    QCoreApplication::processEvents();

    const QString expectedDarkErr = ui::common::theme_ui::errorTextColor(widget.palette()).name(QColor::HexRgb);
    EXPECT_TRUE(inputEdit->styleSheet().contains(expectedDarkErr));
}

TEST(GenericInputWidgetTest, HexModeHidesLineEndingAndNeverAppendsCrLf) {
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("hexCrLf/format"), QStringLiteral("ascii"));
    settings.setValue(QStringLiteral("hexCrLf/lineEnding"), 3); // CRLF

    GenericInputWidget widget(&settings);
    widget.setSettingsGroup(QStringLiteral("hexCrLf"));

    auto* inputEdit = widget.findChild<QTextEdit*>(QStringLiteral("genericInputEdit"));
    auto* hexBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputHexBtn"));
    auto* asciiBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAsciiBtn"));
    auto* formatBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputFormatBtn"));
    auto* lineEndingCombo = widget.findChild<QComboBox*>(QStringLiteral("genericInputLineEndingCombo"));
    auto* encodingCombo = widget.findChild<QComboBox*>(QStringLiteral("genericInputEncodingCombo"));
    ASSERT_NE(inputEdit, nullptr);
    ASSERT_NE(hexBtn, nullptr);
    ASSERT_NE(asciiBtn, nullptr);
    ASSERT_NE(formatBtn, nullptr);
    ASSERT_NE(lineEndingCombo, nullptr);
    ASSERT_NE(encodingCombo, nullptr);

    EXPECT_TRUE(asciiBtn->isChecked());
    EXPECT_TRUE(lineEndingCombo->isEnabled());
    EXPECT_FALSE(lineEndingCombo->isHidden());
    EXPECT_FALSE(encodingCombo->isHidden());
    EXPECT_TRUE(formatBtn->isHidden());

    // ASCII mode appends CRLF.
    inputEdit->setPlainText(QStringLiteral("AB"));
    QByteArray asciiOut;
    ASSERT_TRUE(widget.tryBuildPayload(&asciiOut));
    EXPECT_EQ(asciiOut, QByteArrayLiteral("AB\r\n"));

    // Switching to HEX mode hides/disables line ending & encoding, shows Format, and never appends CRLF.
    hexBtn->click();
    EXPECT_TRUE(hexBtn->isChecked());
    EXPECT_FALSE(lineEndingCombo->isEnabled());
    EXPECT_TRUE(lineEndingCombo->isHidden());
    EXPECT_TRUE(encodingCombo->isHidden());
    EXPECT_FALSE(formatBtn->isHidden());

    inputEdit->setPlainText(QStringLiteral("41 42"));
    QByteArray hexOut;
    ASSERT_TRUE(widget.tryBuildPayload(&hexOut));
    EXPECT_EQ(hexOut, QByteArray::fromHex("4142"));

    widget.setSendControlsEnabled(true);
    QSignalSpy sendSpy(&widget, &GenericInputWidget::sendRequested);
    QMetaObject::invokeMethod(&widget, "onSendClicked");
    ASSERT_EQ(sendSpy.count(), 1);
    EXPECT_EQ(sendSpy.at(0).at(0).toByteArray(), QByteArray::fromHex("4142"));
}

TEST(GenericInputWidgetTest, AutoSendDualStateButtonAndEscShortcut) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);

    auto* sendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputSendBtn"));
    auto* autoSendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAutoSendBtn"));
    auto* stopShortcut = widget.findChild<QShortcut*>();
    ASSERT_NE(sendBtn, nullptr);
    ASSERT_NE(autoSendBtn, nullptr);
    ASSERT_NE(stopShortcut, nullptr);

    EXPECT_EQ(sendBtn->text(), QStringLiteral("Send"));
    EXPECT_FALSE(stopShortcut->isEnabled());

    autoSendBtn->setChecked(true);
    EXPECT_TRUE(sendBtn->text().contains(QStringLiteral("Stop")));
    EXPECT_TRUE(stopShortcut->isEnabled());

    // Clicking dual-state Stop button stops auto-send and restores Send state.
    sendBtn->click();
    EXPECT_FALSE(autoSendBtn->isChecked());
    EXPECT_EQ(sendBtn->text(), QStringLiteral("Send"));
    EXPECT_FALSE(stopShortcut->isEnabled());
}

TEST(GenericInputWidgetTest, ToggleButtonsKeepConsistentGeometryAndCombosStayReadable) {
    tests::mocks::FakeSettingsService settings;
    GenericInputWidget widget(&settings);
    widget.resize(760, 140);
    widget.show();
    QCoreApplication::processEvents();

    auto* hexBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputHexBtn"));
    auto* asciiBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAsciiBtn"));
    auto* lineEndingCombo = widget.findChild<QComboBox*>(QStringLiteral("genericInputLineEndingCombo"));
    auto* encodingCombo = widget.findChild<QComboBox*>(QStringLiteral("genericInputEncodingCombo"));
    ASSERT_NE(hexBtn, nullptr);
    ASSERT_NE(asciiBtn, nullptr);
    ASSERT_NE(lineEndingCombo, nullptr);
    ASSERT_NE(encodingCombo, nullptr);

    const QSize initialHexSize = hexBtn->size();
    const QSize initialAsciiSize = asciiBtn->size();
    EXPECT_EQ(initialHexSize, initialAsciiSize);

    asciiBtn->click();
    QCoreApplication::processEvents();
    EXPECT_EQ(hexBtn->size(), initialHexSize);
    EXPECT_EQ(asciiBtn->size(), initialAsciiSize);
    EXPECT_GE(lineEndingCombo->width(), 86);
    EXPECT_GE(encodingCombo->width(), 82);

    auto* sendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputSendBtn"));
    auto* autoSendBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputAutoSendBtn"));
    auto* historyBtn = widget.findChild<QPushButton*>(QStringLiteral("genericInputHistoryBtn"));
    ASSERT_NE(sendBtn, nullptr);
    ASSERT_NE(autoSendBtn, nullptr);
    ASSERT_NE(historyBtn, nullptr);
    EXPECT_LE(std::abs(sendBtn->mapTo(&widget, QPoint(0, 0)).y()
                       - hexBtn->mapTo(&widget, QPoint(0, 0)).y()), 4);

    // Narrow ASCII width (< 720px): control bar wraps cleanly to 2 rows without combo clipping
    widget.resize(652, 140);
    QCoreApplication::processEvents();
    EXPECT_GT(sendBtn->mapTo(&widget, QPoint(0, 0)).y(),
              hexBtn->mapTo(&widget, QPoint(0, 0)).y());
    EXPECT_GE(lineEndingCombo->width(), 86);
    EXPECT_GE(encodingCombo->width(), 82);
    const std::vector<QWidget*> leftWidgets = {
        hexBtn, asciiBtn, lineEndingCombo, encodingCombo, autoSendBtn, historyBtn
    };
    for (size_t i = 0; i + 1 < leftWidgets.size(); ++i) {
        const QRect r1(leftWidgets[i]->mapTo(&widget, QPoint(0, 0)), leftWidgets[i]->size());
        const QRect r2(leftWidgets[i + 1]->mapTo(&widget, QPoint(0, 0)), leftWidgets[i + 1]->size());
        EXPECT_FALSE(r1.intersects(r2));
    }
}

} // namespace ui::widgets
