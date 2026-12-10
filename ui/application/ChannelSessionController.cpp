// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ChannelSessionController.h"
#include "Config.h"
#include "infra/io/SerialConfig.h"
#include "infra/io/ChannelOperationWorker.h"
#include "infra/io/ServerChannelWorker.h"
#include "core/common/ThreadGuard.h"
#include <spdlog/spdlog.h>
#include <QHostAddress>
#include <QThread>
#include <QTimer>
#include <QMetaObject>

namespace ui::application {

namespace {

bool isValidSessionTransition(io::ChannelState from, io::ChannelState to) noexcept {
    for (const auto& edge : kValidTransitions) {
        if (edge.from == from && edge.to == to) {
            return true;
        }
    }
    return false;
}

SendGuardReason resolveSendGuard(io::ChannelState state,
                                 ChannelRole role,
                                 bool serverHasTargets,
                                 bool serverBroadcastMode,
                                 SendGuardReason udpReason) noexcept {
    if (state == io::ChannelState::Opening) {
        return SendGuardReason::Connecting;
    }
    if (state == io::ChannelState::Closing) {
        return SendGuardReason::Disconnecting;
    }
    if (state != io::ChannelState::Open) {
        return SendGuardReason::Disconnected;
    }
    if (role == ChannelRole::TcpServer && !serverHasTargets) {
        return serverBroadcastMode ? SendGuardReason::NoConnectedClients : SendGuardReason::NoClientSelected;
    }
    if (role == ChannelRole::Udp) {
        return udpReason;
    }
    return SendGuardReason::None;
}

template <typename Worker, typename CloseFn>
void releaseWorkerPair(QObject* receiver,
                       std::shared_ptr<Worker>& worker,
                       std::shared_ptr<QThread>& thread,
                       bool channelIdle,
                       CloseFn closeInThread) {
    if (!worker && !thread) {
        return;
    }
    if (worker && receiver) {
        QObject::disconnect(worker.get(), nullptr, receiver, nullptr);
    }

    auto ownedWorker = std::move(worker);
    auto ownedThread = std::move(thread);

    if (!ownedThread || !ownedThread->isRunning()) {
        ownedWorker.reset();
        ownedThread.reset();
        return;
    }

    if (channelIdle && core::common::ThreadGuard::stopThread(ownedThread.get(), 200)) {
        ownedWorker.reset();
        ownedThread.reset();
        return;
    }

    if (ownedWorker) {
        auto* rawWorker = ownedWorker.get();
        QMetaObject::invokeMethod(
            rawWorker,
            [ownedWorker, ownedThread, closeFn = std::move(closeInThread)]() mutable {
                closeFn(ownedWorker.get());
                ownedWorker.reset();
                // Dropping ownedThread on the IO thread invokes ThreadGuard::releaseThread,
                // which calls quit() and connects finished -> deleteLater().
                ownedThread.reset();
            },
            Qt::QueuedConnection);
        return;
    }

    ownedThread.reset();
}

} // namespace

ChannelSessionController::ChannelSessionController(QObject* parent)
    : QObject(parent)
    , autoSendTimer_(new QTimer(this))
{
    connect(autoSendTimer_, &QTimer::timeout, this, &ChannelSessionController::onAutoSendTimeout);
    updateSnapshot(false);
}

ChannelSessionController::~ChannelSessionController() noexcept {
    // shutdown() may hand the IO threads to the asynchronous release path
    // (queued close on the worker thread), which relies on a pumped event
    // loop to finish. That guarantee is gone once destruction starts — test
    // processes exit right after PASS, the queued closure never runs, and
    // the QThread objects outlive main(), tearing the process down with
    // live threads (the exit-time segfault on macOS). Hold owning
    // references so the thread objects cannot be deleted from under us,
    // then join bounded after shutdown(). Pages that call shutdown()
    // first have already emptied the members; the join is a no-op there.
    const std::shared_ptr<QThread> operationThread = operationThread_;
    const std::shared_ptr<QThread> serverThread = serverThread_;

    shutdown();

    auto joinBounded = [](const std::shared_ptr<QThread>& thread) {
        QThread* const raw = thread.get();
        if (!raw || !raw->isRunning()) {
            return;
        }
        core::common::ThreadGuard::stopThread(raw, 1000);
    };
    joinBounded(operationThread);
    joinBounded(serverThread);
}

void ChannelSessionController::shutdown() {
    if (autoSendTimer_) {
        autoSendTimer_->stop();
    }

    const bool idle = (state_ == io::ChannelState::Closed || state_ == io::ChannelState::Error);
    releaseWorkerPair(this, operationWorker_, operationThread_, idle,
                      [](io::ChannelOperationWorker* w) { w->close(); });
    releaseWorkerPair(this, serverWorker_, serverThread_, idle,
                      [](io::ServerChannelWorker* w) { w->stopServer(); });
}

io::ChannelOperationWorker* ChannelSessionController::ensureOperationWorker() {
    if (!operationWorker_) {
        operationThread_ = std::shared_ptr<QThread>(
            new QThread(), &core::common::ThreadGuard::releaseThread);
        operationWorker_ = std::make_shared<io::ChannelOperationWorker>();
        operationWorker_->moveToThread(operationThread_.get());

        connect(operationWorker_.get(), &io::ChannelOperationWorker::stateChanged,
                this, &ChannelSessionController::onWorkerStateChanged);
        connect(operationWorker_.get(), &io::ChannelOperationWorker::errorOccurred,
                this, &ChannelSessionController::errorOccurred);
        connect(operationWorker_.get(), &io::ChannelOperationWorker::monitor,
                this, &ChannelSessionController::trafficOccurred);
        connect(operationWorker_.get(), &io::ChannelOperationWorker::peerMonitor,
                this, &ChannelSessionController::peerTrafficOccurred);

        operationThread_->start();
    }
    return operationWorker_.get();
}

io::ServerChannelWorker* ChannelSessionController::ensureServerWorker() {
    if (!serverWorker_) {
        serverThread_ = std::shared_ptr<QThread>(
            new QThread(), &core::common::ThreadGuard::releaseThread);
        serverWorker_ = std::make_shared<io::ServerChannelWorker>();
        serverWorker_->moveToThread(serverThread_.get());

        connect(serverWorker_.get(), &io::ServerChannelWorker::stateChanged,
                this, &ChannelSessionController::onWorkerStateChanged);
        connect(serverWorker_.get(), &io::ServerChannelWorker::errorOccurred,
                this, &ChannelSessionController::errorOccurred);
        connect(serverWorker_.get(), &io::ServerChannelWorker::monitorWithClient,
                this, &ChannelSessionController::clientTrafficOccurred);
        connect(serverWorker_.get(), &io::ServerChannelWorker::clientConnected,
                this, &ChannelSessionController::clientConnected);
        connect(serverWorker_.get(), &io::ServerChannelWorker::clientDisconnected,
                this, &ChannelSessionController::clientDisconnected);

        serverThread_->start();
    }
    return serverWorker_.get();
}

quint64 ChannelSessionController::beginOpen(ChannelRole role) {
    if (state_ == io::ChannelState::Opening || state_ == io::ChannelState::Open) {
        closeChannel();
    }
    activeRole_ = role;
    const quint64 gen = ++generation_;
    transitionTo(io::ChannelState::Opening);
    return gen;
}

void ChannelSessionController::dispatchWorkerClose() {
    if (activeRole_ == ChannelRole::TcpServer && serverWorker_) {
        QMetaObject::invokeMethod(serverWorker_.get(), "stopServer", Qt::QueuedConnection);
    } else if (operationWorker_) {
        QMetaObject::invokeMethod(operationWorker_.get(), "close", Qt::QueuedConnection);
    }
}

void ChannelSessionController::dispatchUdpRemotePeer() {
    if (activeRole_ == ChannelRole::Udp
        && (state_ == io::ChannelState::Opening || state_ == io::ChannelState::Open)
        && operationWorker_) {
        QMetaObject::invokeMethod(operationWorker_.get(), "setUdpRemotePeer",
                                  Qt::QueuedConnection,
                                  Q_ARG(QString, udpRemoteIp_),
                                  Q_ARG(int, udpRemotePort_));
    }
}

void ChannelSessionController::stopAutoSendIfNeeded() {
    if (autoSendTimer_ && autoSendTimer_->isActive()) {
        autoSendTimer_->stop();
        emit autoSendStateChanged(false);
    }
}

bool ChannelSessionController::canSendPayload(const QByteArray& data) const noexcept {
    return currentSnapshot_.sendControlsEnabled && !data.isEmpty();
}

SendGuardReason ChannelSessionController::classifyUdpRemote(const QString& remoteIp, int remotePort) noexcept {
    const QString trimmedIp = remoteIp.trimmed();
    if (!trimmedIp.isEmpty()) {
        QHostAddress addr;
        if (!addr.setAddress(trimmedIp)
            || addr.isNull()
            || addr == QHostAddress::Any
            || addr == QHostAddress::AnyIPv4
            || addr == QHostAddress::AnyIPv6) {
            return SendGuardReason::InvalidUdpRemote;
        }
    }
    if (remotePort < 0 || remotePort > ::config::Network::kMaxTcpPort) {
        return SendGuardReason::InvalidUdpRemote;
    }
    if (trimmedIp.isEmpty() || remotePort == 0) {
        return SendGuardReason::MissingUdpRemote;
    }
    return SendGuardReason::None;
}

void ChannelSessionController::openTcp(const QString& host, int port) {
    auto* worker = ensureOperationWorker();
    const quint64 gen = beginOpen(ChannelRole::TcpClient);

    QMetaObject::invokeMethod(worker, "openTcp",
                              Qt::QueuedConnection,
                              Q_ARG(QString, host),
                              Q_ARG(int, port),
                              Q_ARG(quint64, gen));
}

void ChannelSessionController::openUdp(const QString& localIp, int localPort, const QString& remoteIp, int remotePort) {
    auto* worker = ensureOperationWorker();
    udpRemoteReason_ = classifyUdpRemote(remoteIp, remotePort);
    if (udpRemoteReason_ == SendGuardReason::None) {
        udpRemoteIp_ = remoteIp.trimmed();
        udpRemotePort_ = remotePort;
    } else {
        udpRemoteIp_.clear();
        udpRemotePort_ = 0;
    }
    const quint64 gen = beginOpen(ChannelRole::Udp);

    QMetaObject::invokeMethod(worker, "openUdp",
                              Qt::QueuedConnection,
                              Q_ARG(QString, localIp),
                              Q_ARG(int, localPort),
                              Q_ARG(QString, udpRemoteIp_),
                              Q_ARG(int, udpRemotePort_),
                              Q_ARG(quint64, gen));
}

void ChannelSessionController::openSerial(const io::SerialConfig& config) {
    auto* worker = ensureOperationWorker();
    const quint64 gen = beginOpen(ChannelRole::Serial);

    QMetaObject::invokeMethod(worker, "openSerial",
                              Qt::QueuedConnection,
                              Q_ARG(io::SerialConfig, config),
                              Q_ARG(quint64, gen));
}

void ChannelSessionController::openTcpServer(const QString& listenIp, int port, int maxClients) {
    auto* worker = ensureServerWorker();
    const quint64 gen = beginOpen(ChannelRole::TcpServer);

    QMetaObject::invokeMethod(worker, "openTcpServer",
                              Qt::QueuedConnection,
                              Q_ARG(QString, listenIp),
                              Q_ARG(int, port),
                              Q_ARG(int, maxClients),
                              Q_ARG(quint64, gen));
}

void ChannelSessionController::closeChannel() {
    stopAutoSendIfNeeded();

    if (state_ == io::ChannelState::Opening || state_ == io::ChannelState::Open) {
        if (state_ == io::ChannelState::Opening) {
            // Discard any in-flight connection response from an earlier generation.
            ++generation_;
        }
        transitionTo(io::ChannelState::Closing);
        dispatchWorkerClose();
        return;
    }

    if (state_ == io::ChannelState::Error) {
        transitionTo(io::ChannelState::Closed);
    }
}

void ChannelSessionController::write(const QByteArray& data) {
    if (!canSendPayload(data)) {
        return;
    }
    if (activeRole_ == ChannelRole::TcpServer) {
        return; // Server writing requires explicit target(s); handled via writeToClient(s)
    }
    if (operationWorker_) {
        QMetaObject::invokeMethod(operationWorker_.get(), "write",
                                  Qt::QueuedConnection,
                                  Q_ARG(QByteArray, data));
    }
}

void ChannelSessionController::writeToClient(int clientId, const QByteArray& data) {
    if (!canSendPayload(data)) {
        return;
    }
    if (serverWorker_) {
        QMetaObject::invokeMethod(serverWorker_.get(), "writeToClient",
                                  Qt::QueuedConnection,
                                  Q_ARG(int, clientId),
                                  Q_ARG(QByteArray, data));
    }
}

void ChannelSessionController::writeToClients(const QList<int>& clientIds, const QByteArray& data) {
    if (!canSendPayload(data) || clientIds.isEmpty()) {
        return;
    }
    for (int clientId : clientIds) {
        writeToClient(clientId, data);
    }
}

void ChannelSessionController::setServerTargetState(bool hasTargetClients, bool broadcastMode) {
    if (serverHasTargets_ == hasTargetClients && serverBroadcastMode_ == broadcastMode) {
        return;
    }
    serverHasTargets_ = hasTargetClients;
    serverBroadcastMode_ = broadcastMode;
    updateSnapshot(false);

    if (!currentSnapshot_.sendControlsEnabled) {
        stopAutoSendIfNeeded();
    }
}

void ChannelSessionController::updateUdpRemotePeer(const QString& remoteIp, int remotePort, bool allowInvalidate) {
    const SendGuardReason nextReason = classifyUdpRemote(remoteIp, remotePort);
    if (nextReason != SendGuardReason::None) {
        if (!allowInvalidate) {
            return;
        }
        if (udpRemoteReason_ == nextReason && udpRemoteIp_.isEmpty() && udpRemotePort_ == 0) {
            return;
        }
        udpRemoteReason_ = nextReason;
        udpRemoteIp_.clear();
        udpRemotePort_ = 0;
        dispatchUdpRemotePeer();
        if (activeRole_ == ChannelRole::Udp) {
            updateSnapshot(false);
            if (!currentSnapshot_.sendControlsEnabled) {
                stopAutoSendIfNeeded();
            }
        }
        return;
    }

    const QString trimmedIp = remoteIp.trimmed();
    if (udpRemoteReason_ == SendGuardReason::None
        && udpRemoteIp_ == trimmedIp
        && udpRemotePort_ == remotePort) {
        return;
    }
    udpRemoteReason_ = SendGuardReason::None;
    udpRemoteIp_ = trimmedIp;
    udpRemotePort_ = remotePort;
    dispatchUdpRemotePeer();
    if (activeRole_ == ChannelRole::Udp) {
        updateSnapshot(false);
    }
}

void ChannelSessionController::setRole(ChannelRole role) {
    if (activeRole_ != role) {
        activeRole_ = role;
        updateSnapshot(false);
    }
}

void ChannelSessionController::setAutoSend(bool enabled, int intervalMs,
                                          std::function<QByteArray()> dataSupplier,
                                          std::function<void(const QByteArray&)> sendAction) {
    if (dataSupplier) {
        dataSupplier_ = std::move(dataSupplier);
    }
    if (sendAction) {
        sendAction_ = std::move(sendAction);
    }
    if (!enabled) {
        if (autoSendTimer_ && autoSendTimer_->isActive()) {
            autoSendTimer_->stop();
            emit autoSendStateChanged(false);
        }
        return;
    }

    if (!currentSnapshot_.sendControlsEnabled) {
        if (autoSendTimer_ && autoSendTimer_->isActive()) {
            autoSendTimer_->stop();
        }
        emit autoSendStateChanged(false);
        return;
    }

    if (autoSendTimer_) {
        autoSendTimer_->setInterval(intervalMs > 0 ? intervalMs : 1000);
        if (!autoSendTimer_->isActive()) {
            autoSendTimer_->start();
            emit autoSendStateChanged(true);
        }
    }
}

void ChannelSessionController::setAutoSendInterval(int intervalMs) {
    if (autoSendTimer_ && intervalMs > 0) {
        autoSendTimer_->setInterval(intervalMs);
    }
}

bool ChannelSessionController::isAutoSendActive() const {
    return autoSendTimer_ && autoSendTimer_->isActive();
}

void ChannelSessionController::onAutoSendTimeout() {
    if (!currentSnapshot_.sendControlsEnabled) {
        if (autoSendTimer_ && autoSendTimer_->isActive()) {
            autoSendTimer_->stop();
            emit autoSendStateChanged(false);
        }
        return;
    }
    if (dataSupplier_) {
        const QByteArray payload = dataSupplier_();
        if (!payload.isEmpty()) {
            if (sendAction_) {
                sendAction_(payload);
            } else {
                write(payload);
            }
        }
    }
}

void ChannelSessionController::setDtr(bool set) {
    if (activeRole_ == ChannelRole::Serial && operationWorker_) {
        QMetaObject::invokeMethod(operationWorker_.get(), "setDtr",
                                  Qt::QueuedConnection,
                                  Q_ARG(bool, set));
    }
}

void ChannelSessionController::setRts(bool set) {
    if (activeRole_ == ChannelRole::Serial && operationWorker_) {
        QMetaObject::invokeMethod(operationWorker_.get(), "setRts",
                                  Qt::QueuedConnection,
                                  Q_ARG(bool, set));
    }
}

void ChannelSessionController::disconnectClients(const QList<int>& clientIds) {
    if (activeRole_ == ChannelRole::TcpServer && serverWorker_) {
        for (int clientId : clientIds) {
            QMetaObject::invokeMethod(serverWorker_.get(), "closeClient",
                                      Qt::QueuedConnection,
                                      Q_ARG(int, clientId));
        }
    }
}

void ChannelSessionController::disconnectAllClients() {
    if (activeRole_ == ChannelRole::TcpServer && serverWorker_) {
        QMetaObject::invokeMethod(serverWorker_.get(), "disconnectAllClients", Qt::QueuedConnection);
    }
}

void ChannelSessionController::onWorkerStateChanged(io::ChannelState nextState, quint64 generation) {
    if (generation != generation_) {
        return;
    }
    transitionTo(nextState);
}

void ChannelSessionController::refreshSnapshot() {
    updateSnapshot(false);
}

void ChannelSessionController::transitionTo(io::ChannelState nextState) {
    if (nextState == state_) {
        return;
    }
    if (!isValidSessionTransition(state_, nextState)) {
        SPDLOG_WARN("ChannelSessionController: rejected invalid state transition {} -> {}",
                    static_cast<int>(state_),
                    static_cast<int>(nextState));
        return;
    }

    // Mathematical invariant: passive disconnect occurs if and only if the channel
    // was in Open state and directly jumps to Closed or Error (without going through Closing).
    const bool isPassiveDisconnect = (state_ == io::ChannelState::Open)
        && (nextState == io::ChannelState::Closed || nextState == io::ChannelState::Error);

    state_ = nextState;

    if (state_ != io::ChannelState::Open) {
        stopAutoSendIfNeeded();
    }

    updateSnapshot(true);

    if (isPassiveDisconnect) {
        emit unexpectedDisconnectDetected();
    }
}

void ChannelSessionController::updateSnapshot(bool stateChangedFlag) {
    currentSnapshot_.state = state_;
    currentSnapshot_.stateText = formatChannelState(state_, activeRole_);
    currentSnapshot_.stateChanged = stateChangedFlag;
    currentSnapshot_.protocolSelectorEnabled = (state_ == io::ChannelState::Closed || state_ == io::ChannelState::Error);
    currentSnapshot_.serialControlLinesEnabled = (state_ == io::ChannelState::Open && activeRole_ == ChannelRole::Serial);
    currentSnapshot_.sendGuardReason = resolveSendGuard(
        state_, activeRole_, serverHasTargets_, serverBroadcastMode_, udpRemoteReason_);
    currentSnapshot_.sendControlsEnabled = (currentSnapshot_.sendGuardReason == SendGuardReason::None);
    currentSnapshot_.sendDisabledTooltip.clear();

    emit snapshotChanged(currentSnapshot_);
}

QString ChannelSessionController::formatChannelState(io::ChannelState state, ChannelRole role) {
    switch (state) {
    case io::ChannelState::Closed:
        return (role == ChannelRole::TcpServer) ? tr("Stopped") : tr("Disconnected");
    case io::ChannelState::Opening:
        return (role == ChannelRole::TcpServer) ? tr("Starting...") : tr("Connecting...");
    case io::ChannelState::Open:
        if (role == ChannelRole::TcpServer) {
            return tr("Listening");
        }
        if (role == ChannelRole::Udp) {
            return tr("Bound");
        }
        return tr("Connected");
    case io::ChannelState::Closing:
        return (role == ChannelRole::TcpServer) ? tr("Stopping...") : tr("Disconnecting...");
    case io::ChannelState::Error:
        return tr("Error");
    }
    return tr("Unknown");
}

QString ChannelSessionController::formatChannelError(io::ChannelErrorCode code, const QString& detail) {
    QString baseMsg;
    switch (code) {
    case io::ChannelErrorCode::None:
        return detail;
    case io::ChannelErrorCode::ConnectionFailed:
        baseMsg = tr("Connection failed");
        break;
    case io::ChannelErrorCode::Timeout:
        baseMsg = tr("Connection timeout");
        break;
    case io::ChannelErrorCode::WriteFailed:
        baseMsg = tr("Write failed");
        break;
    case io::ChannelErrorCode::ReadFailed:
        baseMsg = tr("Read failed");
        break;
    case io::ChannelErrorCode::PortNotFound:
        baseMsg = tr("Port not found");
        break;
    case io::ChannelErrorCode::PermissionDenied:
        baseMsg = tr("Permission denied");
        break;
    case io::ChannelErrorCode::ConnectionReset:
        baseMsg = tr("Connection reset");
        break;
    case io::ChannelErrorCode::Unknown:
    default:
        baseMsg = tr("Unknown error");
        break;
    }

    if (detail.isEmpty() || detail == baseMsg) {
        return baseMsg;
    }
    return QStringLiteral("%1 (%2)").arg(baseMsg, detail);
}

} // namespace ui::application
