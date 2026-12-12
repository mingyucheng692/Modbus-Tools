// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "WorkbenchSettings.h"
#include "core/common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include "modbus/base/ModbusFunctionTraits.h"

namespace ui::application::modbus {

WorkbenchSettingsSnapshot loadWorkbenchSettings(const infra::config::ISettingsService* settings) {
    WorkbenchSettingsSnapshot snap;
    if (!settings) {
        return snap;
    }

    using namespace core::common::settings_keys;
    if (settings->contains(kModbusWorkbenchFunctionCode)) {
        const auto fc = static_cast<uint8_t>(settings->value(kModbusWorkbenchFunctionCode).toUInt());
        if (!::modbus::base::function_traits::isWriteOperation(fc)) {
            snap.functionCode = fc;
        }
    }
    if (settings->contains(kModbusWorkbenchRadix)) {
        snap.addressRadix = (settings->value(kModbusWorkbenchRadix).toInt() == 16) ? 16 : 10;
    }
    int dataRadix = settings->contains(kModbusWorkbenchDataRadix)
        ? settings->value(kModbusWorkbenchDataRadix).toInt()
        : snap.addressRadix;
    if (dataRadix != 16 && dataRadix != 2) {
        dataRadix = 10;
    }
    snap.registerDataRadix = dataRadix;

    if (settings->contains(kModbusWorkbenchMode)) snap.mode = settings->value(kModbusWorkbenchMode).toInt();
    if (settings->contains(kModbusWorkbenchSlaveId)) snap.slaveId = settings->value(kModbusWorkbenchSlaveId).toInt();
    if (settings->contains(kModbusWorkbenchStartAddress)) {
        snap.startAddress = static_cast<uint16_t>(settings->value(kModbusWorkbenchStartAddress).toUInt());
    }
    if (settings->contains(kModbusWorkbenchQuantity)) snap.quantity = settings->value(kModbusWorkbenchQuantity).toInt();
    if (settings->contains(kModbusWorkbenchPollIntervalMs)) {
        snap.pollIntervalMs = settings->value(kModbusWorkbenchPollIntervalMs).toInt();
    }
    if (settings->contains(kModbusWorkbenchFc05Value)) snap.fc05Value = settings->value(kModbusWorkbenchFc05Value).toBool();
    if (settings->contains(kModbusWorkbenchFc06Value)) snap.fc06Value = settings->value(kModbusWorkbenchFc06Value).toString();
    if (settings->contains(kModbusWorkbenchFc0fValue)) snap.fc0fValue = settings->value(kModbusWorkbenchFc0fValue).toString();
    if (settings->contains(kModbusWorkbenchFc10Value)) snap.fc10Value = settings->value(kModbusWorkbenchFc10Value).toString();
    if (settings->contains(kModbusWorkbenchRawText)) snap.rawText = settings->value(kModbusWorkbenchRawText).toString();
    return snap;
}

void saveWorkbenchSettings(infra::config::ISettingsService* settings,
                           const WorkbenchSettingsSnapshot& snapshot) {
    if (!settings) {
        return;
    }
    using namespace core::common::settings_keys;
    settings->setValue(kModbusWorkbenchMode, snapshot.mode);
    settings->setValue(kModbusWorkbenchSlaveId, snapshot.slaveId);
    settings->setValue(kModbusWorkbenchFunctionCode, snapshot.functionCode);
    settings->setValue(kModbusWorkbenchStartAddress, snapshot.startAddress);
    settings->setValue(kModbusWorkbenchQuantity, snapshot.quantity);
    settings->setValue(kModbusWorkbenchRadix, snapshot.addressRadix);
    settings->setValue(kModbusWorkbenchDataRadix, snapshot.registerDataRadix);
    settings->setValue(kModbusWorkbenchPollIntervalMs, snapshot.pollIntervalMs);
    settings->setValue(kModbusWorkbenchFc05Value, snapshot.fc05Value);
    settings->setValue(kModbusWorkbenchFc06Value, snapshot.fc06Value);
    settings->setValue(kModbusWorkbenchFc0fValue, snapshot.fc0fValue);
    settings->setValue(kModbusWorkbenchFc10Value, snapshot.fc10Value);
    settings->setValue(kModbusWorkbenchRawText, snapshot.rawText);
}

} // namespace ui::application::modbus
