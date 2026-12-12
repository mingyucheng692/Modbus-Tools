// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "application/AnalyzerLinkCoordinator.h"
#include "application/analyzer/FrameAnalyzerPresenter.h"
#include "views/analyzer/FrameAnalyzerView.h"
#include "views/modbus/ModbusPage.h"
#include "widgets/modbus/ModbusTelemetryWidget.h"
#include "mocks/UiTestDoubles.h"

#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>

namespace {

using Coordinator = ui::application::AnalyzerLinkCoordinator;
using LinkState = Coordinator::LinkState;

TEST(AnalyzerLinkCoordinatorTest, BindNullPointers_IsSafeNoOp) {
    Coordinator coordinator;
    coordinator.bind(nullptr, nullptr);
    EXPECT_EQ(coordinator.state(), LinkState::Idle);
}

TEST(AnalyzerLinkCoordinatorTest, ToggleLiveForwardsPduAndPauseBuffersThenReplays) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage modbusPage(&settings);
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);
    Coordinator coordinator;
    coordinator.bind(&modbusPage, &analyzerView);

    EXPECT_EQ(coordinator.state(), LinkState::Idle);

    // Activate linkage from ModbusPage
    emit modbusPage.linkageToggled(true);
    EXPECT_EQ(coordinator.state(), LinkState::Live);
    EXPECT_TRUE(modbusPage.telemetryWidget()->isLinkageActive());

    // Forward 1 register PDU in Live state -> analyzer decoded table gets 1 row
    const ::modbus::base::Pdu livePdu(
        ::modbus::base::FunctionCode::ReadHoldingRegisters,
        QByteArray::fromHex("020064"));
    emit modbusPage.linkageDataReceived(livePdu, ::modbus::parser::ProtocolType::Rtu, 10);
    auto* table = analyzerView.findChild<QTableWidget*>();
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(table->rowCount(), 1);

    // Pause linkage from FrameAnalyzerView -> incoming 2-register PDU is buffered, not applied yet
    emit analyzerView.linkagePauseToggled(true);
    EXPECT_EQ(coordinator.state(), LinkState::Paused);
    const ::modbus::base::Pdu bufferedPdu(
        ::modbus::base::FunctionCode::ReadHoldingRegisters,
        QByteArray::fromHex("04006400C8"));
    emit modbusPage.linkageDataReceived(bufferedPdu, ::modbus::parser::ProtocolType::Rtu, 20);
    EXPECT_EQ(table->rowCount(), 1);

    // Resume linkage -> buffered 2-register PDU is replayed immediately
    emit analyzerView.linkagePauseToggled(false);
    EXPECT_EQ(coordinator.state(), LinkState::Live);
    EXPECT_EQ(table->rowCount(), 2);
}

TEST(AnalyzerLinkCoordinatorTest, StopRequestedAndSourceDisconnectedResetToIdle) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage modbusPage(&settings);
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);
    Coordinator coordinator;
    coordinator.bind(&modbusPage, &analyzerView);

    emit modbusPage.linkageToggled(true);
    ASSERT_EQ(coordinator.state(), LinkState::Live);

    emit analyzerView.linkageStopRequested();
    EXPECT_EQ(coordinator.state(), LinkState::Idle);
    EXPECT_FALSE(modbusPage.telemetryWidget()->isLinkageActive());

    // Re-enable and verify source disconnect also transitions back to Idle
    emit modbusPage.linkageToggled(true);
    ASSERT_EQ(coordinator.state(), LinkState::Live);

    emit modbusPage.linkageSourceDisconnected();
    EXPECT_EQ(coordinator.state(), LinkState::Idle);
    EXPECT_FALSE(modbusPage.telemetryWidget()->isLinkageActive());
}

TEST(AnalyzerLinkCoordinatorTest, PauseLiveLinkSwitchesToPausedState) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage modbusPage(&settings);
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);
    Coordinator coordinator;
    coordinator.bind(&modbusPage, &analyzerView);

    EXPECT_FALSE(coordinator.isLive());
    emit modbusPage.linkageToggled(true);
    EXPECT_TRUE(coordinator.isLive());

    coordinator.pauseLiveLink();
    EXPECT_FALSE(coordinator.isLive());
    EXPECT_EQ(coordinator.state(), LinkState::Paused);
}

