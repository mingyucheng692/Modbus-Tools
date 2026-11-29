// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QMetaObject>
#include <QSignalSpy>
#include <QThread>
#include <QUdpSocket>

#include <functional>
#include <memory>

#include "common/ThreadGuard.h"
#include "infra/io/ChannelOperationWorker.h"
#include "infra/io/UdpChannel.h"

using namespace io;

namespace {

class UdpSignalRelay : public QObject {
    Q_OBJECT
public:
    void attach(UdpChannel& channel) {
        channel_ = &channel;
        stateId_ = channel.addStateHandler([this](ChannelState s) {
            emit stateChanged(s);
        });
        channel.setErrorHandler([this](const ChannelError& err) {
            emit errorOccurred(err.code, err.message);
        });
        channel.setReadHandler([this](QByteArrayView data) {
            emit dataReceived(QByteArray(data.data(), data.size()));
        });
        channel.setMonitor([this](bool isTx, const QByteArray& data) {
            emit monitored(isTx, data);
        });
    }

    void detach() {
        if (!channel_) {
            return;
        }
        channel_->removeStateHandler(stateId_);
        stateId_ = 0;
        channel_->setErrorHandler(nullptr);
        channel_->setReadHandler(nullptr);
        channel_->setMonitor(nullptr);
        channel_ = nullptr;
    }

