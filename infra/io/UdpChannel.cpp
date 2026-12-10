// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "UdpChannel.h"
#include "core/Config.h"
#include <QThread>
#include <QMetaObject>
#include <spdlog/spdlog.h>

namespace io {

namespace {

QString formatPeerEndpoint(const QHostAddress& address, quint16 port)
{
    if (address.isNull() || port == 0) {
        return {};
    }
    return QStringLiteral("%1:%2").arg(address.toString()).arg(port);
}

} // namespace

UdpChannel::UdpChannel()
{
    // Functor-based connect with an explicit connection type requires a context
    // QObject (5-arg overload). UdpChannel itself is not a QObject, so the
    // signal sender is passed as the context. Because the sender lives on the
    // IO thread (after moveToThread), Qt::QueuedConnection guarantees the
    // functor executes on the IO thread regardless of which thread emits.
    QObject::connect(&socket_, &QUdpSocket::readyRead, &socket_, [this]() {
        onReadyRead();
    }, Qt::QueuedConnection);
    QObject::connect(&socket_, &QUdpSocket::errorOccurred, &socket_, [this](QAbstractSocket::SocketError error) {
        onSocketError(error);
    }, Qt::QueuedConnection);
    QObject::connect(&socket_, &QUdpSocket::stateChanged, &socket_, [this](QAbstractSocket::SocketState state) {
        onStateChanged(state);
    }, Qt::QueuedConnection);
}

UdpChannel::~UdpChannel()
{
    assertOwnerThreadForDestruction("UdpChannel");
    close();
}

void UdpChannel::setBindEndpoint(const QString& localIp, int localPort)
{
    localAddress_ = QHostAddress(localIp);
    localPort_ = static_cast<quint16>(localPort);
}

void UdpChannel::setRemotePeer(const QString& remoteIp, int remotePort)
{
    const QString trimmedIp = remoteIp.trimmed();
    bool queued = false;
    if (marshalToOwner(socket_, [this, trimmedIp, remotePort]() {
            this->setRemotePeer(trimmedIp, remotePort);
        }, &queued)) {
        return;
    }

    if (trimmedIp.isEmpty() || remotePort < ::config::Network::kMinTcpPort || remotePort > ::config::Network::kMaxTcpPort) {
        remoteAddress_.clear();
        remotePort_ = 0;
        return;
    }
    const QHostAddress parsed(trimmedIp);
    if (parsed.isNull()
        || parsed == QHostAddress::Any
        || parsed == QHostAddress::AnyIPv4
        || parsed == QHostAddress::AnyIPv6) {
        remoteAddress_.clear();
        remotePort_ = 0;
        return;
    }
    remoteAddress_ = parsed;
    remotePort_ = static_cast<quint16>(remotePort);
}

void UdpChannel::setDatagramMonitor(DatagramMonitor monitor)
{
    datagramMonitor_ = std::move(monitor);
}

bool UdpChannel::open()
{
    bool queued = false;
    if (marshalToOwner(socket_, [this]() {
            open();
        }, &queued)) {
        return queued;
    }

    if (socket_.state() == QAbstractSocket::BoundState) {
        if (state() == ChannelState::Open) {
            return true;
        }
        socket_.abort();
    }

    transitionTo(ChannelState::Opening);
    socket_.abort();

    if (!socket_.bind(localAddress_, localPort_, QUdpSocket::ShareAddress)) {
        const QString err = socket_.errorString().isEmpty()
            ? QStringLiteral("UDP bind failed")
            : socket_.errorString();
        SPDLOG_ERROR("UdpChannel: bind failed {}:{} error={}",
                      localAddress_.toString().toStdString(),
                      localPort_,
                      err.toStdString());
        transitionTo(ChannelState::Error);
        emitError(ChannelErrorCode::ConnectionFailed, err);
        return false;
    }

    transitionTo(ChannelState::Open);
    return true;
}

void UdpChannel::moveToThread(QThread* thread)
{
    ChannelBase::moveToThread(thread);
    socket_.moveToThread(thread);
}

void UdpChannel::close()
{
    bool queued = false;
    if (marshalToOwner(socket_, [this]() {
            this->close();
        }, &queued)) {
        if (!queued) {
            if (state() != ChannelState::Closed) {
                transitionTo(ChannelState::Closing);
                transitionTo(ChannelState::Closed);
            }
        }
        return;
    }

    if (state() == ChannelState::Closed &&
        socket_.state() == QAbstractSocket::UnconnectedState) {
        return;
    }

    transitionTo(ChannelState::Closing);
    socket_.close();
    transitionTo(ChannelState::Closed);
}

bool UdpChannel::write(QByteArrayView data)
{
    QByteArray dataCopy(data.data(), data.size());
    bool queued = false;
    if (marshalToOwner(socket_, [this, dataCopy]() {
            write(dataCopy);
        }, &queued)) {
        return queued;
    }

    if (state() != ChannelState::Open || socket_.state() != QAbstractSocket::BoundState) {
        return false;
    }

    if (dataCopy.isEmpty()) {
        return true;
    }

    if (!hasRemotePeer()) {
        SPDLOG_WARN("UdpChannel: write rejected because remote peer is not configured");
        emitError(ChannelErrorCode::WriteFailed,
                  QStringLiteral("UDP remote peer is not configured"));
        return false;
    }
    const qint64 sent = socket_.writeDatagram(dataCopy, remoteAddress_, remotePort_);

    if (sent < 0) {
        SPDLOG_ERROR("UdpChannel: writeDatagram failed error={}",
                      socket_.errorString().toStdString());
        return false;
    }

    emitMonitor(true, dataCopy);
    if (datagramMonitor_) {
        datagramMonitor_(true, dataCopy, formatPeerEndpoint(remoteAddress_, remotePort_));
    }
    addTx(dataCopy.size());
    return true;
}

void UdpChannel::onReadyRead()
{
    while (socket_.hasPendingDatagrams()) {
        const qint64 size = socket_.pendingDatagramSize();
        if (size < 0) {
            break;
        }
        if (size == 0) {
            socket_.readDatagram(nullptr, 0);
            continue;
        }

        QByteArray buffer(static_cast<qsizetype>(size), Qt::Uninitialized);
        QHostAddress senderAddr;
        quint16 senderPort = 0;
        const qint64 read = socket_.readDatagram(buffer.data(), size, &senderAddr, &senderPort);
        if (read < 0) {
            break;
        }
        if (read == 0) {
            continue;
        }

        buffer.resize(static_cast<qsizetype>(read));

        if (hasRemotePeer()) {
            const bool broadcastTarget = remoteAddress_.isBroadcast() ||
                                         remoteAddress_ == QHostAddress::Broadcast;
            if (broadcastTarget) {
                if (senderPort != remotePort_) {
                    continue;
                }
            } else if (!senderAddr.isEqual(remoteAddress_, QHostAddress::TolerantConversion) ||
                       senderPort != remotePort_) {
                continue;
            }
        }

        emitMonitor(false, buffer);
        if (datagramMonitor_) {
            datagramMonitor_(false, buffer, formatPeerEndpoint(senderAddr, senderPort));
        }
        addRx(buffer.size());
        emitRead(buffer);
    }
}

void UdpChannel::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    if (state() == ChannelState::Closing) return;

    const QString err = socket_.errorString().isEmpty()
        ? QStringLiteral("UDP socket error")
        : socket_.errorString();
    SPDLOG_ERROR("UdpChannel: socket error {}", err.toStdString());
    transitionTo(ChannelState::Error);
    emitError(ChannelErrorCode::ConnectionFailed, err);
}

void UdpChannel::onStateChanged(QAbstractSocket::SocketState socketState)
{
    if (state() == ChannelState::Closing ||
        socketState != socket_.state() ||
        state() == ChannelState::Error) {
        return;
    }

    switch (socketState) {
    case QAbstractSocket::UnconnectedState:
        transitionTo(ChannelState::Closed);
        break;
    case QAbstractSocket::BoundState:
        transitionTo(ChannelState::Open);
        break;
    default:
        break;
    }
}

} // namespace io