TEST(AnalyzerLinkCoordinatorTest, LiveModeShowsLiveBannerLocksStructureTabAndAllowsOrderSwitch) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage modbusPage(&settings);
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);
    Coordinator coordinator;
    coordinator.bind(&modbusPage, &analyzerView);

    auto* topStack = analyzerView.findChild<QStackedWidget*>();
    auto* liveBanner = analyzerView.findChild<QFrame*>(QStringLiteral("frameAnalyzerLiveBanner"));
    auto* resultTabs = analyzerView.findChild<QTabWidget*>();
    auto* decodeCombo = analyzerView.findChild<QComboBox*>(QStringLiteral("frameAnalyzerDecodeTypeCombo"));
    auto* orderCombo = analyzerView.findChild<QComboBox*>(QStringLiteral("frameAnalyzerOrderCombo"));
    auto* table = analyzerView.findChild<QTableWidget*>();
    ASSERT_NE(topStack, nullptr);
    ASSERT_NE(liveBanner, nullptr);
    ASSERT_NE(resultTabs, nullptr);
    ASSERT_NE(decodeCombo, nullptr);
    ASSERT_NE(orderCombo, nullptr);
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(topStack->currentIndex(), 0);

    decodeCombo->setCurrentIndex(decodeCombo->findData(static_cast<int>(::modbus::analyzer::RegisterDataType::Float32)));
    emit modbusPage.linkageToggled(true);
    const ::modbus::base::Pdu floatPdu(
        ::modbus::base::FunctionCode::ReadHoldingRegisters,
        QByteArray::fromHex("0442F6E979"));
    emit modbusPage.linkageDataReceived(floatPdu, ::modbus::parser::ProtocolType::Rtu, 0);

    EXPECT_EQ(topStack->currentWidget(), liveBanner);
    EXPECT_FALSE(resultTabs->isTabEnabled(0));
    EXPECT_EQ(resultTabs->tabText(0), QStringLiteral("Structure"));
    EXPECT_EQ(resultTabs->currentIndex(), 1);
    EXPECT_TRUE(orderCombo->isEnabled());
    ASSERT_EQ(table->rowCount(), 2);
    const QString abcdVal = table->item(0, 6)->text();

    orderCombo->setCurrentIndex(orderCombo->findData(static_cast<int>(::modbus::base::RegisterOrder::CDAB)));
    EXPECT_TRUE(orderCombo->isEnabled());
    EXPECT_NE(table->item(0, 6)->text(), abcdVal);

    emit analyzerView.linkageStopRequested();
    EXPECT_EQ(topStack->currentIndex(), 0);
    EXPECT_TRUE(resultTabs->isTabEnabled(0));
}

TEST(AnalyzerLinkCoordinatorTest, LoadAndParseHexExitsLiveAndResetsCoordinatorToIdle) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage modbusPage(&settings);
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);
    Coordinator coordinator;
    coordinator.bind(&modbusPage, &analyzerView);

    emit modbusPage.linkageToggled(true);
    ASSERT_EQ(coordinator.state(), LinkState::Live);
    const ::modbus::base::Pdu livePdu(
        ::modbus::base::FunctionCode::ReadHoldingRegisters,
        QByteArray::fromHex("020064"));
    emit modbusPage.linkageDataReceived(livePdu, ::modbus::parser::ProtocolType::Rtu, 10);

    analyzerView.loadAndParseHex(QStringLiteral("01 03 02 00 64 B9 AF"));

    EXPECT_EQ(coordinator.state(), LinkState::Idle);
    EXPECT_FALSE(modbusPage.telemetryWidget()->isLinkageActive());
}

