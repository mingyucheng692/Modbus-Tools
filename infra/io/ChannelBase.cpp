// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ChannelBase.h"
#include "infra/logging/Logger.h"
#include <spdlog/spdlog.h>
#include <algorithm>
#include <array>
#include <cstdio>

namespace io {

namespace {

struct StateTransition {
    ChannelState from;
    ChannelState to;
};

constexpr std::array<StateTransition, 13> kValidTransitions = {{
    {ChannelState::Closed, ChannelState::Opening},
    {ChannelState::Closed, ChannelState::Open},
    {ChannelState::Closed, ChannelState::Error},
    {ChannelState::Error, ChannelState::Opening},
    {ChannelState::Error, ChannelState::Closing},
    {ChannelState::Opening, ChannelState::Open},
    {ChannelState::Opening, ChannelState::Closing},
    {ChannelState::Opening, ChannelState::Closed},
    {ChannelState::Opening, ChannelState::Error},
    {ChannelState::Open, ChannelState::Closing},
    {ChannelState::Open, ChannelState::Closed},
    {ChannelState::Open, ChannelState::Error},
    {ChannelState::Closing, ChannelState::Closed},
}};

bool isValidTransition(ChannelState from, ChannelState to) noexcept
{
    for (const auto& edge : kValidTransitions) {
        if (edge.from == from && edge.to == to) {
            return true;
        }
    }
    return false;
}

} // namespace

ChannelState ChannelBase::state() const
{
    return state_.load();
}

void ChannelBase::moveToThread(QThread* thread)
{
    if (thread == nullptr) {
        return;
    }
    deviceThread_.store(thread, std::memory_order_release);
}

bool ChannelBase::isOpen() const
{
    return state_.load() == ChannelState::Open;
}

void ChannelBase::setTimeouts(const Timeouts& timeouts)
{
    std::lock_guard<std::mutex> lock(timeoutsMutex_);
    timeouts_ = timeouts;
}

Timeouts ChannelBase::timeouts() const
{
    std::lock_guard<std::mutex> lock(timeoutsMutex_);
    return timeouts_;
}

void ChannelBase::setReadHandler(std::function<void(QByteArrayView)> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    readHandler_ = std::move(handler);
}

void ChannelBase::setErrorHandler(std::function<void(const ChannelError&)> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    errorHandler_ = std::move(handler);
}

void ChannelBase::setWriteDrainedHandler(std::function<void()> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    writeDrainedHandler_ = std::move(handler);
}

IChannel::HandlerId ChannelBase::addStateHandler(std::function<void(ChannelState)> handler)
{
    if (!handler) {
        return 0;
    }

    std::lock_guard<std::mutex> lock(stateHandlersMutex_);
    const HandlerId id = nextStateHandlerId_++;
    stateHandlers_.emplace_back(id, std::move(handler));
    return id;
}

void ChannelBase::removeStateHandler(HandlerId handlerId)
{
    if (handlerId == 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(stateHandlersMutex_);
    stateHandlers_.erase(
        std::remove_if(stateHandlers_.begin(),
                       stateHandlers_.end(),
                       [handlerId](const auto& entry) {
                           return entry.first == handlerId;
                       }),
        stateHandlers_.end());
}

void ChannelBase::setMonitor(std::function<void(bool, const QByteArray&)> monitor)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    monitor_ = std::move(monitor);
}

ChannelStats ChannelBase::stats() const
{
    return ChannelStats{bytesTx_.load(std::memory_order_relaxed),
                        bytesRx_.load(std::memory_order_relaxed)};
}

bool ChannelBase::transitionTo(ChannelState nextState)
{
    ChannelState current = state_.load(std::memory_order_acquire);
    for (;;) {
        if (current == nextState) {
            return true;
        }
        if (!isValidTransition(current, nextState)) {
            SPDLOG_WARN("ChannelBase: rejected invalid state transition {} -> {}",
                        static_cast<int>(current),
                        static_cast<int>(nextState));
            return false;
        }
        if (state_.compare_exchange_weak(current, nextState,
                                         std::memory_order_acq_rel,
                                         std::memory_order_acquire)) {
            break;
        }
    }

    std::vector<std::function<void(ChannelState)>> handlers;
    {
        std::lock_guard<std::mutex> lock(stateHandlersMutex_);
        handlers.reserve(stateHandlers_.size());
        for (const auto& entry : stateHandlers_) {
            if (entry.second) {
                handlers.push_back(entry.second);
            }
        }
    }

    for (const auto& handler : handlers) {
        handler(nextState);
    }
    return true;
}

void ChannelBase::setState(ChannelState state)
{
    transitionTo(state);
}

void ChannelBase::addTx(qsizetype bytes)
{
    if (bytes > 0) {
        bytesTx_.fetch_add(static_cast<quint64>(bytes), std::memory_order_relaxed);
    }
}

void ChannelBase::addRx(qsizetype bytes)
{
    if (bytes > 0) {
        bytesRx_.fetch_add(static_cast<quint64>(bytes), std::memory_order_relaxed);
    }
}

void ChannelBase::emitRead(QByteArrayView data)
{
    std::function<void(QByteArrayView)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = readHandler_;
    }
    if (handler) {
        handler(data);
    }
}

void ChannelBase::emitError(ChannelErrorCode code, const QString& error)
{
    std::function<void(const ChannelError&)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = errorHandler_;
    }
    if (handler) {
        handler(ChannelError{code, error});
    }
}

void ChannelBase::emitWriteDrained()
{
    std::function<void()> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = writeDrainedHandler_;
    }
    if (handler) {
        handler();
    }
}

void ChannelBase::emitMonitor(bool isTx, const QByteArray& data)
{
    std::function<void(bool, const QByteArray&)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = monitor_;
    }
    if (handler) {
        handler(isTx, data);
    }
}

void ChannelBase::assertOwnerThreadForDestruction(const char* className)
{
    QThread* ownerThread = deviceThread_.load(std::memory_order_acquire);
    if (ownerThread == QThread::currentThread()) {
        return;
    }
    if (ownerThread && !ownerThread->isRunning()) {
        // Owner thread's event loop already terminated (quit()+wait()
        // establishes happens-before) or never started: no concurrent
        // access is possible, so destruction from the joining thread is
        // safe (see core::common::ThreadGuard::releaseChannel).
        return;
    }

    char buf[512];
    std::snprintf(buf, sizeof(buf),
                 "%s::~%s: destroyed on non-owner thread. "
                 "Cross-thread destruction is UAF. Ensure ioThread "
                 "quit()+wait() completes before releasing the channel.",
                 className, className);
    logging::FatalFlushAndAbort(buf);
}

}
