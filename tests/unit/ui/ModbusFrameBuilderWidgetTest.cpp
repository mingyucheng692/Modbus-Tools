// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "common/FlowLayout.h"
#include "views/converter/ModbusFrameBuilderWidget.h"
#include "views/tools/UtilitiesView.h"
#include "views/analyzer/FrameAnalyzerView.h"
#include "application/analyzer/FrameAnalyzerPresenter.h"
#include "infra/config/ISettingsService.h"
#include "mocks/UiTestDoubles.h"
#include "modbus/base/ModbusAduBuilder.h"

#include <QAbstractItemDelegate>
#include <QListWidget>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QTranslator>
#include <QTreeWidget>
#include <memory>
#include <tuple>

namespace {
using Builder = ui::views::converter::ModbusFrameBuilderWidget;
using Utilities = ui::views::tools::UtilitiesView;
using Analyzer = ui::views::analyzer::FrameAnalyzerView;
using Presenter = ui::application::analyzer::FrameAnalyzerPresenter;

// Wait for the actual scheduled signal, not a sleep or an arbitrary event pump.
void settle(Builder& widget) {
    auto* timer = widget.findChild<QTimer*>();
    ASSERT_NE(timer, nullptr);
    if (timer->isActive()) {
        QSignalSpy updated(timer, &QTimer::timeout);
        ASSERT_TRUE(updated.wait(2000));
        EXPECT_EQ(updated.count(), 1);
    }
}

QComboBox* combo(Builder& widget, const char* name) {
    return widget.findChild<QComboBox*>(QString::fromLatin1(name));
}
QLineEdit* edit(Builder& widget, const char* name) {
    return widget.findChild<QLineEdit*>(QString::fromLatin1(name));
}
QPushButton* button(Builder& widget, const char* name) {
    return widget.findChild<QPushButton*>(QString::fromLatin1(name));
}
void configure(Builder& widget, int functionIndex, int format, const QString& data, int quantity = 2) {
    combo(widget, "builderFunction")->setCurrentIndex(functionIndex);
    combo(widget, "builderDataFormat")->setCurrentIndex(format);
    widget.findChild<QSpinBox*>(QStringLiteral("builderQuantity"))->setValue(quantity);
    edit(widget, "builderWriteData")->setText(data);
    settle(widget);
}
QByteArray rtuBytes(Builder& widget) {
    return QByteArray::fromHex(edit(widget, "builderOutput")->text().toLatin1());
}
void expectRejected(Builder& widget) {
    EXPECT_TRUE(edit(widget, "builderOutput")->text().isEmpty());
    EXPECT_FALSE(widget.findChild<QLabel*>(QStringLiteral("builderError"))->isHidden());
    EXPECT_EQ(widget.findChild<QTableWidget*>()->rowCount(), 0);
    for (const char* name : {"builderInspect", "builderCopySpaced", "builderCopyCompact", "builderCopyCArray"}) {
        EXPECT_FALSE(button(widget, name)->isEnabled());
    }
}

class FrameBuilderTest : public ::testing::Test {
protected:
    tests::mocks::FakeSettingsService settings;
    std::unique_ptr<Builder> widget;
    void SetUp() override { widget = std::make_unique<Builder>(&settings); }
};

TEST_F(FrameBuilderTest, DefaultRead_HasReferenceCrc) {
    EXPECT_EQ(edit(*widget, "builderOutput")->text(), QStringLiteral("01 03 00 00 00 02 C4 0B"));
    EXPECT_EQ(widget->findChild<QTableWidget*>()->rowCount(), 5);
}

TEST_F(FrameBuilderTest, NoSettingsService_UsesSameDefaultFunction) {
    Builder standalone(nullptr);
    EXPECT_EQ(edit(standalone, "builderOutput")->text(), QStringLiteral("01 03 00 00 00 02 C4 0B"));
}

class InvalidCoilTest : public FrameBuilderTest, public ::testing::WithParamInterface<const char*> {};
TEST_P(InvalidCoilTest, InvalidInput_DisablesAllActions) {
    configure(*widget, 4, 0, QString::fromLatin1(GetParam()));
    expectRejected(*widget);
}
INSTANTIATE_TEST_SUITE_P(DefensiveInput, InvalidCoilTest,
    ::testing::Values("", "garbage", "2", "-1", "0x", "FF00junk", "FFFF", "00 01"));

class ValidCoilTest : public FrameBuilderTest,
                      public ::testing::WithParamInterface<std::tuple<int, const char*, bool>> {};
TEST_P(ValidCoilTest, ExplicitValue_ProducesCanonicalPayload) {
    const auto [format, input, on] = GetParam();
    configure(*widget, 4, format, QString::fromLatin1(input));
    EXPECT_EQ(rtuBytes(*widget).mid(4, 2), QByteArray::fromHex(on ? "FF00" : "0000"));
}
INSTANTIATE_TEST_SUITE_P(Formats, ValidCoilTest, ::testing::Values(
    std::make_tuple(0, "ON", true), std::make_tuple(0, "OFF", false),
    std::make_tuple(0, "1", true), std::make_tuple(0, "0", false),
    std::make_tuple(0, "0xFF00", true), std::make_tuple(0, "0000", false),
    std::make_tuple(1, "65280", true), std::make_tuple(2, "1111111100000000", true)));

class RegisterFormatTest : public FrameBuilderTest,
                           public ::testing::WithParamInterface<std::tuple<int, const char*>> {};
TEST_P(RegisterFormatTest, MultipleRegisters_AgreeAcrossFormats) {
    const auto [format, input] = GetParam();
    configure(*widget, 7, format, QString::fromLatin1(input));
    EXPECT_EQ(rtuBytes(*widget).mid(6, 5), QByteArray::fromHex("0412345678"));
}
INSTANTIATE_TEST_SUITE_P(Formats, RegisterFormatTest, ::testing::Values(
    std::make_tuple(0, "12 34 56 78"), std::make_tuple(0, "0x1234 0x5678"),
    std::make_tuple(1, "4660, 22136"), std::make_tuple(2, "0001001000110100 0101011001111000")));

TEST_F(FrameBuilderTest, SingleRegisterBinary_IsMsbFirstNotCoilOrder) {
    configure(*widget, 5, 2, QStringLiteral("1000000000000001"));
    EXPECT_EQ(rtuBytes(*widget).mid(4, 2), QByteArray::fromHex("8001"));
    configure(*widget, 5, 2, QStringLiteral("10"));
    EXPECT_EQ(rtuBytes(*widget).mid(4, 2), QByteArray::fromHex("0002"));
}

class InvalidRegisterTest : public FrameBuilderTest,
                            public ::testing::WithParamInterface<std::tuple<int, const char*>> {};
TEST_P(InvalidRegisterTest, InvalidData_IsNotSilentlySanitized) {
    const auto [format, input] = GetParam();
    configure(*widget, 5, format, QString::fromLatin1(input));
    expectRejected(*widget);
}
INSTANTIATE_TEST_SUITE_P(DefensiveInput, InvalidRegisterTest, ::testing::Values(
    std::make_tuple(0, "12GG34"), std::make_tuple(0, "0x"), std::make_tuple(0, "123456"),
    std::make_tuple(1, "65536"), std::make_tuple(1, "-1"), std::make_tuple(1, "0x10"),
    std::make_tuple(2, "102"), std::make_tuple(2, "11111111111111111")));

TEST_F(FrameBuilderTest, MultipleRegistersBinary_RejectsCountMismatch) {
    configure(*widget, 7, 2, QStringLiteral("0000000000000001"), 2);
    expectRejected(*widget);
}

TEST_F(FrameBuilderTest, MultipleCoils_FormatsUseLsbFirstAndZeroPadding) {
    for (int format : {1, 2}) {
        configure(*widget, 6, format, QStringLiteral("1 0 1 1"), 4);
        EXPECT_EQ(rtuBytes(*widget).mid(6, 2), QByteArray::fromHex("010D"));
    }
    configure(*widget, 6, 0, QStringLiteral("FD"), 4);
    EXPECT_EQ(rtuBytes(*widget).mid(6, 2), QByteArray::fromHex("010D"));
}

TEST_F(FrameBuilderTest, MultipleCoils_InvalidDecimalAndBinaryAreRejected) {
    configure(*widget, 6, 1, QStringLiteral("1 2 0 1"), 4);
    expectRejected(*widget);
    configure(*widget, 6, 2, QStringLiteral("1x011"), 4);
    expectRejected(*widget);
    configure(*widget, 6, 1, QStringLiteral("1011"), 4);
    expectRejected(*widget);
}

TEST_F(FrameBuilderTest, AddressRangeOverflow_IsRejected) {
    edit(*widget, "builderAddress")->setText(QStringLiteral("65535"));
    settle(*widget);
    expectRejected(*widget);
    widget->findChild<QSpinBox*>()->setValue(1);
    settle(*widget);
    EXPECT_FALSE(edit(*widget, "builderOutput")->text().isEmpty());
}

TEST_F(FrameBuilderTest, OneBasedAddress_MapsToWireOffset) {
    // Switching from default 0-based "0x0000" converts in-place to "0x0001" (PDU 0) without error.
    QSignalSpy baseSpy(widget.get(), &Builder::addressBaseChanged);
    combo(*widget, "builderAddressBase")->setCurrentIndex(1);
    EXPECT_EQ(edit(*widget, "builderAddress")->text(), QStringLiteral("0x0001"));
    ASSERT_EQ(baseSpy.count(), 1);
    EXPECT_EQ(baseSpy.at(0).at(0).value<::modbus::address::AddressBase>(),
              ::modbus::address::AddressBase::PlcAddress1Based);
    settle(*widget);
    EXPECT_EQ(rtuBytes(*widget).mid(2, 2), QByteArray::fromHex("0000"));

    // External updateAddressBase converts back without re-emitting addressBaseChanged.
    widget->updateAddressBase(::modbus::address::AddressBase::Offset0Based);
    EXPECT_EQ(baseSpy.count(), 1);
    EXPECT_EQ(combo(*widget, "builderAddressBase")->currentIndex(), 0);
    EXPECT_EQ(edit(*widget, "builderAddress")->text(), QStringLiteral("0x0000"));

    combo(*widget, "builderAddressBase")->setCurrentIndex(1);
    edit(*widget, "builderAddress")->setText(QStringLiteral("1"));
    settle(*widget);
    EXPECT_EQ(rtuBytes(*widget).mid(2, 2), QByteArray::fromHex("0000"));
    edit(*widget, "builderAddress")->setText(QStringLiteral("0"));
    settle(*widget);
    expectRejected(*widget);
}

TEST_F(FrameBuilderTest, GlobalAddressBase_CrossSessionFallbackConvertsDefaultAddress) {
    tests::mocks::FakeSettingsService globalSettings;
    globalSettings.setValue(QStringLiteral("modbus/addressBase"), 1);
    globalSettings.setValue(QStringLiteral("tools/builder/startAddress"), QStringLiteral("0x0000"));
    Builder synced(&globalSettings);
    EXPECT_EQ(combo(synced, "builderAddressBase")->currentIndex(), 1);
    EXPECT_EQ(edit(synced, "builderAddress")->text(), QStringLiteral("0x0001"));
    EXPECT_EQ(rtuBytes(synced).mid(2, 2), QByteArray::fromHex("0000"));
}

TEST_F(FrameBuilderTest, SlaveIdBoundary_IsProtocolSpecific) {
    for (const auto& value : {QStringLiteral("0"), QStringLiteral("248"), QStringLiteral("oops")}) {
        edit(*widget, "builderSlaveId")->setText(value);
        settle(*widget);
        expectRejected(*widget);
    }
    combo(*widget, "builderProtocol")->setCurrentIndex(1);
    edit(*widget, "builderSlaveId")->setText(QStringLiteral("255"));
    settle(*widget);
    EXPECT_FALSE(edit(*widget, "builderOutput")->text().isEmpty());
}

TEST_F(FrameBuilderTest, PendingRebuild_NeverCopiesStaleData) {
    auto* timer = widget->findChild<QTimer*>();
    QSignalSpy updated(timer, &QTimer::timeout);
    edit(*widget, "builderAddress")->setText(QStringLiteral("1"));
    edit(*widget, "builderAddress")->setText(QStringLiteral("2"));
    EXPECT_TRUE(edit(*widget, "builderOutput")->text().isEmpty());
    EXPECT_FALSE(button(*widget, "builderInspect")->isEnabled());
    ASSERT_TRUE(updated.wait(2000));
    EXPECT_EQ(updated.count(), 1);
    EXPECT_EQ(rtuBytes(*widget).mid(2, 2), QByteArray::fromHex("0002"));
}

TEST_F(FrameBuilderTest, CopyFormats_ContainExactFrame) {
    QSignalSpy spy(widget.get(), &Builder::frameCopied);

    button(*widget, "builderCopySpaced")->click();
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), QStringLiteral("01 03 00 00 00 02 C4 0B"));

    button(*widget, "builderCopyCompact")->click();
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), QStringLiteral("010300000002C40B"));

    button(*widget, "builderCopyCArray")->click();
    const QString expectedCArray = QStringLiteral("const uint8_t frame[8] = { 0x01, 0x03, 0x00, 0x00, 0x00, 0x02, 0xC4, 0x0B };");
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), expectedCArray);

    combo(*widget, "builderProtocol")->setCurrentIndex(2);
    settle(*widget);

    button(*widget, "builderCopySpaced")->click();
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(QByteArray::fromHex(spy.takeFirst().at(0).toString().toLatin1()), QByteArray(":010300000002FA\r\n"));

    button(*widget, "builderCopyCompact")->click();
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), QStringLiteral(":010300000002FA"));

    button(*widget, "builderCopyCArray")->click();
    const QString expectedAsciiCArray = QStringLiteral("const char frame[] = \":010300000002FA\\r\\n\";");
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), expectedAsciiCArray);
}

