// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FrameBuilderPresenter.h"
#include "common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"

#include <QTimer>
#include <QVariant>

namespace ui::application::tools {

using ::modbus::analyzer::frame_builder::FrameBuildOutput;
using ::modbus::analyzer::frame_builder::FrameBuildRequest;

FrameBuilderPresenter::FrameBuilderPresenter(QObject* parent)
    : QObject(parent),
      rebuildTimer_(new QTimer(this)) {
    rebuildTimer_->setSingleShot(true);
    rebuildTimer_->setInterval(0);
    connect(rebuildTimer_, &QTimer::timeout, this, &FrameBuilderPresenter::onRebuildTimerTimeout);
}

void FrameBuilderPresenter::setSettingsService(infra::config::ISettingsService* settingsService) {
    settingsService_ = settingsService;
}

FrameBuilderSettingsSnapshot FrameBuilderPresenter::loadSettings() const {
    FrameBuilderSettingsSnapshot snapshot;
    if (!settingsService_) return snapshot;

    auto getSetting = [this](const char* keyPtr, const QVariant& def) -> QVariant {
        const QString key = QString::fromLatin1(keyPtr);
        if (!settingsService_->contains(key)) return def;
        const QVariant v = settingsService_->value(key);
        return v.isValid() ? v : def;
    };

    namespace keys = core::common::settings_keys;
    snapshot.protocolIndex = getSetting(keys::kModbusBuilderProtocol, snapshot.protocolIndex).toInt();
    snapshot.slaveIdText = getSetting(keys::kModbusBuilderSlaveId, snapshot.slaveIdText).toString();
    snapshot.functionIndex = getSetting(keys::kModbusBuilderFunctionCode, snapshot.functionIndex).toInt();
    snapshot.addressBaseIndex = getSetting(keys::kModbusBuilderAddressBase, snapshot.addressBaseIndex).toInt();
    snapshot.startAddressText = getSetting(keys::kModbusBuilderStartAddress, snapshot.startAddressText).toString();
    snapshot.quantity = getSetting(keys::kModbusBuilderQuantity, snapshot.quantity).toInt();
    snapshot.writeDataText = getSetting(keys::kModbusBuilderWriteData, snapshot.writeDataText).toString();
    snapshot.dataFormatIndex = getSetting(keys::kModbusBuilderDataFormat, snapshot.dataFormatIndex).toInt();
    return snapshot;
}

void FrameBuilderPresenter::saveSettings(const FrameBuilderSettingsSnapshot& settings) const {
    if (!settingsService_) return;
    namespace keys = core::common::settings_keys;
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderProtocol), settings.protocolIndex);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderSlaveId), settings.slaveIdText);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderFunctionCode), settings.functionIndex);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderAddressBase), settings.addressBaseIndex);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderStartAddress), settings.startAddressText);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderQuantity), settings.quantity);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderWriteData), settings.writeDataText);
    settingsService_->setValue(QString::fromLatin1(keys::kModbusBuilderDataFormat), settings.dataFormatIndex);
}

void FrameBuilderPresenter::scheduleRebuild(const FrameBuildRequest& request) {
    currentAdu_.clear();
    currentSpacedHex_.clear();
    pendingRequest_ = request;
    rebuildTimer_->start();
}

FrameBuildOutput FrameBuilderPresenter::buildNow(const FrameBuildRequest& request) {
    rebuildTimer_->stop();
    pendingRequest_ = request;
    currentProtocol_ = request.protocol;
    const FrameBuildOutput output = ::modbus::analyzer::frame_builder::buildFrame(request);
    if (output.isValid) {
        currentAdu_ = output.adu;
        currentSpacedHex_ = output.spacedHex;
    } else {
        currentAdu_.clear();
        currentSpacedHex_.clear();
    }
    emit frameBuilt(output);
    return output;
}

QString FrameBuilderPresenter::formatHexCopy(bool spaced) const {
    return ::modbus::analyzer::frame_builder::formatHexCopy(currentAdu_, currentProtocol_, spaced);
}

QString FrameBuilderPresenter::formatCArrayCopy() const {
    return ::modbus::analyzer::frame_builder::formatCArrayCopy(currentAdu_, currentProtocol_);
}

bool FrameBuilderPresenter::isRebuildPending() const noexcept {
    return rebuildTimer_ && rebuildTimer_->isActive();
}

void FrameBuilderPresenter::onRebuildTimerTimeout() {
    (void)buildNow(pendingRequest_);
}

} // namespace ui::application::tools
