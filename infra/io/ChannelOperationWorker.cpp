// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ChannelOperationWorker.h"
#include "TcpChannel.h"
#include "SerialChannel.h"
#include "UdpChannel.h"
#include <QMetaObject>
#include <QMetaType>

namespace io {

ChannelOperationWorker::ChannelOperationWorker(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<io::ChannelState>("io::ChannelState");
    qRegisterMetaType<io::ChannelErrorCode>("io::ChannelErrorCode");
}

ChannelOperationWorker::~ChannelOperationWorker()
{
    cleanupChannel();
}

void ChannelOperationWorker::openTcp(const QString& ip, int port, quint64 generation)
{
    auto tcp = std::make_shared<TcpChannel>();
    tcp->setEndpoint(ip, port);
    openChannelWith(QString("%1:%2").arg(ip).arg(port),
                    generation,
                    std::move(tcp),
                    QStringLiteral("Failed to open TCP connection"));
}

void ChannelOperationWorker::openSerial(const SerialConfig& config, quint64 generation)
{
    auto serial = std::make_shared<SerialChannel>();
    serial->setConfig(config);
    openChannelWith(config.portName,
                    generation,
                    std::move(serial),
                    QStringLiteral("Failed to open serial port"));
}

void ChannelOperationWorker::openUdp(const QString& localIp, int localPort,
                                      const QString& remoteIp, int remotePort,
                                      quint64 generation)
{
    auto udp = std::make_shared<UdpChannel>();
    udp->setBindEndpoint(localIp, localPort);
    udp->setRemotePeer(remoteIp, remotePort);
    udp->setDatagramMonitor([this](bool isTx, const QByteArray& data, const QString& peerLabel) {
        emit peerMonitor(isTx, data, peerLabel);
    });
    std::weak_ptr<UdpChannel> weakUdp = udp;
    openChannelWith(QString("UDP %1:%2").arg(localIp).arg(localPort),
                    generation,
                    std::move(udp),
                    QStringLiteral("Failed to open UDP channel"));
    udpChannel_ = weakUdp;
}

void ChannelOperationWorker::setUdpRemotePeer(const QString& remoteIp, int remotePort)
{
    if (const auto udp = udpChannel_.lock()) {
        udp->setRemotePeer(remoteIp, remotePort);
    }
}

void ChannelOperationWorker::openChannelWith(const QString& deviceHint,
                                             quint64 generation,
                                             std::shared_ptr<IChannel> channel,
                                             const QString& fallbackError)
{
    cleanupChannel();
    channelGeneration_ = generation;
    deviceHint_ = deviceHint;
    channel_ = std::move(channel);

    setupChannel();

    if (!channel_->open() && channel_->state() != ChannelState::Error) {
        // Channel implementations are expected to enter Error on open() failure;
        // emit fallback error + Error state only if a channel returned false without doing so.
        emitError(io::ChannelErrorCode::ConnectionFailed, fallbackError);
        emit stateChanged(ChannelState::Error, channelGeneration_);
    }
}

void ChannelOperationWorker::close()
{
    if (channel_) {
        channel_->close();
    }
}

void ChannelOperationWorker::write(const QByteArray& data)
{
    if (channel_ && channel_->isOpen()) {
        if (!channel_->write(data) && channel_->state() != ChannelState::Error) {
            emitError(io::ChannelErrorCode::WriteFailed, "Write failed");
        }
    } else {
        emitError(io::ChannelErrorCode::Unknown, "Channel not open");
    }
}

void ChannelOperationWorker::setDtr(bool set)
{
    if (channel_) {
        channel_->setSerialControl(io::SerialSignal::Dtr, set);
    }
}

void ChannelOperationWorker::setRts(bool set)
{
    if (channel_) {
        channel_->setSerialControl(io::SerialSignal::Rts, set);
    }
}

void ChannelOperationWorker::setupChannel()
{
    if (!channel_) return;

    channel_->setErrorHandler([this](const ChannelError& err) {
        emitError(err.code, err.message);
    });

    if (channel_->kind() != ChannelKind::Udp) {
        channel_->setMonitor([this](bool isTx, const QByteArray& data) {
            emit monitor(isTx, data);
        });
    }

    stateHandlerId_ = channel_->addStateHandler([this](ChannelState state) {
        emit stateChanged(state, channelGeneration_);
    });
}

void ChannelOperationWorker::cleanupChannel()
{
    if (const auto udp = udpChannel_.lock()) {
        udp->setDatagramMonitor(nullptr);
    }
    udpChannel_.reset();
    if (channel_) {
        // Order matters: removeStateHandler() BEFORE close(). close()
        // synchronously fires Closing/Closed through the state handlers;
        // with the handler still attached, a torn-down channel would emit
        // stateChanged with the OLD generation after the new
        // open*() has already bumped channelGeneration_, letting stale
        // events race the fresh connect attempt on the consumer side.
        channel_->removeStateHandler(stateHandlerId_);
        stateHandlerId_ = 0;
        channel_->close();
        channel_->setReadHandler(nullptr);
        channel_->setErrorHandler(nullptr);
        channel_->setMonitor(nullptr);
        channel_.reset();
    }
    deviceHint_.clear();
}

void ChannelOperationWorker::emitError(io::ChannelErrorCode code, const QString& error)
{
    emit errorOccurred(deviceHint_, code, error);
}

} // namespace io