TEST(FrameBuilderPersistence, RecreatedService_RestoresAllFieldsFromDisk) {
    tests::mocks::FakeSettingsService settings;
    QString expected;
    {
        Builder widget(&settings);
        combo(widget, "builderProtocol")->setCurrentIndex(2);
        edit(widget, "builderSlaveId")->setText(QStringLiteral("17"));
        combo(widget, "builderAddressBase")->setCurrentIndex(1);
        edit(widget, "builderAddress")->setText(QStringLiteral("108"));
        configure(widget, 7, 1, QStringLiteral("4660 22136"), 2);
        expected = edit(widget, "builderOutput")->text();
        settings.sync();
    }
    Builder restored(&settings);
    EXPECT_EQ(combo(restored, "builderProtocol")->currentIndex(), 2);
    EXPECT_EQ(combo(restored, "builderFunction")->currentIndex(), 7);
    EXPECT_EQ(combo(restored, "builderDataFormat")->currentIndex(), 1);
    EXPECT_EQ(combo(restored, "builderAddressBase")->currentIndex(), 1);
    EXPECT_EQ(edit(restored, "builderSlaveId")->text(), QStringLiteral("17"));
    EXPECT_EQ(edit(restored, "builderAddress")->text(), QStringLiteral("108"));
    EXPECT_EQ(edit(restored, "builderWriteData")->text(), QStringLiteral("4660 22136"));
    EXPECT_EQ(restored.findChild<QSpinBox*>()->value(), 2);
    EXPECT_EQ(edit(restored, "builderOutput")->text(), expected);
}

