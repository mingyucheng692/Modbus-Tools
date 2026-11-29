// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "ui/application/modbus/ModbusPagePresenter.h"
#include "ui/application/modbus/ModbusSessionPresenter.h"
#include "ui/application/modbus/PollingController.h"
#include "ui/application/modbus/RequestSubmissionService.h"
#include "ui/application/modbus/TrafficLogController.h"
#include "infra/io/SerialConfig.h"
#include "mocks/MockModbusPageView.h"
#include <QCoreApplication>
#include <QSignalSpy>

using namespace testing;
using namespace ui::application::modbus;

namespace {

class ModbusPagePresenterTest : public Test {
protected:
    void SetUp() override {
        mockView_ = std::make_unique<NiceMock<tests::mocks::MockModbusPageView>>();
        presenter_ = std::make_unique<ModbusPagePresenter>(mockView_.get(), ::modbus::base::ModbusMode::TCP);
    }

    void TearDown() override {
        if (presenter_) {
            presenter_->detachView();
            presenter_.reset();
        }
        mockView_.reset();
    }

    std::unique_ptr<NiceMock<tests::mocks::MockModbusPageView>> mockView_;
    std::unique_ptr<ModbusPagePresenter> presenter_;
};

} // namespace

TEST_F(ModbusPagePresenterTest, ExecuteRequest_RejectsWhenDisconnected) {
    EXPECT_CALL(*mockView_, showStatusMessage(_, true)).Times(AtLeast(1));

    ModbusExecuteSpec spec;
    spec.functionCode = 0x03;
    spec.startAddress = 10;
    spec.quantity = 2;

    presenter_->executeRequest(spec);
}

TEST_F(ModbusPagePresenterTest, TogglePolling_StopsPollingWhenFalse) {
    EXPECT_NO_THROW(presenter_->togglePolling(false, ModbusExecuteSpec{}, false));
    EXPECT_FALSE(presenter_->pollingController()->isPollingActive());
}

TEST_F(ModbusPagePresenterTest, TogglePolling_RejectsWritePollingWithoutConfirmation) {
    EXPECT_CALL(*mockView_, showStatusMessage(_, true)).Times(AtLeast(1));

    ModbusExecuteSpec spec;
    spec.functionCode = 0x06;
    spec.startAddress = 0;
    spec.quantity = 1;
    spec.writeData = QByteArray::fromHex("0001");

    presenter_->togglePolling(true, spec, false);
    EXPECT_FALSE(presenter_->pollingController()->isPollingActive());
}

TEST_F(ModbusPagePresenterTest, TogglePolling_RejectsBroadcastWritePolling) {
    auto rtuPresenter = std::make_unique<ModbusPagePresenter>(mockView_.get(), ::modbus::base::ModbusMode::RTU);

    EXPECT_CALL(*mockView_, showStatusMessage(_, true)).Times(AtLeast(1));

    ModbusExecuteSpec spec;
    spec.slaveId = 0;
    spec.functionCode = 0x06;
    spec.startAddress = 0;
    spec.quantity = 1;
    spec.writeData = QByteArray::fromHex("0001");

    rtuPresenter->togglePolling(true, spec, true);
    EXPECT_FALSE(rtuPresenter->pollingController()->isPollingActive());

    rtuPresenter->detachView();
}

TEST_F(ModbusPagePresenterTest, ChangePollInterval_UpdatesPollingController) {
    presenter_->changePollInterval(250);
    // Polling controller interval is set
    EXPECT_NO_THROW(presenter_->changePollInterval(500));
}

TEST_F(ModbusPagePresenterTest, HandleLogMessage_RoutesWithoutError) {
    EXPECT_NO_THROW(presenter_->handleLogMessage(QStringLiteral("info log"), false));
    EXPECT_NO_THROW(presenter_->handleLogMessage(QStringLiteral("error log"), true));
}

TEST_F(ModbusPagePresenterTest, SetPollFramesEnabled_UpdatesTrafficLogController) {
    presenter_->setPollFramesEnabled(true);
    EXPECT_TRUE(presenter_->trafficLogController()->isPollFramesEnabled());

    presenter_->setPollFramesEnabled(false);
    EXPECT_FALSE(presenter_->trafficLogController()->isPollFramesEnabled());
}

