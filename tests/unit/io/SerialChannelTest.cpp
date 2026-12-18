// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include <gmock/gmock.h>

#include "../../../infra/io/SerialChannel.h"
#include "../../../infra/io/SerialConfig.h"
#include "../../helpers/ModbusTestHelpers.h"

using namespace testing;
using namespace io;

namespace {

class SerialChannelTest : public Test {
protected:
    void SetUp() override {
        channel_ = std::make_unique<SerialChannel>();
    }

    void TearDown() override {
        if (channel_) {
            channel_->close();
        }
        channel_.reset();
    }

    std::unique_ptr<SerialChannel> channel_;
};

// Default construction state
TEST_F(SerialChannelTest, Construct_DefaultKindIsSerial) {
    EXPECT_EQ(channel_->kind(), ChannelKind::Serial);
}

TEST_F(SerialChannelTest, Construct_DefaultStateIsClosed) {
    EXPECT_EQ(channel_->state(), ChannelState::Closed);
}

TEST_F(SerialChannelTest, Construct_DefaultNotOpen) {
    EXPECT_FALSE(channel_->isOpen());
}

// Configuration
TEST_F(SerialChannelTest, SetConfig_ValidConfig_NoCrash) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    cfg.baudRate = 9600;
    cfg.dataBits = 8;
    cfg.stopBits = 1;
    cfg.parity = QSerialPort::NoParity;
    cfg.flowControl = QSerialPort::NoFlowControl;

    EXPECT_NO_FATAL_FAILURE(channel_->setConfig(cfg));
}

TEST_F(SerialChannelTest, SetConfig_ChangeBaudRate_NoCrash) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM2");
    cfg.baudRate = 115200;

    EXPECT_NO_FATAL_FAILURE(channel_->setConfig(cfg));
}

// DTR / RTS control (should not crash even without open port)
TEST_F(SerialChannelTest, DtrControl_NoCrash) {
    EXPECT_NO_FATAL_FAILURE(channel_->setDtr(true));
    EXPECT_NO_FATAL_FAILURE(channel_->setDtr(false));
}

TEST_F(SerialChannelTest, RtsControl_NoCrash) {
    EXPECT_NO_FATAL_FAILURE(channel_->setRts(true));
    EXPECT_NO_FATAL_FAILURE(channel_->setRts(false));
}

// Close with no open channel
TEST_F(SerialChannelTest, Close_FromClosedState_NoCrash) {
    EXPECT_NO_FATAL_FAILURE(channel_->close());
    EXPECT_EQ(channel_->state(), ChannelState::Closed);
}

// Timeouts
TEST_F(SerialChannelTest, DefaultTimeouts_HaveExpectedValues) {
    Timeouts t = channel_->timeouts();
    EXPECT_GT(t.readMs, 0);
    EXPECT_GT(t.writeMs, 0);
}

TEST_F(SerialChannelTest, SetTimeouts_CustomValues_Persist) {
    Timeouts custom;
    custom.readMs = 200;
    custom.writeMs = 300;
    channel_->setTimeouts(custom);

    Timeouts retrieved = channel_->timeouts();
    EXPECT_EQ(retrieved.readMs, 200);
    EXPECT_EQ(retrieved.writeMs, 300);
}

// Stats
TEST_F(SerialChannelTest, Stats_InitialZero) {
    ChannelStats s = channel_->stats();
    EXPECT_EQ(s.bytesTx, 0);
    EXPECT_EQ(s.bytesRx, 0);
}

// SerialConfig validation
TEST_F(SerialChannelTest, SerialConfig_InvalidBaudRate_ReturnsError) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    cfg.baudRate = 99999;

    QString error;
    EXPECT_FALSE(cfg.isValid(&error));
    EXPECT_FALSE(error.isEmpty());
}

TEST_F(SerialChannelTest, SerialConfig_InvalidDataBits_ReturnsError) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    cfg.baudRate = 9600;
    cfg.dataBits = 9;

    QString error;
    EXPECT_FALSE(cfg.isValid(&error));
    EXPECT_FALSE(error.isEmpty());
}