class BuilderAnalyzerRoundTrip : public ::testing::TestWithParam<std::tuple<int, int>> {};
TEST_P(BuilderAnalyzerRoundTrip, UtilitiesSignal_ParsesAllProtocolsAndFunctions) {
    const auto [protocol, function] = GetParam();
    tests::mocks::FakeSettingsService settings;
    Utilities tools(&settings);
    auto* widget = tools.findChild<Builder*>();
    ASSERT_NE(widget, nullptr);
    ASSERT_EQ(tools.findChild<QTabWidget*>()->count(), 2);
    combo(*widget, "builderProtocol")->setCurrentIndex(protocol);
    const QString data = function == 4 ? QStringLiteral("ON") :
                         function == 5 ? QStringLiteral("1234") :
                         function == 6 ? QStringLiteral("03") : QStringLiteral("1234 5678");
    configure(*widget, function, 0, data);
    ASSERT_FALSE(edit(*widget, "builderOutput")->text().isEmpty());

    Analyzer analyzer(&settings);
    // A stale manual protocol and response-address field must not block Inspect.
    analyzer.findChild<QComboBox*>()->setCurrentIndex(protocol == 1 ? 2 : 1);
    analyzer.findChild<QLineEdit*>()->setText(QStringLiteral("invalid"));
    auto* presenter = analyzer.findChild<Presenter*>();
    ASSERT_NE(presenter, nullptr);
    QSignalSpy parsed(presenter, &Presenter::parseFinished);
    QSignalSpy forwarded(&tools, &Utilities::inspectInAnalyzerRequested);
    QObject::connect(&tools, &Utilities::inspectInAnalyzerRequested,
                     &analyzer, &Analyzer::loadAndParseHex);
    button(*widget, "builderInspect")->click();
    EXPECT_EQ(forwarded.count(), 1);
    ASSERT_TRUE(parsed.wait(3000));
    const auto result = qvariant_cast<modbus::parser::ParseResult>(parsed.at(0).at(0));
    EXPECT_TRUE(result.isValid) << result.error.toStdString();
    EXPECT_EQ(analyzer.findChild<QPlainTextEdit*>()->toPlainText(), edit(*widget, "builderOutput")->text());
    EXPECT_GT(analyzer.findChild<QTreeWidget*>()->topLevelItemCount(), 0);
}
INSTANTIATE_TEST_SUITE_P(ProtocolFunctionMatrix, BuilderAnalyzerRoundTrip,
    ::testing::Combine(::testing::Range(0, 3), ::testing::Range(0, 8)));

