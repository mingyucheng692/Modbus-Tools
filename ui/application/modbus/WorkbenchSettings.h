// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QString>
#include <cstdint>
#include "Config.h"

namespace infra::config {
class ISettingsService;
}

namespace ui::application::modbus {

/// Value snapshot of ModbusWorkbenchWidget's 13 persisted parameters.
struct WorkbenchSettingsSnapshot {
    int mode = 0;
    int slaveId = ::config::Modbus::kDefaultSlaveId;
    uint8_t functionCode = 0x03;
    uint16_t startAddress = ::config::Modbus::kDefaultStandardStartAddress;
    int quantity = 10;
    int addressRadix = 10;
    int registerDataRadix = 10;
    int pollIntervalMs = ::config::Polling::kDefaultIntervalMs;
    bool fc05Value = true;
    QString fc06Value = QStringLiteral("0");
    QString fc0fValue;
    QString fc10Value;
    QString rawText;
};

/// Loads workbench settings with startup Poka-Yoke safety: persisted write function codes
/// are never restored on startup and fall back to 0x03 (Read Holding Registers).
[[nodiscard]] WorkbenchSettingsSnapshot loadWorkbenchSettings(
    const infra::config::ISettingsService* settings);

/// Persists all 13 workbench settings keys into the backing settings service.
void saveWorkbenchSettings(infra::config::ISettingsService* settings,
                           const WorkbenchSettingsSnapshot& snapshot);

} // namespace ui::application::modbus
