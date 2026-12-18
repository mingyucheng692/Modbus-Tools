// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QString>
#include <QVariant>
#include <QByteArray>
#include <optional>

#include "modbus/base/ModbusAddressMapping.h"
#include "update/UpdateChecker.h"

namespace infra::config {
class ISettingsService;
}

namespace core::common {

// Role: High-level controller for application-wide settings; encapsulates config schema over ISettingsService.
// Thread-safety: Thread-compatible; typically accessed from the GUI thread.
// Ownership: Owned by application composition root; holds non-owning pointer to ISettingsService.
class SettingsController {

public:
    explicit SettingsController(infra::config::ISettingsService* settingsService);

    // Modbus Settings
    void setModbusSettings(int timeoutMs, int retries, int retryIntervalMs, bool retryEnabled);
    void loadModbusSettings(int& timeoutMs, int& retries, int& retryIntervalMs, bool& retryEnabled);

    // Modbus Address Base
    [[nodiscard]] modbus::address::AddressBase addressBase() const;
    void setAddressBase(modbus::address::AddressBase base);

    // Modbus Advanced Diagnostics / Resilience
    [[nodiscard]] int unresponsiveThreshold() const;
    void setUnresponsiveThreshold(int threshold);
    [[nodiscard]] int pollFrameSampleRate() const;
    void setPollFrameSampleRate(int sampleRate);

    // Update Settings
    [[nodiscard]] bool autoCheckUpdate() const;
    void setAutoCheckUpdate(bool enabled);

    [[nodiscard]] update::UpdateChannel updateChannel() const;
    void setUpdateChannel(update::UpdateChannel channel);

    QString lastUpdateCheckUtc() const;
    void setLastUpdateCheckUtc(const QString& utcTime);

    // Window State
    QByteArray mainWindowGeometry() const;
    void setMainWindowGeometry(const QByteArray& geometry);

    QByteArray mainWindowState() const;
    void setMainWindowState(const QByteArray& state);

    bool navigationCollapsed() const;
    void setNavigationCollapsed(bool collapsed);

    // App Status
    QString language() const;
    void setLanguage(const QString& locale);

    bool disclaimerAccepted() const;
    void setDisclaimerAccepted(bool accepted);

    // Logging Settings
    [[nodiscard]] std::optional<int> logLevel() const;
    void setLogLevel(int level);

    // Persistence
    void sync();

    infra::config::ISettingsService* settingsService() const { return settingsService_; }

private:
    infra::config::ISettingsService* settingsService_ = nullptr;
};

} // namespace core::common
