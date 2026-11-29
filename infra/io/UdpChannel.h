// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "ChannelBase.h"
#include <QUdpSocket>
#include <QHostAddress>
#include <functional>

namespace io {

class UdpChannel : public ChannelBase {
public:
    using DatagramMonitor = std::function<void(bool isTx, const QByteArray& data, const QString& peerLabel)>;

    UdpChannel();
    ~UdpChannel() noexcept override;

    ChannelKind kind() const override { return ChannelKind::Udp; }
    bool open() override;
    void moveToThread(QThread* thread) override;
    void close() override;
    bool write(QByteArrayView data) override;

    void setBindEndpoint(const QString& localIp, int localPort);
    void setRemotePeer(const QString& remoteIp, int remotePort);
    void setDatagramMonitor(DatagramMonitor monitor);

private:
    [[nodiscard]] bool hasRemotePeer() const noexcept {
        return remotePort_ != 0 && !remoteAddress_.isNull();
    }
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);
    void onStateChanged(QAbstractSocket::SocketState state);

    QUdpSocket socket_;
    QHostAddress localAddress_;
    quint16 localPort_ = 0;
    QHostAddress remoteAddress_;
    quint16 remotePort_ = 0;
    DatagramMonitor datagramMonitor_;
};

} // namespace io
