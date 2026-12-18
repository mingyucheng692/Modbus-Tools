// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "SettingsController.h"
#include "SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include "../Config.h"

namespace core::common {

using namespace core::common::settings_keys;

SettingsController::SettingsController(infra::config::ISettingsService* settingsService)
    : settingsService_(settingsService) {
    Q_ASSERT(settingsService_ != nullptr);
}

void SettingsController::setModbusSettings(int timeoutMs, int retries, int retryIntervalMs, bool retryEnabled) {
    settingsService_->setValue(kModbusTimeoutMs, timeoutMs);
    settingsService_->setValue(kModbusRetryCount, retries);
    settingsService_->setValue(kModbusRetryIntervalMs, retryIntervalMs);
    settingsService_->setValue(kModbusRetryEnabled, retryEnabled);
}

void SettingsController::loadModbusSettings(int& timeoutMs, int& retries, int& retryIntervalMs, bool& retryEnabled) {
    timeoutMs = qBound(config::Modbus::kMinTimeoutMs,
                       settingsService_->value(kModbusTimeoutMs).toInt(),
                       config::Modbus::kMaxTimeoutMs);
    retries = qBound(config::Modbus::kMinRetryCount,
                     settingsService_->value(kModbusRetryCount).toInt(),
                     config::Modbus::kMaxRetryCount);
    retryIntervalMs = qBound(config::Modbus::kMinRetryIntervalMs,
                             settingsService_->value(kModbusRetryIntervalMs).toInt(),
                             config::Modbus::kMaxRetryIntervalMs);
    retryEnabled = settingsService_->value(kModbusRetryEnabled).toBool();
}

modbus::address::AddressBase SettingsController::addressBase() const {
    const QVariant v = settingsService_->value(kModbusAddressBase);
    const int val = v.isValid() ? v.toInt() : 0;
    return (val == 1) ? modbus::address::AddressBase::PlcAddress1Based
                      : modbus::address::AddressBase::Offset0Based;
}

void SettingsController::setAddressBase(modbus::address::AddressBase base) {
    settingsService_->setValue(kModbusAddressBase, static_cast<int>(base));
}

int SettingsController::unresponsiveThreshold() const {
    const QVariant v = settingsService_->value(kModbusUnresponsiveThreshold);
    const int raw = v.isValid() ? v.toInt() : config::Modbus::kDefaultUnresponsiveThreshold;
    return qBound(config::Modbus::kMinUnresponsiveThreshold,
                  raw,
                  config::Modbus::kMaxUnresponsiveThreshold);
}

void SettingsController::setUnresponsiveThreshold(int threshold) {
    settingsService_->setValue(kModbusUnresponsiveThreshold,
                               qBound(config::Modbus::kMinUnresponsiveThreshold,
                                      threshold,
                                      config::Modbus::kMaxUnresponsiveThreshold));
}

int SettingsController::pollFrameSampleRate() const {
    const QVariant v = settingsService_->value(kModbusPollFrameSampleRate);
    const int raw = v.isValid() ? v.toInt() : config::Ui::kPollFrameSampleRate;
    return qBound(config::Ui::kMinPollFrameSampleRate,
                  raw,
                  config::Ui::kMaxPollFrameSampleRate);
}

void SettingsController::setPollFrameSampleRate(int sampleRate) {
    settingsService_->setValue(kModbusPollFrameSampleRate,
                               qBound(config::Ui::kMinPollFrameSampleRate,
                                      sampleRate,
                                      config::Ui::kMaxPollFrameSampleRate));
}

bool SettingsController::autoCheckUpdate() const {
    if (settingsService_->contains(kAppUpdateAutoCheck)) {
        return settingsService_->value(kAppUpdateAutoCheck).toBool();
    }
    if (settingsService_->contains(legacy::kAppUpdateCheckFrequency)) {
        const QString freq = settingsService_->value(legacy::kAppUpdateCheckFrequency).toString().trimmed().toLower();
        return freq != QLatin1String("never") && freq != QLatin1String("off");
    }
    return true;
}

void SettingsController::setAutoCheckUpdate(bool enabled) {
    settingsService_->setValue(kAppUpdateAutoCheck, enabled);
}

update::UpdateChannel SettingsController::updateChannel() const {
    if (!settingsService_->contains(kAppUpdateChannel)) {
        return update::UpdateChannel::Stable;
    }
    return update::updateChannelFromKey(settingsService_->value(kAppUpdateChannel).toString());
}

void SettingsController::setUpdateChannel(update::UpdateChannel channel) {
    settingsService_->setValue(kAppUpdateChannel, update::updateChannelToKey(channel));
}

QString SettingsController::lastUpdateCheckUtc() const {
    return settingsService_->value(kAppUpdateLastCheckUtc).toString();
}

void SettingsController::setLastUpdateCheckUtc(const QString& utcTime) {
    settingsService_->setValue(kAppUpdateLastCheckUtc, utcTime);
}

QByteArray SettingsController::mainWindowGeometry() const {
    return settingsService_->value(kAppMainWindowGeometry).toByteArray();
}

void SettingsController::setMainWindowGeometry(const QByteArray& geometry) {
    settingsService_->setValue(kAppMainWindowGeometry, geometry);
}

QByteArray SettingsController::mainWindowState() const {
    return settingsService_->value(kAppMainWindowState).toByteArray();
}

void SettingsController::setMainWindowState(const QByteArray& state) {
    settingsService_->setValue(kAppMainWindowState, state);
}

bool SettingsController::navigationCollapsed() const {
    return settingsService_->value(kAppNavigationCollapsed).toBool();
}

void SettingsController::setNavigationCollapsed(bool collapsed) {
    settingsService_->setValue(kAppNavigationCollapsed, collapsed);
}

QString SettingsController::language() const {
    return settingsService_->value(kAppLanguage).toString();
}

void SettingsController::setLanguage(const QString& locale) {
    settingsService_->setValue(kAppLanguage, locale);
}

bool SettingsController::disclaimerAccepted() const {
    return settingsService_->value(kAppDisclaimerAccepted).toBool();
}

void SettingsController::setDisclaimerAccepted(bool accepted) {
    settingsService_->setValue(kAppDisclaimerAccepted, accepted);
}

std::optional<int> SettingsController::logLevel() const {
    if (!settingsService_->contains(kLoggingLevel)) {
        return std::nullopt;
    }
    bool ok = false;
    const int val = settingsService_->value(kLoggingLevel).toInt(&ok);
    if (!ok) {
        return std::nullopt;
    }
    return val;
}

void SettingsController::setLogLevel(int level) {
    settingsService_->setValue(kLoggingLevel, level);
}

void SettingsController::sync() {
    settingsService_->sync();
}

} // namespace core::common