class BuilderTranslationTest : public ::testing::TestWithParam<const char*> {};
TEST_P(BuilderTranslationTest, LanguageChange_UpdatesControlsAndKeepsFrame) {
    tests::mocks::FakeSettingsService settings;
    Utilities tools(&settings);
    auto* widget = tools.findChild<Builder*>();
    ASSERT_NE(widget, nullptr);
    const QString original = edit(*widget, "builderOutput")->text();
    QTranslator translator;
    const QString file = QStringLiteral("Modbus-Tools_%1.qm").arg(QString::fromLatin1(GetParam()));
    const QDir appDir(QCoreApplication::applicationDirPath());
    const bool loaded = translator.load(QStringLiteral(":/i18n/") + file) ||
                        translator.load(appDir.filePath(QStringLiteral("../../translations/") + file));
    ASSERT_TRUE(loaded);
    QApplication::installTranslator(&translator);
    QEvent event(QEvent::LanguageChange);
    QApplication::sendEvent(&tools, &event);
    QApplication::sendEvent(widget, &event);
    EXPECT_NE(tools.findChild<QTabWidget*>()->tabText(1), QStringLiteral("Frame Builder"));
    EXPECT_NE(button(*widget, "builderInspect")->text(), QStringLiteral("Inspect in Analyzer"));
    bool translatedFunctionLabel = false;
    for (auto* label : widget->findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("功能码:") || label->text() == QStringLiteral("功能碼:")) translatedFunctionLabel = true;
    }
    EXPECT_TRUE(translatedFunctionLabel);
    EXPECT_EQ(edit(*widget, "builderOutput")->text(), original);
    configure(*widget, 4, 0, QStringLiteral("invalid"));
    const QString localizedError = widget->findChild<QLabel*>(QStringLiteral("builderError"))->text();
    EXPECT_FALSE(localizedError.startsWith(QStringLiteral("Invalid coil")));
    QApplication::removeTranslator(&translator);
    QApplication::sendEvent(&tools, &event);
    QApplication::sendEvent(widget, &event);
    EXPECT_EQ(tools.findChild<QTabWidget*>()->tabText(1), QStringLiteral("Frame Builder"));
}
INSTANTIATE_TEST_SUITE_P(Locales, BuilderTranslationTest, ::testing::Values("zh_CN", "zh_TW"));