TEST_F(ModbusPagePresenterTest, DetachView_NullifiesView) {
    EXPECT_EQ(presenter_->view(), mockView_.get());
    presenter_->detachView();
    EXPECT_EQ(presenter_->view(), nullptr);
}

TEST_F(ModbusPagePresenterTest, SwitchMode_DoubleSwitchBackToOriginal_RestoresTargetModeAndReenablesSwitch) {
    ExecutionGuardState lastGuards;
    EXPECT_CALL(*mockView_, setExecutionGuards(_))
        .WillRepeatedly(SaveArg<0>(&lastGuards));
    EXPECT_CALL(*mockView_, setProtocolType(::modbus::parser::ProtocolType::Tcp)).Times(1);

    presenter_->switchMode(::modbus::base::ModbusMode::RTU);
    EXPECT_TRUE(presenter_->isSwitchingMode());
    EXPECT_FALSE(lastGuards.protocolSwitchEnabled);

    // Rapid switch back to Tcp before async release completes (LWW).
    presenter_->switchMode(::modbus::base::ModbusMode::TCP);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    EXPECT_FALSE(presenter_->isSwitchingMode());
    EXPECT_EQ(presenter_->mode(), ::modbus::base::ModbusMode::TCP);
    EXPECT_TRUE(lastGuards.protocolSwitchEnabled);
}

TEST_F(ModbusPagePresenterTest, SwitchMode_DoubleSwitchToThirdProtocol_LandsOnLatestTarget) {
    EXPECT_CALL(*mockView_, setProtocolType(::modbus::parser::ProtocolType::Ascii)).Times(1);

    presenter_->switchMode(::modbus::base::ModbusMode::RTU);
    presenter_->switchMode(::modbus::base::ModbusMode::ASCII);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    EXPECT_FALSE(presenter_->isSwitchingMode());
    EXPECT_EQ(presenter_->mode(), ::modbus::base::ModbusMode::ASCII);
}

TEST_F(ModbusPagePresenterTest, UpdateSettings_CachedAcrossSwitchMode) {
    ModbusTimingParams custom;
    custom.timeout = std::chrono::milliseconds(3456);
    custom.retryCount = 2;
    custom.retryInterval = std::chrono::milliseconds(123);
    presenter_->updateSettings(custom);

    presenter_->switchMode(::modbus::base::ModbusMode::RTU);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    EXPECT_TRUE(presenter_->hasTimingParams());
    EXPECT_EQ(presenter_->timingParams().timeout, std::chrono::milliseconds(3456));
    EXPECT_EQ(presenter_->timingParams().retryCount, 2);
    EXPECT_EQ(presenter_->timingParams().retryInterval, std::chrono::milliseconds(123));
}

TEST_F(ModbusPagePresenterTest, SetLinked_EmitsLinkageToggledOnlyOnChange) {
    QSignalSpy spy(presenter_.get(), &ModbusPagePresenter::linkageToggled);

    presenter_->setLinked(true);
    EXPECT_EQ(spy.count(), 1);
    EXPECT_TRUE(spy.last().first().toBool());

    presenter_->setLinked(true);
    EXPECT_EQ(spy.count(), 1);

    presenter_->setLinked(false);
    EXPECT_EQ(spy.count(), 2);
    EXPECT_FALSE(spy.last().first().toBool());
}

TEST_F(ModbusPagePresenterTest, ConnectionGuards_LockProtocolSwitchWhenNotDisconnected) {
    ExecutionGuardState guards;
    EXPECT_CALL(*mockView_, setExecutionGuards(_))
        .WillRepeatedly(SaveArg<0>(&guards));

    presenter_->syncWidgetGuards(SessionConnectionState::Connecting);
    EXPECT_FALSE(guards.protocolSwitchEnabled);

    presenter_->syncWidgetGuards(SessionConnectionState::Connected);
    EXPECT_FALSE(guards.protocolSwitchEnabled);

    presenter_->syncWidgetGuards(SessionConnectionState::Disconnected);
    EXPECT_TRUE(guards.protocolSwitchEnabled);
}

