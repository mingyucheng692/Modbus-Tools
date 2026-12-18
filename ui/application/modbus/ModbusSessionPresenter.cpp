// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusSessionPresenter.h"
#include "WorkerReleaseCoordinator.h"
#include "RequestSubmissionService.h"
#include "PollingController.h"
#include "TrafficLogController.h"
#include "modbus/factory/ModbusFactory.h"
#include "modbus/session/ModbusClient.h"
#include "infra/logging/Logger.h"
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <spdlog/spdlog.h>

namespace ui::application::modbus {

namespace {

void assertObjectThread(const QObject* object, const char* context) {
    Q_ASSERT_X(object && QThread::currentThread() == object->thread(),
               "ModbusSessionPresenter",
               context);
}

} // namespace

ModbusSessionPresenter::ModbusSessionPresenter(::modbus::base::ModbusMode mode,
                                               QObject* parent)
    : QObject(parent),
      mode_(mode),
      timeoutMs_(config::Modbus::kDefaultTimeoutMs),
      retries_(config::Modbus::kDefaultCoreRetries),
      retryIntervalMs_(config::Modbus::kDefaultRetryIntervalMs),
      unresponsiveThreshold_(config::Modbus::kDefaultUnresponsiveThreshold) {
    releaseCoordinator_ = std::make_unique<WorkerReleaseCoordinator>(this);
    connect(releaseCoordinator_.get(), &WorkerReleaseCoordinator::releaseCompleted,
            this, &ModbusSessionPresenter::onReleaseCompleted);
    connect(releaseCoordinator_.get(), &WorkerReleaseCoordinator::releaseTimedOut,
            this, &ModbusSessionPresenter::onReleaseTimedOut);
}

ModbusSessionPresenter::~ModbusSessionPresenter() {
    shutdown();
}

void ModbusSessionPresenter::startTcpConnect(const QString& ip, int port,
                                             const ::modbus::base::ModbusConfig& config) {
    assertGuiThread("startTcpConnect must run on the GUI thread");
    Q_ASSERT(mode_ == ::modbus::base::ModbusMode::TCP);
    SPDLOG_INFO("ModbusSessionPresenter[TCP]: Connect requested to {}:{}", ip.toStdString(), port);
    setUiConnectionState(SessionConnectionState::Connecting);
    const quint64 generation = connectionGeneration_;

    if (trafficLogController_) {
        trafficLogController_->logConnectionInfo(tr("Connecting to %1:%2...").arg(ip).arg(port));
    }

    initStack(config);
    if (!worker_ || !channel_) {
        setUiConnectionState(SessionConnectionState::Disconnected, DisconnectKind::Explicit,
                             tr("Failed to create Modbus stack"));
        emit connectFinished(false, tr("Failed to create Modbus stack"));
        return;
    }

    activateStack(generation);
}

void ModbusSessionPresenter::requestConnect(const ModbusConnectionSpec& spec) {
    assertGuiThread("requestConnect must be called on the GUI thread");
    if (hasLiveOrPendingStack()) {
        // NOTE: If a new connect is requested while a prior release is still in flight,
        // the new spec overwrites any pending deferredAction_ — this is intentional
        // Last-Write-Wins semantics. The previous spec is silently superseded.
        if (deferredAction_) {
            SPDLOG_WARN("ModbusSessionPresenter[{}]: pending connect superseded by new request (Last-Write-Wins)",
                        modeDescriptor(mode_).logName);
        }
        deferredAction_ = [this, spec]() {
            startConnect(spec);
        };
        shutdown();
        return;
    }
    startConnect(spec);
}

void ModbusSessionPresenter::startConnect(const ModbusConnectionSpec& spec) {
    assertGuiThread("startConnect must run on the GUI thread");
    const ModbusModeDescriptor descriptor = modeDescriptor(spec.config.mode);
    Q_ASSERT(descriptor.modbusMode == mode_);

    if (descriptor.usesSerialConnection) {
        Q_ASSERT(spec.serialConfig.has_value());
        startSerialConnect(*spec.serialConfig, spec.config);
        return;
    }

    startTcpConnect(spec.config.ipAddress, spec.config.port, spec.config);
}

void ModbusSessionPresenter::startSerialConnect(const io::SerialConfig& serialConfig,
                                                const ::modbus::base::ModbusConfig& modbusConfig) {
    assertGuiThread("startSerialConnect must run on the GUI thread");
    const ModbusModeDescriptor descriptor = modeDescriptor(modbusConfig.mode);
    Q_ASSERT(descriptor.modbusMode == mode_);
    SPDLOG_INFO("ModbusSessionPresenter[{}]: Connect requested to {}",
                 descriptor.logName,
                 serialConfig.portName.toStdString());
    setUiConnectionState(SessionConnectionState::Connecting);

    if (trafficLogController_) {
        trafficLogController_->logConnectionInfo(tr("Opening %1...").arg(serialConfig.portName));
    }
    const quint64 generation = connectionGeneration_;

    initStack(modbusConfig);
    if (!worker_ || !channel_) {
        setUiConnectionState(SessionConnectionState::Disconnected, DisconnectKind::Explicit,
                             tr("Failed to create Modbus stack"));
        emit connectFinished(false, tr("Failed to create Modbus stack"));
        return;
    }

    activateStack(generation);
}

void ModbusSessionPresenter::activateStack(quint64 generation) {
    assertGuiThread("activateStack must run on the GUI thread");
    currentConfig_.timeoutMs = timeoutMs_;
    currentConfig_.retries = retries_;
    currentConfig_.retryIntervalMs = retryIntervalMs_;
    currentConfig_.unresponsiveThreshold = unresponsiveThreshold_;
    worker_->updateConfig(currentConfig_);

    setupChannelMonitor(generation);
    setupChannelStateHandler(generation);
    setupWorkerSignals(generation);

    if (ioThread_ && !ioThread_->isRunning()) {
        ioThread_->start();
    }
    worker_->start();
    worker_->requestConnect();
}

void ModbusSessionPresenter::requestDisconnect() {
    assertGuiThread("requestDisconnect must be called on the GUI thread");
    const ModbusModeDescriptor descriptor = modeDescriptor(mode_);
    SPDLOG_INFO("ModbusSessionPresenter[{}]: Disconnect requested",
                 descriptor.logName);
    deferredAction_ = nullptr;
    setUiConnectionState(SessionConnectionState::Disconnecting);
    if (trafficLogController_) {
        trafficLogController_->logConnectionInfo(tr("Disconnecting..."));
    }
    shutdown();
}

void ModbusSessionPresenter::handlePollingFatalDisconnect(const QString& reason) {
    assertGuiThread("handlePollingFatalDisconnect must run on the GUI thread");
    logging::DumpBacktrace();
    const ModbusModeDescriptor descriptor = modeDescriptor(mode_);
    SPDLOG_WARN("ModbusSessionPresenter[{}]: polling fatal disconnect ({}); "
                "downgrading to full disconnect",
                descriptor.logName, reason.toStdString());
    if (trafficLogController_) {
        trafficLogController_->logError(reason);
    }
    // The self-healing window expired: route through the standard user
    // teardown (requestRelease stops polling, disables the control widget,
    // and releases the stack) instead of leaving a zombie stack.
    requestDisconnect();
}

void ModbusSessionPresenter::shutdown() {
    assertGuiThread("shutdown must be called on the GUI thread");
    requestRelease(tr("Shutdown timed out; restart recommended"));
}

void ModbusSessionPresenter::releaseStack() {
    assertGuiThread("releaseStack must be called on the GUI thread");
    deferredAction_ = nullptr;
    requestRelease(tr("Release timed out; restart recommended"));
}

bool ModbusSessionPresenter::hasLiveOrPendingStack() const {
    return worker_ || channel_ || client_ || ioThread_
           || (releaseCoordinator_ && releaseCoordinator_->hasPending());
}

void ModbusSessionPresenter::requestRelease(const QString& timeoutMessage) {
    assertGuiThread("requestRelease must run on the GUI thread");
    const ModbusModeDescriptor descriptor = modeDescriptor(mode_);
    SPDLOG_INFO("ModbusSessionPresenter[{}]: Release requested (generation={})",
                 descriptor.logName,
                 static_cast<unsigned long long>(connectionGeneration_ + 1));
    if (pollingController_) pollingController_->reset();
    ++connectionGeneration_;
    setUiConnectionState(SessionConnectionState::Disconnected, DisconnectKind::Explicit);
    const bool wasLinked = linked_;
    linked_ = false;
    if (wasLinked) {
        emit linkageSourceDisconnected();
    }
    if (trafficLogController_) {
        trafficLogController_->logConnectionInfo(tr("Releasing Modbus stack..."));
    }

    // Move the live stack into the coordinator. After this move the
    // Presenter's own pointers are nullptr; the coordinator owns the lifetime
    // until all threads join or the bounded timeout fires.
    StackHandle handle;
    handle.channel = std::move(channel_);
    handle.client = std::move(client_);
    handle.worker = std::move(worker_);
    handle.thread = std::move(ioThread_);

    if (handle.empty()) {
        // Nothing live: complete synchronously. This preserves the original
        // contract that an empty release path emits stackReleased() inline so
        // callers (and tests) observing the signal without pumping the event
        // loop still see it. Widget sync is already applied above.
        SPDLOG_INFO("ModbusSessionPresenter[{}]: Release completed immediately (no live stack)",
                     descriptor.logName);
        if (trafficLogController_) {
            trafficLogController_->logConnectionInfo(tr("Release completed"));
        }
        emit stackReleased();
        maybeRunDeferredAction();
        return;
    }

    releaseCoordinator_->requestRelease(std::move(handle), timeoutMessage);
}

void ModbusSessionPresenter::updateSettings(const ModbusTimingParams& params) {
    assertGuiThread("updateSettings must be called on the GUI thread");
    timeoutMs_ = static_cast<int>(params.timeout.count());
    retries_ = params.retryCount;
    retryIntervalMs_ = static_cast<int>(params.retryInterval.count());
    unresponsiveThreshold_ = params.unresponsiveThreshold;
    if (worker_) {
        currentConfig_.timeoutMs = timeoutMs_;
        currentConfig_.retries = retries_;
        currentConfig_.retryIntervalMs = retryIntervalMs_;
        currentConfig_.unresponsiveThreshold = unresponsiveThreshold_;
        worker_->updateConfig(currentConfig_);
    }
}

bool ModbusSessionPresenter::isSessionConnected() const {
    return connectionState_ == SessionConnectionState::Connected;
}

SessionConnectionState ModbusSessionPresenter::connectionState() const noexcept {
    return connectionState_;
}

quint64 ModbusSessionPresenter::connectionGeneration() const {
    return connectionGeneration_;
}

::modbus::base::ModbusMode ModbusSessionPresenter::mode() const {
    return mode_;
}

void ModbusSessionPresenter::submitRequest(const ::modbus::base::Pdu& pdu, int slaveId,
                                           int requestId, TraceId traceId) {
    assertGuiThread("submitRequest must be called on the GUI thread");
    if (worker_) {
        worker_->submit(pdu, slaveId, requestId, traceId);
    }
}

void ModbusSessionPresenter::sendRaw(const QByteArray& data) {
    assertGuiThread("sendRaw must be called on the GUI thread");
    if (worker_) {
        worker_->sendRaw(data);
    }
}

void ModbusSessionPresenter::setTrafficLogController(TrafficLogController* controller) {
    assertGuiThread("setTrafficLogController must be called on the GUI thread");
    trafficLogController_ = controller;
}

void ModbusSessionPresenter::setPollingController(PollingController* controller) {
    assertGuiThread("setPollingController must be called on the GUI thread");
    if (pollingController_ == controller) {
        return;
    }

    if (pollingController_) {
        disconnect(this, &ModbusSessionPresenter::sessionConnected,
                   pollingController_, &PollingController::handleSessionConnected);
        disconnect(this, &ModbusSessionPresenter::sessionDisconnected,
                   pollingController_, &PollingController::handleSessionDisconnected);
        disconnect(this, &ModbusSessionPresenter::sessionTransientDisconnect,
                   pollingController_, &PollingController::handleTransientDisconnect);
        disconnect(pollingController_, &PollingController::pollingFatalDisconnect,
                   this, &ModbusSessionPresenter::handlePollingFatalDisconnect);
    }

    pollingController_ = controller;
    if (!pollingController_) {
        return;
    }

    connect(this, &ModbusSessionPresenter::sessionConnected,
            pollingController_, &PollingController::handleSessionConnected);
    connect(this, &ModbusSessionPresenter::sessionDisconnected,
            pollingController_, &PollingController::handleSessionDisconnected);
    connect(this, &ModbusSessionPresenter::sessionTransientDisconnect,
            pollingController_, &PollingController::handleTransientDisconnect);
    connect(pollingController_, &PollingController::pollingFatalDisconnect,
            this, &ModbusSessionPresenter::handlePollingFatalDisconnect);
    pollingController_->setSessionConnected(isSessionConnected());
}

void ModbusSessionPresenter::assertGuiThread(const char* context) const {
    assertObjectThread(this, context);
}

void ModbusSessionPresenter::setUiConnectionState(SessionConnectionState next,
                                                  DisconnectKind kind,
                                                  const QString& reason) {
    assertGuiThread("setUiConnectionState must run on the GUI thread");
    const auto prev = connectionState_;
    if (prev == next) {
        return;
    }
    connectionState_ = next;

    switch (next) {
    case SessionConnectionState::Connecting:
        emit sessionConnecting();
        break;
    case SessionConnectionState::Connected:
        emit sessionConnected();
        break;
    case SessionConnectionState::Disconnecting:
        break;
    case SessionConnectionState::Disconnected:
        if (prev == SessionConnectionState::Connected && kind == DisconnectKind::Passive) {
            logging::DumpBacktrace();
            emit unexpectedDisconnectAlertRequested();
            emit sessionTransientDisconnect(reason);
        } else if (kind == DisconnectKind::Explicit) {
            if (pollingController_) {
                pollingController_->stopPoll();
            }
            emit sessionDisconnected(reason);
        }
        break;
    }
}

void ModbusSessionPresenter::onReleaseCompleted() {
    assertGuiThread("onReleaseCompleted must run on the GUI thread");
    SPDLOG_INFO("ModbusSessionPresenter[{}]: Release completed",
                 modeDescriptor(mode_).logName);
    if (trafficLogController_) {
        trafficLogController_->logConnectionInfo(tr("Release completed"));
    }
    emit stackReleased();
    maybeRunDeferredAction();
}

void ModbusSessionPresenter::onReleaseTimedOut(const QString& message) {
    assertGuiThread("onReleaseTimedOut must run on the GUI thread");
    logging::DumpBacktrace();
    SPDLOG_ERROR("ModbusSessionPresenter[{}]: Release timed out: {}",
                  modeDescriptor(mode_).logName,
                  message.toStdString());
    if (trafficLogController_) {
        trafficLogController_->logError(message);
    }
    emit stackReleaseTimedOut(message);
}

void ModbusSessionPresenter::maybeRunDeferredAction() {
    assertGuiThread("maybeRunDeferredAction must run on the GUI thread");
    if (releaseCoordinator_ && !releaseCoordinator_->hasPending() && deferredAction_) {
        auto action = std::move(deferredAction_);
        deferredAction_ = nullptr;
        QMetaObject::invokeMethod(this, [action = std::move(action)]() mutable {
            if (action) {
                action();
            }
        }, Qt::QueuedConnection);
    }
}

void ModbusSessionPresenter::setLinked(bool linked) {
    assertGuiThread("setLinked must be called on the GUI thread");
    linked_ = linked;
}

bool ModbusSessionPresenter::isLinked() const {
    return linked_;
}

void ModbusSessionPresenter::initStack(const ::modbus::base::ModbusConfig& config) {
    assertGuiThread("initStack must run on the GUI thread");
    auto stackOpt = ::modbus::factory::createStack(config);
    if (!stackOpt) {
        if (trafficLogController_) {
            trafficLogController_->logError(tr("Failed to create Modbus stack"));
        }
        return;
    }
    auto stack = std::move(*stackOpt);

    currentConfig_ = config;
    channel_ = std::move(stack.channel);
    client_ = std::move(stack.client);
    worker_ = std::move(stack.worker);
    ioThread_ = std::move(stack.thread);
}

void ModbusSessionPresenter::setupChannelMonitor(quint64 generation) {
    assertGuiThread("setupChannelMonitor must run on the GUI thread");
    QPointer<ModbusSessionPresenter> guard(this);
    channel_->setMonitor([guard, generation](bool isTx, const QByteArray& data) {
        if (!guard) return;
        QMetaObject::invokeMethod(guard.data(), [guard, generation, isTx, data]() {
            if (!guard) return;
            if (generation != guard->connectionGeneration_) return;
            if (guard->trafficLogController_) {
                guard->trafficLogController_->logRawFrame(
                    isTx ? ui::common::TrafficDirection::Tx : ui::common::TrafficDirection::Rx,
                    data);
            }
        }, Qt::QueuedConnection);
    });
}

void ModbusSessionPresenter::setupChannelStateHandler(quint64 generation) {
    assertGuiThread("setupChannelStateHandler must run on the GUI thread");
    QPointer<ModbusSessionPresenter> guard(this);
    channel_->addStateHandler([guard, generation](io::ChannelState state) {
        if (!guard) return;
        QMetaObject::invokeMethod(guard.data(), [guard, generation, state]() {
            if (!guard) return;
            if (generation != guard->connectionGeneration_) return;
            guard->handleChannelStateTransition(state);
        }, Qt::QueuedConnection);
    });
}

void ModbusSessionPresenter::setupWorkerSignals(quint64 generation) {
    assertGuiThread("setupWorkerSignals must run on the GUI thread");
    QPointer<ModbusSessionPresenter> guard(this);

    connect(worker_.get(), &::modbus::dispatch::ModbusWorker::connectFinished, this,
        [this, guard, generation](bool ok, const QString& error) {
            if (!guard) return;
            handleConnectFinished(ok, error, generation);
        }, Qt::QueuedConnection);

    connect(worker_.get(), &::modbus::dispatch::ModbusWorker::requestFinished, this,
        [this, guard, generation](int requestId, const ::modbus::session::ModbusResponse& response) {
            if (!guard) return;
            handleRequestFinished(requestId, response, generation);
        }, Qt::QueuedConnection);
}

SessionConnectionState ModbusSessionPresenter::deriveUiState(
    ::modbus::session::ConnectionStateMachine::State coreState,
    io::ChannelState channelState,
    ::modbus::base::ModbusMode mode) {
    Q_UNUSED(mode);
    using Core = ::modbus::session::ConnectionStateMachine::State;

    switch (coreState) {
    case Core::Disconnected:
        return SessionConnectionState::Disconnected;
    case Core::Connecting:
        return SessionConnectionState::Connecting;
    case Core::Connected:
        if (channelState == io::ChannelState::Closed || channelState == io::ChannelState::Error) {
            return SessionConnectionState::Disconnected;
        }
        return SessionConnectionState::Connected;
    case Core::Disconnecting:
        return SessionConnectionState::Disconnecting;
    case Core::Failed:
        return SessionConnectionState::Disconnected;
    }
    return SessionConnectionState::Disconnected;
}

void ModbusSessionPresenter::syncStateFromCore() {
    assertGuiThread("syncStateFromCore must run on the GUI thread");
    if (!client_) {
        // No live client — stay in current state (release path handles this).
        return;
    }

    const auto coreState = client_->connectionState();
    const auto chanState = channel_ ? channel_->state() : io::ChannelState::Closed;

    const auto derived = deriveUiState(coreState, chanState, mode_);
    if (derived == connectionState_) {
        return;
    }

    SPDLOG_DEBUG("ModbusSessionPresenter: UI connection state {} -> {} (derived from core={}, chan={})",
                 connectionStateName(connectionState_),
                 connectionStateName(derived),
                 ::modbus::session::ConnectionStateMachine::toString(coreState),
                 static_cast<int>(chanState));

    setUiConnectionState(derived);
}

void ModbusSessionPresenter::handleChannelStateTransition(io::ChannelState state) {
    assertGuiThread("handleChannelStateTransition must run on the GUI thread");

    switch (state) {
    case io::ChannelState::Opening:
    case io::ChannelState::Open:
    case io::ChannelState::Closing:
        return;
    case io::ChannelState::Closed:
    case io::ChannelState::Error: {
        if (connectionState_ != SessionConnectionState::Connected) {
            return;
        }

        const QString reason = client_
            ? client_->lastChannelError()
            : QString();
        if (trafficLogController_) {
            const QString logMsg = reason.isEmpty()
                ? tr("Disconnected")
                : tr("Disconnected: %1").arg(reason);
            trafficLogController_->logConnectionInfo(logMsg);
        }

        setUiConnectionState(SessionConnectionState::Disconnected, DisconnectKind::Passive, reason);
        return;
    }
    }
}

void ModbusSessionPresenter::handleConnectFinished(bool ok, const QString& error,
                                                    quint64 generation) {
    assertGuiThread("handleConnectFinished must run on the GUI thread");
    if (generation != connectionGeneration_) return;

    const bool coreIsConnected = !client_
        || (client_->connectionState() == ::modbus::session::ConnectionStateMachine::State::Connected);

    if (!ok || !coreIsConnected) {
        const QString actualError = error.isEmpty()
            ? (client_ ? client_->lastChannelError() : tr("Connection dropped immediately"))
            : error;
        if (trafficLogController_) {
            trafficLogController_->logConnectionInfo(tr("Connection failed: %1").arg(actualError));
        }
        setUiConnectionState(SessionConnectionState::Disconnected, DisconnectKind::Explicit, actualError);
        emit connectFinished(false, actualError);
        releaseStack();
        return;
    }

    setUiConnectionState(SessionConnectionState::Connected);

    if (trafficLogController_) {
        const QString msg = (mode_ == ::modbus::base::ModbusMode::TCP)
            ? tr("Transport connected, waiting for device response...")
            : tr("Serial port connected, session ready.");
        trafficLogController_->logConnectionInfo(msg);
    }
    emit connectFinished(true, error);
}

void ModbusSessionPresenter::handleRequestFinished(int requestId,
                                                     const ::modbus::session::ModbusResponse& response,
                                                     quint64 generation) {
    assertGuiThread("handleRequestFinished must run on the GUI thread");
    if (generation != connectionGeneration_) return;
    emit requestFinished(requestId, response);
}

} // namespace ui::application::modbus
