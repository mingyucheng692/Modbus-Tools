// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "SerialChannel.h"
#include "infra/logging/TraceContext.h"
#include <spdlog/spdlog.h>
#include <QThread>
#include <QMetaObject>

namespace io {

SerialChannel::SerialChannel() {
    QObject::connect(&serial_, &QSerialPort::bytesWritten, &serial_, [this](qint64 bytes) {
        onBytesWritten(bytes);
    }, Qt::QueuedConnection);
    QObject::connect(&serial_, &QSerialPort::readyRead, &serial_, [this]() {
        onReadyRead();
    }, Qt::QueuedConnection);
    QObject::connect(&serial_, &QSerialPort::errorOccurred, &serial_, [this](QSerialPort::SerialPortError error) {
        onErrorOccurred(error);
    }, Qt::QueuedConnection);
}

SerialChannel::~SerialChannel() {
    assertOwnerThreadForDestruction("SerialChannel");
    close();
}

QString SerialChannel::logContext() const {
    return QStringLiteral("port=%1").arg(config_.portName);
}

bool SerialChannel::open() {
    bool queued = false;
    if (marshalToOwner(serial_, [this]() {
            open();
        }, &queued)) {
        return queued;
    }

    logThreadContextOnce("SerialChannel::open", openThreadLoggedFlag());

    if (serial_.isOpen()) {
        if (state() == ChannelState::Open) {
            flushPendingWrites();
            return true;
        }
        serial_.close();
        serial_.clearError();
    }

    resetWriteState();

    QString errorMsg;
    if (!config_.isValid(&errorMsg)) {
        SPDLOG_WARN("SerialChannel: invalid config: {}", errorMsg.toStdString());
        transitionTo(ChannelState::Error);
        emitError(ChannelErrorCode::ConnectionFailed, errorMsg);
        return false;
    }

    transitionTo(ChannelState::Opening);

    const QString portName = config_.portName.trimmed();
    serial_.setPortName(portName);
    serial_.setBaudRate(config_.baudRate);
    serial_.setDataBits(static_cast<QSerialPort::DataBits>(config_.dataBits));
    serial_.setStopBits(static_cast<QSerialPort::StopBits>(config_.stopBits));
    serial_.setParity(config_.parity);
    serial_.setFlowControl(config_.flowControl);
    // Block-oriented reading delegates intra-character (t1.5) inter-frame timing
    // to kernel/UART drivers, minimizing context switches and CPU consumption at high baud rates.

    const bool opened = serial_.open(QIODevice::ReadWrite);
    if (opened) {
        serial_.clear(QSerialPort::Input);
        transitionTo(ChannelState::Open);
        return true;
    } else {
        const auto serialErr = serial_.error();
        const QString rawErr = serial_.errorString();
        serial_.clearError();
        const ChannelError mapped = mapSerialError(serialErr, portName, rawErr);
        SPDLOG_WARN("SerialChannel: open failed port={} baud={} code={} error={}",
                    portName.toStdString(), config_.baudRate,
                    static_cast<int>(serialErr), mapped.message.toStdString());
        transitionTo(ChannelState::Error);
        emitError(mapped.code, mapped.message);
        return false;
    }
}

void SerialChannel::moveToThread(QThread* thread) {
    SPDLOG_DEBUG("SerialChannel: moveToThread current={} target={}",
                              threadToken(serial_.thread()),
                              threadToken(thread));
    ChannelBase::moveToThread(thread);
    serial_.moveToThread(thread);
    moveWriteInfrastructureToThread(thread);
}

void SerialChannel::close() {
    bool queued = false;
    if (marshalToOwner(serial_, [this]() {
            this->close();
        }, &queued)) {
        if (!queued) {
            resetWriteState();
            if (state() != ChannelState::Closed) {
                transitionTo(ChannelState::Closing);
                transitionTo(ChannelState::Closed);
            }
        }
        return;
    }

    resetWriteState();
    disarmWriteTimeout();
    if (state() == ChannelState::Closed && !serial_.isOpen()) {
        return;
    }
    transitionTo(ChannelState::Closing);
    if (serial_.isOpen()) {
        serial_.close();
    }
    transitionTo(ChannelState::Closed);
}

void SerialChannel::setConfig(const SerialConfig& config) {
    config_ = config;
}

bool SerialChannel::setDtr(bool set) {
    bool queued = false;
    if (marshalToOwner(serial_, [this, set]() {
            this->setDtr(set);
        }, &queued)) {
        return queued;
    }
    if (!serial_.isOpen()) {
        return false;
    }
    return serial_.setDataTerminalReady(set);
}

bool SerialChannel::setRts(bool set) {
    bool queued = false;
    if (marshalToOwner(serial_, [this, set]() {
            this->setRts(set);
        }, &queued)) {
        return queued;
    }
    if (!serial_.isOpen()) {
        return false;
    }
    return serial_.setRequestToSend(set);
}

bool SerialChannel::setSerialControl(SerialSignal signal, bool value) {
    switch (signal) {
    case SerialSignal::Dtr: return setDtr(value);
    case SerialSignal::Rts: return setRts(value);
    }
    return false;
}

void SerialChannel::onReadyRead() {
    if (isClosing()) return;

    logThreadContextOnce("SerialChannel::onReadyRead", ioThreadLoggedFlag());

    QByteArray data = serial_.readAll();
    if (!data.isEmpty()) {
        // A batch delivered by the OS driver is treated as contiguous with a unified timestamp.
        SPDLOG_DEBUG("SerialChannel: Received {} bytes", data.size());
        addRx(data.size());
        emitMonitor(false, data);
        emitRead(data);
    }
}

ChannelError SerialChannel::mapSerialError(QSerialPort::SerialPortError error,
                                           const QString& portName,
                                           const QString& rawMessage) {
    QString message = rawMessage.isEmpty() ? QStringLiteral("Serial port error") : rawMessage;
    switch (error) {
    case QSerialPort::NoError:
        return {ChannelErrorCode::None, {}};
    case QSerialPort::PermissionError:
        return {ChannelErrorCode::PermissionDenied,
                QObject::tr("%1 is busy or in use, unable to open").arg(portName)};
    case QSerialPort::DeviceNotFoundError:
        return {ChannelErrorCode::PortNotFound, message};
    case QSerialPort::ResourceError:
        return {ChannelErrorCode::ConnectionReset, message};
    case QSerialPort::ReadError:
        return {ChannelErrorCode::ReadFailed, message};
    case QSerialPort::WriteError:
        return {ChannelErrorCode::WriteFailed, message};
    case QSerialPort::TimeoutError:
        return {ChannelErrorCode::Timeout, message};
    case QSerialPort::OpenError:
    case QSerialPort::UnsupportedOperationError:
    case QSerialPort::NotOpenError:
        return {ChannelErrorCode::ConnectionFailed, message};
    case QSerialPort::UnknownError:
    default:
        return {ChannelErrorCode::Unknown, message};
    }
}

void SerialChannel::onErrorOccurred(QSerialPort::SerialPortError error) {
    if (error == QSerialPort::NoError) {
        return;
    }
    const ChannelState current = state();
    // Ignore stale queued notifications during teardown, terminal Error, or while
    // synchronous open() owns error reporting.
    if (isClosing() || current == ChannelState::Opening || current == ChannelState::Error) {
        return;
    }
    if (error == QSerialPort::NotOpenError && current == ChannelState::Closed) {
        serial_.clearError();
        return;
    }

    const ChannelError mapped = mapSerialError(error, config_.portName, serial_.errorString());
    SPDLOG_WARN("SerialChannel: error trace_id={} code={} port={} message={}",
                 static_cast<unsigned long long>(modbus::trace::currentTraceId),
                 static_cast<int>(error),
                 config_.portName.toStdString(),
                 mapped.message.toStdString());

    // TimeoutError is transient on QSerialPort; clear and report without dropping the session.
    if (error == QSerialPort::TimeoutError) {
        serial_.clearError();
        emitError(mapped.code, mapped.message);
        return;
    }

    resetWriteState();
    disarmWriteTimeout();
    transitionTo(ChannelState::Error);
    onChannelError();
    emitError(mapped.code, mapped.message);
}

void SerialChannel::onChannelError() {
    if (serial_.isOpen()) {
        serial_.close();
    }
    serial_.clearError();
}

}