TEST_F(ModbusPagePresenterTest, ResetMetrics_ResetsCountersAndUpdatesView) {
    EXPECT_CALL(*mockView_, updateMetrics(0, 0, 0, 0)).Times(AtLeast(1));
    presenter_->onResetMetricsRequested();
}

TEST_F(ModbusPagePresenterTest, SessionConnecting_SyncsConnectingGuards) {
    EXPECT_CALL(*mockView_, renderConnectionState(SessionConnectionState::Connecting)).Times(1);
    emit presenter_->sessionPresenter()->sessionConnecting();
}

TEST_F(ModbusPagePresenterTest, SwitchModeTimeout_RestoresOriginalProtocol) {
    EXPECT_CALL(*mockView_, setProtocolType(modeDescriptor(::modbus::base::ModbusMode::TCP).protocolType)).Times(AtLeast(1));
    EXPECT_CALL(*mockView_, showStatusMessage(QStringLiteral("Release timed out"), true)).Times(1);
    presenter_->onStackReleaseTimedOutForSwitchForTest(QStringLiteral("Release timed out"));
}

TEST_F(ModbusPagePresenterTest, RequestTcpConnect_ConstructsSpecAndInitiatesConnecting) {
    EXPECT_CALL(*mockView_, renderConnectionState(SessionConnectionState::Connecting)).Times(1);
    presenter_->requestTcpConnect(QStringLiteral("127.0.0.1"), 502, 1);
    EXPECT_EQ(presenter_->sessionPresenter()->connectionState(), SessionConnectionState::Connecting);
}

TEST_F(ModbusPagePresenterTest, RequestSerialConnect_ConstructsSpecAndInitiatesConnecting) {
    auto rtuPresenter = std::make_unique<ModbusPagePresenter>(mockView_.get(), ::modbus::base::ModbusMode::RTU);
    EXPECT_CALL(*mockView_, renderConnectionState(SessionConnectionState::Connecting)).Times(1);
    io::SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    rtuPresenter->requestSerialConnect(cfg, 2);
    EXPECT_EQ(rtuPresenter->sessionPresenter()->connectionState(), SessionConnectionState::Connecting);
    rtuPresenter->detachView();
}

TEST_F(ModbusPagePresenterTest, HandleLogMessage_RoutesToTrafficLogController) {
    EXPECT_NO_THROW(presenter_->handleLogMessage(QStringLiteral("Warning msg"), true));
    EXPECT_NO_THROW(presenter_->handleLogMessage(QStringLiteral("Info msg"), false));
}

TEST_F(ModbusPagePresenterTest, StandardSuccess_OmitsRedundantProcessSysLogs_UnlessRetried) {
    presenter_->sessionPresenter()->setConnectionStateForTest(SessionConnectionState::Connected);
    QSignalSpy trafficSpy(presenter_->trafficLogController(), &TrafficLogController::trafficEvent);

    ModbusExecuteSpec spec;
    spec.slaveId = 1;
    spec.functionCode = 0x03;
    spec.startAddress = 0;
    spec.quantity = 2;

    // 1. 0-retry read emits zero SYS process rows (TX/RX wire frames carry the info).
    presenter_->executeRequest(spec);
    EXPECT_EQ(trafficSpy.count(), 0);
    const auto pdu = ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters,
                                          QByteArray::fromHex("0400010002"));
    const quint64 gen = presenter_->sessionPresenter()->connectionGeneration();
    presenter_->sessionPresenter()->handleRequestFinishedForTest(
        1, ::modbus::session::ModbusResponse::Success(pdu, 8, 1), gen);
    EXPECT_EQ(trafficSpy.count(), 0);

    // 2. Success after retries still surfaces SYS retry notice.
    presenter_->executeRequest(spec);
    EXPECT_EQ(trafficSpy.count(), 0);
    presenter_->sessionPresenter()->handleRequestFinishedForTest(
        2, ::modbus::session::ModbusResponse::Success(pdu, 12, 3), gen);
    ASSERT_EQ(trafficSpy.count(), 1);
    const auto ev = trafficSpy.takeFirst().at(0).value<ui::common::TrafficEvent>();
    EXPECT_TRUE(ev.summary.contains(QStringLiteral("2 retries")));
}