TEST(AnalyzerLinkCoordinatorTest, ValidationFailureInvalidatesInFlightParseResult) {
    tests::mocks::FakeSettingsService settings;
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);

    auto* presenter = analyzerView.findChild<ui::application::analyzer::FrameAnalyzerPresenter*>();
    auto* inputEditor = analyzerView.findChild<QPlainTextEdit*>();
    auto* parseBtn = analyzerView.findChild<QPushButton*>(QStringLiteral("frameAnalyzerParseBtn"));
    auto* summaryBanner = analyzerView.findChild<QLabel*>(QStringLiteral("frameAnalyzerSummaryBanner"));
    auto* table = analyzerView.findChild<QTableWidget*>();
    ASSERT_NE(presenter, nullptr);
    ASSERT_NE(inputEditor, nullptr);
    ASSERT_NE(parseBtn, nullptr);
    ASSERT_NE(summaryBanner, nullptr);
    ASSERT_NE(table, nullptr);

    QSignalSpy parseSpy(presenter, &ui::application::analyzer::FrameAnalyzerPresenter::parseFinished);
    inputEditor->setPlainText(QStringLiteral("01 03 02 00 64 B9 AF"));
    parseBtn->click();
    ASSERT_FALSE(parseBtn->isEnabled());

    // Immediately trigger submitParse() validation failure while the first parse is in flight.
    analyzerView.loadAndParseHex(QStringLiteral("   "));
    const QString errorText = summaryBanner->text();
    EXPECT_FALSE(errorText.isEmpty());
    EXPECT_NE(errorText, QStringLiteral("Parsing..."));
    EXPECT_TRUE(parseBtn->isEnabled());

    ASSERT_TRUE(parseSpy.count() > 0 || parseSpy.wait(2000));
    EXPECT_EQ(table->rowCount(), 0);
    EXPECT_EQ(summaryBanner->text(), errorText);
    EXPECT_TRUE(parseBtn->isEnabled());
}

TEST(AnalyzerLinkCoordinatorTest, LivePduDuringInFlightManualParseCancelsManualAndRendersLive) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage modbusPage(&settings);
    ui::views::analyzer::FrameAnalyzerView analyzerView(&settings);
    Coordinator coordinator;
    coordinator.bind(&modbusPage, &analyzerView);

    auto* presenter = analyzerView.findChild<ui::application::analyzer::FrameAnalyzerPresenter*>();
    auto* inputEditor = analyzerView.findChild<QPlainTextEdit*>();
    auto* parseBtn = analyzerView.findChild<QPushButton*>(QStringLiteral("frameAnalyzerParseBtn"));
    auto* topStack = analyzerView.findChild<QStackedWidget*>();
    auto* liveBanner = analyzerView.findChild<QFrame*>(QStringLiteral("frameAnalyzerLiveBanner"));
    auto* table = analyzerView.findChild<QTableWidget*>();
    ASSERT_NE(presenter, nullptr);
    ASSERT_NE(inputEditor, nullptr);
    ASSERT_NE(parseBtn, nullptr);
    ASSERT_NE(topStack, nullptr);
    ASSERT_NE(liveBanner, nullptr);
    ASSERT_NE(table, nullptr);

    QSignalSpy parseSpy(presenter, &ui::application::analyzer::FrameAnalyzerPresenter::parseFinished);
    inputEditor->setPlainText(QStringLiteral("01 03 02 00 64 B9 AF"));
    parseBtn->click();

    // Live 2-register PDU arrives while 1-register manual parse is still in flight.
    emit modbusPage.linkageToggled(true);
    const ::modbus::base::Pdu livePdu(
        ::modbus::base::FunctionCode::ReadHoldingRegisters,
        QByteArray::fromHex("04006400C8"));
    emit modbusPage.linkageDataReceived(livePdu, ::modbus::parser::ProtocolType::Rtu, 20);

    EXPECT_EQ(topStack->currentWidget(), liveBanner);
    EXPECT_EQ(table->rowCount(), 2);
    EXPECT_TRUE(parseBtn->isEnabled());

    ASSERT_TRUE(parseSpy.count() > 0 || parseSpy.wait(2000));
    EXPECT_EQ(topStack->currentWidget(), liveBanner);
    EXPECT_EQ(table->rowCount(), 2);
    EXPECT_TRUE(parseBtn->isEnabled());
}

} // namespace