TEST_F(SerialChannelTest, SerialConfig_EmptyPortName_ReturnsError) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("   ");
    cfg.baudRate = 9600;

    QString error;
    EXPECT_FALSE(cfg.isValid(&error));
    EXPECT_FALSE(error.isEmpty());
}

TEST_F(SerialChannelTest, SerialConfig_ValidConfig_ReturnsTrue) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    cfg.baudRate = 115200;
    cfg.dataBits = 8;
    cfg.stopBits = 1;

    QString error;
    EXPECT_TRUE(cfg.isValid(&error));
    EXPECT_TRUE(error.isEmpty());
    EXPECT_TRUE(cfg.isValid(nullptr));
}

TEST_F(SerialChannelTest, SerialConfig_OneAndHalfStopBits_ConsistentWithAndWithoutErrorOut) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    cfg.baudRate = 9600;
    cfg.dataBits = 8;
    cfg.stopBits = 3; // QSerialPort::OneAndHalfStop

    QString error;
    EXPECT_TRUE(cfg.isValid(&error));
    EXPECT_TRUE(error.isEmpty());
    EXPECT_TRUE(cfg.isValid(nullptr));
}

TEST_F(SerialChannelTest, SerialConfig_InvalidStopBits_ConsistentWithAndWithoutErrorOut) {
    SerialConfig cfg;
    cfg.portName = QStringLiteral("COM1");
    cfg.baudRate = 9600;
    cfg.dataBits = 8;
    cfg.stopBits = 4;

    QString error;
    EXPECT_FALSE(cfg.isValid(&error));
    EXPECT_FALSE(error.isEmpty());
    EXPECT_FALSE(cfg.isValid(nullptr));
}

TEST_F(SerialChannelTest, Write_WhenClosed_ReturnsFalseNoCrash) {
    const QByteArray data("modbus_rtu_frame");
    EXPECT_FALSE(channel_->write(data));
}

class TestableSerialChannel : public SerialChannel {
public:
    using SerialChannel::isWritable;
    using SerialChannel::onErrorOccurred;
    using SerialChannel::setState;
};

TEST_F(SerialChannelTest, ErrorState_IsNotWritableAndRejectsWrite) {
    TestableSerialChannel channel;
    channel.setState(ChannelState::Error);
    EXPECT_FALSE(channel.isWritable());
    EXPECT_FALSE(channel.write(QByteArrayLiteral("rtu")));
}

TEST_F(SerialChannelTest, SerialConfig_InvalidParityAndFlowControl_ConsistentWithAndWithoutErrorOut) {
    SerialConfig badParity;
    badParity.portName = QStringLiteral("COM1");
    badParity.parity = static_cast<QSerialPort::Parity>(99);
    QString err;
    EXPECT_FALSE(badParity.isValid(&err));
    EXPECT_FALSE(err.isEmpty());
    EXPECT_FALSE(badParity.isValid(nullptr));

    SerialConfig badFlow;
    badFlow.portName = QStringLiteral("COM1");
    badFlow.flowControl = static_cast<QSerialPort::FlowControl>(99);
    err.clear();
    EXPECT_FALSE(badFlow.isValid(&err));
    EXPECT_FALSE(err.isEmpty());
    EXPECT_FALSE(badFlow.isValid(nullptr));
}

TEST_F(SerialChannelTest, SetSerialControl_WhenClosed_ReturnsFalse) {
    EXPECT_FALSE(channel_->setSerialControl(SerialSignal::Dtr, true));
    EXPECT_FALSE(channel_->setSerialControl(SerialSignal::Rts, true));
}