TEST(FrameAnalyzerViewBatch4Test, FormatProtectsAsciiAndModeSwitchDoesNotDuplicateHistory) {
    tests::mocks::FakeSettingsService settings;
    Analyzer analyzer(&settings);
    auto* editor = analyzer.findChild<QPlainTextEdit*>();
    auto* historyList = analyzer.findChild<QListWidget*>();
    ASSERT_NE(editor, nullptr);
    ASSERT_NE(historyList, nullptr);

    QAction* formatAction = analyzer.findChild<QAction*>(QStringLiteral("frameAnalyzerFormatAction"));
    QPushButton* parseBtn = analyzer.findChild<QPushButton*>(QStringLiteral("frameAnalyzerParseBtn"));
    ASSERT_NE(formatAction, nullptr);
    ASSERT_NE(parseBtn, nullptr);

    // Format must preserve Modbus ASCII ':' frame prefix cleanly.
    editor->setPlainText(QStringLiteral(":010300000002fa"));
    formatAction->trigger();
    EXPECT_EQ(editor->toPlainText(), QStringLiteral(":010300000002FA\n"));

    auto* presenter = analyzer.findChild<Presenter*>();
    ASSERT_NE(presenter, nullptr);
    QSignalSpy parsed(presenter, &Presenter::parseFinished);
    const QByteArray validRtu = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters,
                              QByteArray::fromHex("0442F6E979")));
    editor->setPlainText(QString::fromLatin1(validRtu.toHex(' ').toUpper()));
    parseBtn->click();
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(historyList->count(), 1);

    // Switching decode mode or byte order recomputes decoded view without adding duplicate history.
    auto combos = analyzer.findChildren<QComboBox*>();
    ASSERT_GE(combos.size(), 3);
    combos.at(1)->setCurrentIndex(2); // Float32
    combos.at(2)->setCurrentIndex(1); // BADC
    EXPECT_EQ(historyList->count(), 1);

    // LanguageChange must preserve active success status instead of overwriting with "Ready".
    QEvent langEvent(QEvent::LanguageChange);
    QApplication::sendEvent(&analyzer, &langEvent);
    bool hasSuccessStatus = false;
    for (auto* lbl : analyzer.findChildren<QLabel*>()) {
        if (lbl->text().contains(QStringLiteral("Success"))) {
            hasSuccessStatus = true;
            break;
        }
    }
    EXPECT_TRUE(hasSuccessStatus);
}

TEST(FrameAnalyzerViewBatch4Test, ClearInLiveModeSyncsLinkageAndCollapsedSettingPersists) {
    tests::mocks::FakeSettingsService settings;
    Analyzer analyzer(&settings);
    analyzer.resize(1200, 800);
    QResizeEvent expandEvent(QSize(1200, 800), QSize(640, 480));
    QApplication::sendEvent(&analyzer, &expandEvent);

    ::modbus::base::Pdu pdu(::modbus::base::FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("02000A"));
    analyzer.processLivePdu(pdu, ::modbus::parser::ProtocolType::Rtu, 0);

    QPushButton* clearBtn = analyzer.findChild<QPushButton*>(QStringLiteral("frameAnalyzerClearBtn"));
    QPushButton* historyBtn = analyzer.findChild<QPushButton*>(QStringLiteral("frameAnalyzerHistoryToggleBtn"));
    ASSERT_NE(clearBtn, nullptr);
    ASSERT_NE(historyBtn, nullptr);
    EXPECT_TRUE(historyBtn->isCheckable());

    QSignalSpy stopSpy(&analyzer, &Analyzer::linkageStopRequested);
    clearBtn->click();
    EXPECT_EQ(stopSpy.count(), 1);
    EXPECT_EQ(analyzer.findChild<QTableWidget*>()->rowCount(), 0);

    historyBtn->click();
    EXPECT_TRUE(settings.value(QStringLiteral("frame_analyzer/historyCollapsed")).toBool());

    // Resize below kFrameAnalyzerAdaptiveHistoryCollapseWidth (1040), even above old 1000.
    historyBtn->click(); // expand back to false first
    EXPECT_FALSE(settings.value(QStringLiteral("frame_analyzer/historyCollapsed")).toBool());
    analyzer.resize(1020, 800);
    QResizeEvent shrinkEvent(QSize(1020, 800), QSize(1200, 800));
    QApplication::sendEvent(&analyzer, &shrinkEvent);
    EXPECT_EQ(historyBtn->text(), QStringLiteral("History"));
    EXPECT_FALSE(settings.value(QStringLiteral("frame_analyzer/historyCollapsed")).toBool());

    // Restoring width expands drawer back according to persisted user preference.
    analyzer.resize(1200, 800);
    QResizeEvent restoreEvent(QSize(1200, 800), QSize(1020, 800));
    QApplication::sendEvent(&analyzer, &restoreEvent);
    EXPECT_TRUE(historyBtn->isChecked());
}

TEST(FrameAnalyzerViewBatch4Test, WriteEchoInLiveModeDoesNotClearDecodedTable) {
    tests::mocks::FakeSettingsService settings;
    Analyzer analyzer(&settings);
    analyzer.resize(1200, 800);

    // 1. Send 0x03 read response PDU (2 registers: 00 0A, 00 14)
    ::modbus::base::Pdu readPdu(::modbus::base::FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("04000A0014"));
    analyzer.processLivePdu(readPdu, ::modbus::parser::ProtocolType::Rtu, 100);

    auto* table = analyzer.findChild<QTableWidget*>();
    ASSERT_NE(table, nullptr);
    const int countAfterRead = table->rowCount();
    EXPECT_GT(countAfterRead, 0);

    // 2. Send 0x10 write echo confirmation PDU (addr: 100, qty: 2) -> 4 bytes data: 00 64 00 02
    ::modbus::base::Pdu writeEchoPdu(::modbus::base::FunctionCode::WriteMultipleRegisters, QByteArray::fromHex("00640002"));
    analyzer.processLivePdu(writeEchoPdu, ::modbus::parser::ProtocolType::Rtu, 100);

    // Assert rows were NOT cleared!
    EXPECT_EQ(table->rowCount(), countAfterRead);
}