    ~UdpSignalRelay() override {
        detach();
    }

signals:
    void stateChanged(io::ChannelState state);
    void errorOccurred(io::ChannelErrorCode code, const QString& message);
    void dataReceived(const QByteArray& data);
    void monitored(bool isTx, const QByteArray& data);

private:
    UdpChannel* channel_ = nullptr;
    IChannel::HandlerId stateId_ = 0;
};

bool waitUntil(const std::function<bool()>& pred, int timeoutMs = 2000) {
    if (pred()) {
        return true;
    }
    QElapsedTimer timer;
    timer.start();
    while (!pred()) {
        if (timer.elapsed() >= timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

TEST(UdpChannelTest, BindConflict_EntersErrorStateAndEmitsError) {
    QUdpSocket blocker;
    ASSERT_TRUE(blocker.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
    const quint16 occupiedPort = blocker.localPort();

    UdpChannel channel;
    UdpSignalRelay relay;
    relay.attach(channel);
    QSignalSpy errorSpy(&relay, &UdpSignalRelay::errorOccurred);
    QSignalSpy stateSpy(&relay, &UdpSignalRelay::stateChanged);

    channel.setBindEndpoint(QStringLiteral("127.0.0.1"), static_cast<int>(occupiedPort));
    EXPECT_FALSE(channel.open());
    EXPECT_EQ(channel.state(), ChannelState::Error);
    EXPECT_GE(errorSpy.count(), 1);

    // Sticky Error must survive queued UnconnectedState notifications.
    waitUntil([]() { return false; }, 40);
    EXPECT_EQ(channel.state(), ChannelState::Error);
    ASSERT_GE(stateSpy.count(), 1);
    EXPECT_EQ(stateSpy.last().at(0).value<ChannelState>(), ChannelState::Error);
}

TEST(UdpChannelTest, Write_WithoutRemotePeer_ReturnsFalseAndEmitsWriteFailed) {
    UdpChannel channel;
    UdpSignalRelay relay;
    relay.attach(channel);
    QSignalSpy errorSpy(&relay, &UdpSignalRelay::errorOccurred);
    QSignalSpy readSpy(&relay, &UdpSignalRelay::dataReceived);

    channel.setBindEndpoint(QStringLiteral("127.0.0.1"), 0);
    ASSERT_TRUE(channel.open());

    EXPECT_FALSE(channel.write(QByteArrayLiteral("no-peer")));
    ASSERT_EQ(errorSpy.count(), 1);
    EXPECT_EQ(errorSpy.at(0).at(0).value<ChannelErrorCode>(), ChannelErrorCode::WriteFailed);

    waitUntil([]() { return false; }, 40);
    EXPECT_EQ(readSpy.count(), 0);
}

TEST(UdpChannelTest, Loopback_ZeroByteDatagramDoesNotHangAndFiltersRoguePeer) {
    QUdpSocket peer;
    ASSERT_TRUE(peer.bind(QHostAddress::LocalHost, 0));

    QUdpSocket rogue;
    ASSERT_TRUE(rogue.bind(QHostAddress::LocalHost, 0));

    UdpChannel channel;
    UdpSignalRelay relay;
    relay.attach(channel);
    QSignalSpy readSpy(&relay, &UdpSignalRelay::dataReceived);

    // Discover an ephemeral port via QUdpSocket first? Wait: UdpChannel binds port 0,
    // so send from channel -> peer to learn channel's ephemeral port cleanly.
    channel.setBindEndpoint(QStringLiteral("127.0.0.1"), 0);
    channel.setRemotePeer(QStringLiteral("127.0.0.1"), static_cast<int>(peer.localPort()));
    ASSERT_TRUE(channel.open());

    QHostAddress channelAddr;
    quint16 channelPort = 0;
    const QByteArray probe = QByteArrayLiteral("ping-udp");
    ASSERT_TRUE(channel.write(probe));
    ASSERT_TRUE(waitUntil([&peer]() { return peer.hasPendingDatagrams(); }));

    QByteArray peerRecv(static_cast<qsizetype>(peer.pendingDatagramSize()), Qt::Uninitialized);
    const qint64 readLen = peer.readDatagram(peerRecv.data(), peerRecv.size(), &channelAddr, &channelPort);
    ASSERT_EQ(readLen, probe.size());
    EXPECT_EQ(peerRecv, probe);
    EXPECT_EQ(channel.stats().bytesTx, static_cast<quint64>(probe.size()));

    // Rogue sender on another port must be filtered out.
    rogue.writeDatagram(QByteArrayLiteral("rogue"), QHostAddress::LocalHost, channelPort);
    waitUntil([]() { return false; }, 30);
    EXPECT_EQ(readSpy.count(), 0);

    // 0-byte datagram must be dequeued without wedging onReadyRead(), allowing
    // subsequent payload delivery.
    peer.writeDatagram(QByteArray(), QHostAddress::LocalHost, channelPort);
    const QByteArray reply = QByteArrayLiteral("pong-udp");
    peer.writeDatagram(reply, QHostAddress::LocalHost, channelPort);

    ASSERT_TRUE(waitUntil([&readSpy]() { return readSpy.count() >= 1; }));
    EXPECT_EQ(readSpy.count(), 1);
    EXPECT_EQ(readSpy.at(0).at(0).toByteArray(), reply);
    EXPECT_EQ(channel.stats().bytesRx, static_cast<quint64>(reply.size()));
}

TEST(UdpChannelTest, BroadcastTarget_AcceptsUnicastReplyOnRemotePort) {
    QUdpSocket responder;
    ASSERT_TRUE(responder.bind(QHostAddress::LocalHost, 0));

    QUdpSocket probeReceiver;
    ASSERT_TRUE(probeReceiver.bind(QHostAddress::LocalHost, 0));

    UdpChannel channel;
    UdpSignalRelay relay;
    relay.attach(channel);
    QSignalSpy readSpy(&relay, &UdpSignalRelay::dataReceived);

    // Discover the ephemeral local port bound by channel via a temporary loopback send.
    channel.setBindEndpoint(QStringLiteral("127.0.0.1"), 0);
    channel.setRemotePeer(QStringLiteral("127.0.0.1"), static_cast<int>(probeReceiver.localPort()));
    ASSERT_TRUE(channel.open());
    ASSERT_TRUE(channel.write(QByteArrayLiteral("hi")));
    ASSERT_TRUE(waitUntil([&probeReceiver]() { return probeReceiver.hasPendingDatagrams(); }));
    QHostAddress boundAddr;
    quint16 boundPort = 0;
    QByteArray tmp(static_cast<qsizetype>(probeReceiver.pendingDatagramSize()), Qt::Uninitialized);
    probeReceiver.readDatagram(tmp.data(), tmp.size(), &boundAddr, &boundPort);

    // Switch remote peer to broadcast address at responder's port. Unicast reply
    // from 127.0.0.1:<responderPort> must be delivered rather than filtered.
    channel.setRemotePeer(QStringLiteral("255.255.255.255"), static_cast<int>(responder.localPort()));
    const QByteArray bcastReply = QByteArrayLiteral("bcast-ack");
    responder.writeDatagram(bcastReply, QHostAddress::LocalHost, boundPort);

    ASSERT_TRUE(waitUntil([&readSpy]() { return readSpy.count() >= 1; }));
    EXPECT_EQ(readSpy.at(0).at(0).toByteArray(), bcastReply);
}

TEST(UdpChannelTest, SetRemotePeer_HotUpdateViaWorkerSerialQueueRoutesAndRejectsInvalid) {
    QUdpSocket peerA;
    QUdpSocket peerB;
    ASSERT_TRUE(peerA.bind(QHostAddress::LocalHost, 0));
    ASSERT_TRUE(peerB.bind(QHostAddress::LocalHost, 0));

    auto ioThread = std::shared_ptr<QThread>(
        new QThread(), &core::common::ThreadGuard::releaseThread);
    auto worker = std::shared_ptr<ChannelOperationWorker>(
        new ChannelOperationWorker(),
        [ioThread](ChannelOperationWorker* raw) {
            if (!raw) {
                return;
            }
            if (ioThread && ioThread->isRunning() && QThread::currentThread() != ioThread.get()) {
                QMetaObject::invokeMethod(raw, "close", Qt::BlockingQueuedConnection);
                core::common::ThreadGuard::stopThread(ioThread.get(), 1000);
            }
            delete raw;
        });
    worker->moveToThread(ioThread.get());
    ioThread->start();

    QSignalSpy stateSpy(worker.get(), &ChannelOperationWorker::stateChanged);
    QSignalSpy errorSpy(worker.get(), &ChannelOperationWorker::errorOccurred);

    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "openUdp", Qt::QueuedConnection,
        Q_ARG(QString, QStringLiteral("127.0.0.1")),
        Q_ARG(int, 0),
        Q_ARG(QString, QString()),
        Q_ARG(int, 0),
        Q_ARG(quint64, quint64(1))));
    ASSERT_TRUE(waitUntil([&]() {
        return !stateSpy.isEmpty() && stateSpy.last().at(0).value<ChannelState>() == ChannelState::Open;
    }));

    // Write without configured remote fails cleanly.
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "write", Qt::QueuedConnection,
        Q_ARG(QByteArray, QByteArrayLiteral("unrouted"))));
    ASSERT_TRUE(waitUntil([&]() { return errorSpy.count() >= 1; }));
    EXPECT_EQ(errorSpy.last().at(1).value<ChannelErrorCode>(), ChannelErrorCode::WriteFailed);

    // Queue setUdpRemotePeer then write in order -> peerA receives it cleanly.
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "setUdpRemotePeer", Qt::QueuedConnection,
        Q_ARG(QString, QStringLiteral("127.0.0.1")),
        Q_ARG(int, static_cast<int>(peerA.localPort()))));
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "write", Qt::QueuedConnection,
        Q_ARG(QByteArray, QByteArrayLiteral("hello-a"))));
    ASSERT_TRUE(waitUntil([&peerA]() { return peerA.hasPendingDatagrams(); }));
    QByteArray recvA(static_cast<qsizetype>(peerA.pendingDatagramSize()), Qt::Uninitialized);
    peerA.readDatagram(recvA.data(), recvA.size());
    EXPECT_EQ(recvA, QByteArrayLiteral("hello-a"));

    // Hot-switch to peerB without closing/rebinding.
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "setUdpRemotePeer", Qt::QueuedConnection,
        Q_ARG(QString, QStringLiteral("127.0.0.1")),
        Q_ARG(int, static_cast<int>(peerB.localPort()))));
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "write", Qt::QueuedConnection,
        Q_ARG(QByteArray, QByteArrayLiteral("hello-b"))));
    ASSERT_TRUE(waitUntil([&peerB]() { return peerB.hasPendingDatagrams(); }));
    QByteArray recvB(static_cast<qsizetype>(peerB.pendingDatagramSize()), Qt::Uninitialized);
    peerB.readDatagram(recvB.data(), recvB.size());
    EXPECT_EQ(recvB, QByteArrayLiteral("hello-b"));
    EXPECT_FALSE(peerA.hasPendingDatagrams());

    // Invalid remote clears target and causes subsequent write to emit WriteFailed.
    const int beforeErrors = errorSpy.count();
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "setUdpRemotePeer", Qt::QueuedConnection,
        Q_ARG(QString, QStringLiteral("0.0.0.0")),
        Q_ARG(int, static_cast<int>(peerB.localPort()))));
    ASSERT_TRUE(QMetaObject::invokeMethod(
        worker.get(), "write", Qt::QueuedConnection,
        Q_ARG(QByteArray, QByteArrayLiteral("rejected"))));
    ASSERT_TRUE(waitUntil([&]() { return errorSpy.count() > beforeErrors; }));
    EXPECT_EQ(errorSpy.last().at(1).value<ChannelErrorCode>(), ChannelErrorCode::WriteFailed);
}

} // namespace

#include "UdpChannelTest.moc"