TEST_F(SerialChannelTest, SerialParameterMappings_RoundtripAndDisplaySnapshots) {
    for (const auto parity : {QSerialPort::NoParity, QSerialPort::EvenParity,
                              QSerialPort::OddParity, QSerialPort::SpaceParity,
                              QSerialPort::MarkParity}) {
        EXPECT_TRUE(isValidParity(parity));
        EXPECT_EQ(parityFromInt(static_cast<int>(parity)), parity);
        EXPECT_EQ(parityFromKey(QString::fromLatin1(parityToKey(parity))), parity);
    }
    EXPECT_EQ(parityToShortChar(QSerialPort::NoParity), QLatin1Char('N'));
    EXPECT_EQ(parityToShortChar(QSerialPort::EvenParity), QLatin1Char('E'));
    EXPECT_EQ(parityToShortChar(QSerialPort::OddParity), QLatin1Char('O'));
    EXPECT_EQ(parityToShortChar(QSerialPort::SpaceParity), QLatin1Char('S'));
    EXPECT_EQ(parityToShortChar(QSerialPort::MarkParity), QLatin1Char('M'));
    EXPECT_EQ(parityFromInt(999), QSerialPort::NoParity);

    EXPECT_EQ(stopBitsFromString(QStringLiteral("1")), QSerialPort::OneStop);
    EXPECT_EQ(stopBitsFromString(QStringLiteral("1.5")), QSerialPort::OneAndHalfStop);
    EXPECT_EQ(stopBitsFromString(QStringLiteral("2")), QSerialPort::TwoStop);
    EXPECT_EQ(stopBitsToString(QSerialPort::OneStop), QStringLiteral("1"));
    EXPECT_EQ(stopBitsToString(QSerialPort::OneAndHalfStop), QStringLiteral("1.5"));
    EXPECT_EQ(stopBitsToString(QSerialPort::TwoStop), QStringLiteral("2"));

    for (const auto flow : {QSerialPort::NoFlowControl, QSerialPort::HardwareControl, QSerialPort::SoftwareControl}) {
        EXPECT_TRUE(isValidFlowControl(flow));
        EXPECT_EQ(flowControlFromKey(QString::fromLatin1(flowControlToKey(flow))), flow);
    }
    EXPECT_EQ(flowControlToDisplayString(QSerialPort::NoFlowControl), QStringLiteral("None"));
    EXPECT_EQ(flowControlToDisplayString(QSerialPort::HardwareControl), QStringLiteral("RTS/CTS"));
    EXPECT_EQ(flowControlToDisplayString(QSerialPort::SoftwareControl), QStringLiteral("XON/XOFF"));
}

TEST_F(SerialChannelTest, MapSerialError_DistinguishesFatalAndTransientCodes) {
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::NoError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::None);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::PermissionError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::PermissionDenied);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::DeviceNotFoundError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::PortNotFound);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::ResourceError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::ConnectionReset);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::ReadError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::ReadFailed);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::WriteError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::WriteFailed);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::TimeoutError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::Timeout);
    EXPECT_EQ(SerialChannel::mapSerialError(QSerialPort::OpenError, QStringLiteral("COM1"), {}).code,
              ChannelErrorCode::ConnectionFailed);
}

TEST_F(SerialChannelTest, OnErrorOccurred_TimeoutStaysOpen_ResourceErrorTransitionsToError) {
    TestableSerialChannel channel;
    QVector<ChannelError> errors;
    channel.setErrorHandler([&](const ChannelError& err) { errors.append(err); });

    // NotOpenError while Closed is ignored.
    channel.setState(ChannelState::Closed);
    channel.onErrorOccurred(QSerialPort::NotOpenError);
    EXPECT_EQ(channel.state(), ChannelState::Closed);
    EXPECT_TRUE(errors.isEmpty());

    // TimeoutError is transient and must not drop an open channel.
    channel.setState(ChannelState::Open);
    channel.onErrorOccurred(QSerialPort::TimeoutError);
    EXPECT_EQ(channel.state(), ChannelState::Open);
    ASSERT_EQ(errors.size(), 1);
    EXPECT_EQ(errors.last().code, ChannelErrorCode::Timeout);

    // ResourceError (e.g. USB unplug) is fatal and maps to ConnectionReset.
    channel.onErrorOccurred(QSerialPort::ResourceError);
    EXPECT_EQ(channel.state(), ChannelState::Error);
    ASSERT_EQ(errors.size(), 2);
    EXPECT_EQ(errors.last().code, ChannelErrorCode::ConnectionReset);
}

} // namespace