TEST(FrameAnalyzerViewBatch4Test, SmartTabRoutingAndContextualResetVisibility) {
    tests::mocks::FakeSettingsService settings;
    Analyzer analyzer(&settings);
    analyzer.resize(1200, 800);
    analyzer.show();

    auto* presenter = analyzer.findChild<Presenter*>();
    auto* tabs = analyzer.findChild<QTabWidget*>();
    auto* table = analyzer.findChild<QTableWidget*>();
    ASSERT_NE(presenter, nullptr);
    ASSERT_NE(tabs, nullptr);
    ASSERT_NE(table, nullptr);

    QPushButton* resetBtn = nullptr;
    for (auto* btn : analyzer.findChildren<QPushButton*>()) {
        if (btn->text().startsWith(QStringLiteral("Reset"))) {
            resetBtn = btn;
            break;
        }
    }
    ASSERT_NE(resetBtn, nullptr);
    EXPECT_FALSE(resetBtn->isVisible());

    QSignalSpy parsed(presenter, &Presenter::parseFinished);
    const QByteArray regFrame = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters,
                              QByteArray::fromHex("04000A0014")));
    analyzer.loadAndParseHex(QString::fromLatin1(regFrame.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(tabs->currentIndex(), 1);
    EXPECT_FALSE(resetBtn->isVisible());

    table->selectRow(0);
    EXPECT_TRUE(resetBtn->isVisible());
    EXPECT_EQ(resetBtn->text(), QStringLiteral("Reset (1)"));

    table->clearSelection();
    EXPECT_FALSE(resetBtn->isVisible());

    const QByteArray exFrame = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(static_cast<::modbus::base::FunctionCode>(0x83), QByteArray::fromHex("02")));
    analyzer.loadAndParseHex(QString::fromLatin1(exFrame.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(tabs->currentIndex(), 0);
}

TEST(FrameAnalyzerViewBatch4Test, OrderPersistenceAndDebouncedAutoReparsePreserveHistory) {
    tests::mocks::FakeSettingsService settings;
    Analyzer analyzer(&settings);
    auto* presenter = analyzer.findChild<Presenter*>();
    auto* historyList = analyzer.findChild<QListWidget*>();
    auto* parseBtn = analyzer.findChild<QPushButton*>(QStringLiteral("frameAnalyzerParseBtn"));
    auto* orderCombo = analyzer.findChild<QComboBox*>(QStringLiteral("frameAnalyzerOrderCombo"));
    auto* table = analyzer.findChild<QTableWidget*>();
    auto* clearHistoryBtn = analyzer.findChild<QPushButton*>(QStringLiteral("frameAnalyzerHistoryClearBtn"));
    ASSERT_NE(presenter, nullptr);
    ASSERT_NE(historyList, nullptr);
    ASSERT_NE(parseBtn, nullptr);
    ASSERT_NE(orderCombo, nullptr);
    ASSERT_NE(table, nullptr);
    ASSERT_NE(clearHistoryBtn, nullptr);

    QSignalSpy parsed(presenter, &Presenter::parseFinished);
    const QByteArray regFrame = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters,
                              QByteArray::fromHex("0442F6E979")));
    analyzer.loadAndParseHex(QString::fromLatin1(regFrame.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(historyList->count(), 1);

    orderCombo->setCurrentIndex(2); // CDAB
    EXPECT_EQ(settings.value(QStringLiteral("frame_analyzer/registerOrder")).toInt(), 2);

    Analyzer restored(&settings);
    auto* restoredOrderCombo = restored.findChild<QComboBox*>(QStringLiteral("frameAnalyzerOrderCombo"));
    ASSERT_NE(restoredOrderCombo, nullptr);
    EXPECT_EQ(restoredOrderCombo->currentIndex(), 2);

    auto* startAddrEdit = analyzer.findChild<QLineEdit*>(QStringLiteral("frameAnalyzerStartAddrEdit"));
    auto* previewLabel = analyzer.findChild<QLabel*>(QStringLiteral("frameAnalyzerStartAddrPreview"));
    ASSERT_NE(startAddrEdit, nullptr);
    ASSERT_NE(previewLabel, nullptr);
    EXPECT_EQ(previewLabel->text(), QStringLiteral("PDU: 0x0000 (0)"));
    parsed.clear();
    startAddrEdit->setText(QStringLiteral("10"));
    EXPECT_EQ(previewLabel->text(), QStringLiteral("PDU: 0x000A (10)"));
    EXPECT_TRUE(parseBtn->isEnabled());
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(table->item(0, 0)->text(), QStringLiteral("10 (0x000A)"));
    EXPECT_EQ(historyList->count(), 1);

    // Switching to 1-based converts start address in-place while preserving PDU 10.
    analyzer.updateAddressBase(::modbus::address::AddressBase::PlcAddress1Based);
    EXPECT_EQ(startAddrEdit->text(), QStringLiteral("11"));
    EXPECT_EQ(previewLabel->text(), QStringLiteral("PDU: 0x000A (10)"));
    EXPECT_EQ(table->item(0, 0)->text(), QStringLiteral("11 (0x000A)"));

    // Invalid 0 in 1-based mode shows "PDU: --".
    startAddrEdit->setText(QStringLiteral("0"));
    EXPECT_EQ(previewLabel->text(), QStringLiteral("PDU: --"));

    // loadAndParseHex resets to display address 1 (PDU 0) in 1-based mode.
    const QByteArray oneRegFrame = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters,
                              QByteArray::fromHex("02002A")));
    parsed.clear();
    analyzer.loadAndParseHex(QString::fromLatin1(oneRegFrame.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(startAddrEdit->text(), QStringLiteral("1"));
    EXPECT_EQ(previewLabel->text(), QStringLiteral("PDU: 0x0000 (0)"));
    EXPECT_EQ(table->item(0, 0)->text(), QStringLiteral("1 (0x0000)"));

    analyzer.updateAddressBase(::modbus::address::AddressBase::Offset0Based);
    EXPECT_EQ(startAddrEdit->text(), QStringLiteral("0"));

    parsed.clear();
    analyzer.pasteAndParseFromText(QString::fromLatin1(oneRegFrame.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_EQ(historyList->count(), 2);
    EXPECT_EQ(table->item(0, 6)->text(), QStringLiteral("42"));

    clearHistoryBtn->click();
    EXPECT_EQ(historyList->count(), 0);
}

TEST(FrameAnalyzerViewBatch4Test, ThemePaletteChangeUpdatesSummaryBannerStyle) {
    tests::mocks::FakeSettingsService settings;
    Analyzer analyzer(&settings);
    auto* presenter = analyzer.findChild<Presenter*>();
    auto* banner = analyzer.findChild<QLabel*>(QStringLiteral("frameAnalyzerSummaryBanner"));
    ASSERT_NE(presenter, nullptr);
    ASSERT_NE(banner, nullptr);

    QSignalSpy parsed(presenter, &Presenter::parseFinished);
    const QByteArray validRtu = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters,
                              QByteArray::fromHex("02000A")));
    analyzer.loadAndParseHex(QString::fromLatin1(validRtu.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_TRUE(banner->text().contains(QStringLiteral("Success")));

    QPalette lightPal;
    lightPal.setColor(QPalette::Window, QColor(245, 245, 245));
    analyzer.setPalette(lightPal);
    QEvent lightEvt(QEvent::PaletteChange);
    QApplication::sendEvent(&analyzer, &lightEvt);
    const QString lightCss = banner->styleSheet();

    QPalette darkPal;
    darkPal.setColor(QPalette::Window, QColor(28, 30, 34));
    analyzer.setPalette(darkPal);
    QEvent darkEvt(QEvent::PaletteChange);
    QApplication::sendEvent(&analyzer, &darkEvt);
    const QString darkCss = banner->styleSheet();

    EXPECT_FALSE(lightCss.isEmpty());
    EXPECT_FALSE(darkCss.isEmpty());
    EXPECT_NE(lightCss, darkCss);
}

TEST_F(FrameBuilderTest, ResponsiveLayout_ZeroClipAtNarrowAndZeroButtonStretchAtWide) {
    widget->show();
    for (const QSize size : {QSize(560, 480), QSize(1440, 900)}) {
        const QSize oldSize = widget->size();
        widget->resize(size);
        QResizeEvent resizeEvt(size, oldSize);
        QApplication::sendEvent(widget.get(), &resizeEvt);
        if (widget->layout()) widget->layout()->activate();

        for (const char* name : {"builderProtocol", "builderSlaveId", "builderFunction",
                                 "builderAddressBase", "builderAddress", "builderQuantity",
                                 "builderOutput"}) {
            auto* ctrl = widget->findChild<QWidget*>(QString::fromLatin1(name));
            ASSERT_NE(ctrl, nullptr) << name;
            const QRect bounds(ctrl->mapTo(widget.get(), QPoint(0, 0)), ctrl->size());
            EXPECT_GE(bounds.left(), 0) << name;
            EXPECT_LE(bounds.right(), widget->width()) << name;
        }
        EXPECT_LE(edit(*widget, "builderSlaveId")->width(), 120);

        for (const char* btnName : {"builderCopySpaced", "builderCopyCompact", "builderCopyCArray", "builderInspect"}) {
            auto* btn = button(*widget, btnName);
            ASSERT_NE(btn, nullptr) << btnName;
            const QRect bounds(btn->mapTo(widget.get(), QPoint(0, 0)), btn->size());
            EXPECT_GE(bounds.left(), 0) << btnName;
            EXPECT_LE(bounds.right(), widget->width()) << btnName;
            EXPECT_LE(btn->width(), btn->sizeHint().width() + 8) << btnName;
        }
    }
    widget->close();
}

TEST_F(FrameBuilderTest, AddressBase_CollapsedShortTextAndExpandedPopupData) {
    auto* baseCombo = combo(*widget, "builderAddressBase");
    auto* addrEdit = edit(*widget, "builderAddress");
    ASSERT_NE(baseCombo, nullptr);
    ASSERT_NE(addrEdit, nullptr);

    EXPECT_EQ(baseCombo->itemText(0), QStringLiteral("0-Based"));
    EXPECT_EQ(baseCombo->itemText(1), QStringLiteral("1-Based"));
    EXPECT_EQ(baseCombo->itemData(0, Qt::UserRole + 1).toString(), QStringLiteral("0-Based (PDU: 0-65535)"));
    EXPECT_EQ(baseCombo->itemData(1, Qt::UserRole + 1).toString(), QStringLiteral("1-Based (PLC: 1-65536)"));
    EXPECT_EQ(addrEdit->placeholderText(), QStringLiteral("e.g. 0, 0x001F"));

    baseCombo->setCurrentIndex(1);
    settle(*widget);
    EXPECT_EQ(addrEdit->placeholderText(), QStringLiteral("e.g. 1, 0x0001, 40001"));
}

TEST_F(FrameBuilderTest, CopyButtons_SingleRowAtWideAndTightLabelsAtNarrow) {
    widget->show();
    for (const QSize size : {QSize(960, 720), QSize(1440, 900)}) {
        const QSize oldSize = widget->size();
        widget->resize(size);
        QResizeEvent resizeEvt(size, oldSize);
        QApplication::sendEvent(widget.get(), &resizeEvt);
        if (widget->layout()) widget->layout()->activate();

        const int ySpaced = button(*widget, "builderCopySpaced")->mapTo(widget.get(), QPoint(0, 0)).y();
        const int yCompact = button(*widget, "builderCopyCompact")->mapTo(widget.get(), QPoint(0, 0)).y();
        const int yCArray = button(*widget, "builderCopyCArray")->mapTo(widget.get(), QPoint(0, 0)).y();
        const int yInspect = button(*widget, "builderInspect")->mapTo(widget.get(), QPoint(0, 0)).y();
        EXPECT_EQ(ySpaced, yCompact);
        EXPECT_EQ(yCompact, yCArray);
        EXPECT_EQ(yCArray, yInspect);
    }

    const QSize narrowSize(520, 600);
    const QSize oldSize = widget->size();
    widget->resize(narrowSize);
    QResizeEvent narrowEvt(narrowSize, oldSize);
    QApplication::sendEvent(widget.get(), &narrowEvt);
    if (widget->layout()) widget->layout()->activate();

    const int ySpacedNarrow = button(*widget, "builderCopySpaced")->mapTo(widget.get(), QPoint(0, 0)).y();
    const int yCompactNarrow = button(*widget, "builderCopyCompact")->mapTo(widget.get(), QPoint(0, 0)).y();
    const int yCArrayNarrow = button(*widget, "builderCopyCArray")->mapTo(widget.get(), QPoint(0, 0)).y();
    EXPECT_EQ(ySpacedNarrow, yCompactNarrow);
    EXPECT_EQ(yCompactNarrow, yCArrayNarrow);

    QLabel* widestLabel = nullptr;
    for (auto* lbl : widget->findChildren<QLabel*>()) {
        if (lbl->text() == QStringLiteral("Function Code:")) {
            widestLabel = lbl;
            break;
        }
    }
    ASSERT_NE(widestLabel, nullptr);
    const int labelRight = widestLabel->mapTo(widget.get(), QPoint(widestLabel->width(), 0)).x();
    const int comboLeft = combo(*widget, "builderFunction")->mapTo(widget.get(), QPoint(0, 0)).x();
    EXPECT_LE(comboLeft - labelRight, 16);
    widget->close();
}

TEST(UtilitiesViewLayoutTest, FrameBuilderTabMountsDirectlyWithoutOuterScrollArea) {
    tests::mocks::FakeSettingsService settings;
    Utilities tools(&settings);
    auto* tabs = tools.findChild<QTabWidget*>();
    ASSERT_NE(tabs, nullptr);
    ASSERT_EQ(tabs->count(), 2);
    EXPECT_NE(qobject_cast<QScrollArea*>(tabs->widget(0)), nullptr);
    EXPECT_EQ(qobject_cast<QScrollArea*>(tabs->widget(1)), nullptr);
    EXPECT_NE(qobject_cast<Builder*>(tabs->widget(1)), nullptr);
}

TEST_F(FrameBuilderTest, AddressBasePopupDelegateSizesToExpandedHintText) {
    auto* baseCombo = combo(*widget, "builderAddressBase");
    ASSERT_NE(baseCombo, nullptr);
    ASSERT_NE(baseCombo->itemDelegate(), nullptr);

    QStyleOptionViewItem opt;
    opt.font = baseCombo->font();
    opt.fontMetrics = baseCombo->fontMetrics();
    const QSize popupItemHint = baseCombo->itemDelegate()->sizeHint(opt, baseCombo->model()->index(0, 0));
    const int shortTextWidth = baseCombo->fontMetrics().horizontalAdvance(QStringLiteral("0-Based"));
    EXPECT_GT(popupItemHint.width(), shortTextWidth + 20);
}

TEST_F(FrameBuilderTest, SwitchToWriteFunction_SeedsValidSampleWithoutError) {
    combo(*widget, "builderFunction")->setCurrentIndex(4); // Write Single Coil (0x05)
    settle(*widget);
    EXPECT_FALSE(edit(*widget, "builderOutput")->text().isEmpty());
    EXPECT_TRUE(widget->findChild<QLabel*>(QStringLiteral("builderError"))->isHidden());
}

TEST(FlowLayoutBoundaryTest, ExactSizeHintWidthDoesNotWrapLastItem) {
    QWidget container;
    auto* flow = new ui::common::FlowLayout(&container, 0, 6, 6);
    auto* b1 = new QPushButton(QStringLiteral("Copy Hex (spaced)"), &container);
    auto* b2 = new QPushButton(QStringLiteral("Copy Hex (compact)"), &container);
    auto* b3 = new QPushButton(QStringLiteral("Copy C array"), &container);
    flow->addWidget(b1);
    flow->addWidget(b2);
    flow->addWidget(b3);

    const QSize exactHint = flow->sizeHint();
    container.resize(exactHint.width(), exactHint.height() + 40);
    flow->activate();

    EXPECT_EQ(b1->y(), 0);
    EXPECT_EQ(b2->y(), 0);
    EXPECT_EQ(b3->y(), 0);
}

} // namespace
