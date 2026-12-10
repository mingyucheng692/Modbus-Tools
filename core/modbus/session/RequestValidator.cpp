// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "RequestValidator.h"
#include "../base/ModbusAddressRange.h"
#include "../base/ModbusEndianCodec.h"
#include "../base/ModbusFrame.h"
#include "../base/ModbusFunctionTraits.h"
#include "../base/ModbusPduBuilder.h"
#include "Config.h"
#include "common/HexFormat.h"
#include <QCoreApplication>
#include <QtEndian>
#include <cstring>

namespace modbus::session::request_validator {

// Layered slave-id policy: enforces protocol floor (rejects > kMaxSlaveId only for RTU;
// TCP allows 0..255). Application-layer validateBroadcastGate() adds an unconditional <= 247 policy.
Result validate(const base::Pdu& request, int slaveId, base::ModbusMode mode)
{
    if (mode == base::ModbusMode::RTU &&
        (slaveId < config::Modbus::kMinSlaveId ||
         slaveId > config::Modbus::kMaxSlaveId)) {
        return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Invalid RTU slave id: %1").arg(slaveId)};
    }

    const QByteArray& data = request.data();
    if (data.size() > config::Modbus::kMaxPduDataLength) {
        return {false, QCoreApplication::translate("modbus::session::RequestValidator", "PDU data too long: %1 bytes").arg(data.size())};
    }

    uint16_t quantity = 0;
    uint16_t startAddress = 0;
    uint16_t value = 0;
    uint8_t declaredByteCount = 0;
    switch (request.functionCode()) {
    case base::FunctionCode::ReadCoils:
    case base::FunctionCode::ReadDiscreteInputs:
    case base::FunctionCode::ReadHoldingRegisters:
    case base::FunctionCode::ReadInputRegisters:
        if (data.size() != 4 ||
            !modbus::base::readBigEndian<uint16_t>(data, 0, startAddress) ||
            !modbus::base::readBigEndian<uint16_t>(data, 2, quantity)) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Invalid read request payload length: %1").arg(data.size())};
        }
        if (quantity < config::Modbus::kMinQuantity) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Read quantity must be at least %1")
                .arg(config::Modbus::kMinQuantity)};
        }
        if (!base::address_range::isAddressRangeValid(startAddress, quantity)) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Read address range exceeds limit: start=%1 quantity=%2")
                .arg(startAddress)
                .arg(quantity)};
        }
        if ((request.functionCode() == base::FunctionCode::ReadCoils ||
             request.functionCode() == base::FunctionCode::ReadDiscreteInputs) &&
            quantity > config::Modbus::kMaxReadBitsQuantity) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Read bit quantity exceeds limit: %1").arg(quantity)};
        }
        if ((request.functionCode() == base::FunctionCode::ReadHoldingRegisters ||
             request.functionCode() == base::FunctionCode::ReadInputRegisters) &&
            quantity > config::Modbus::kMaxReadQuantity) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Read register quantity exceeds limit: %1").arg(quantity)};
        }
        break;
    case base::FunctionCode::WriteSingleCoil:
    case base::FunctionCode::WriteSingleRegister:
        if (data.size() != 4 ||
            !modbus::base::readBigEndian<uint16_t>(data, 0, startAddress) ||
            !modbus::base::readBigEndian<uint16_t>(data, 2, value)) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Invalid write-single request payload length: %1").arg(data.size())};
        }
        if (!base::address_range::isAddressRangeValid(startAddress, 1)) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write address out of range: %1").arg(startAddress)};
        }
        if (request.functionCode() == base::FunctionCode::WriteSingleCoil &&
            value != base::kCoilOffValue && value != base::kCoilOnValue) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Invalid single coil value: 0x%1")
                .arg(::core::common::hex::hexPadded(value, 4))
                .toUpper()};
        }
        break;
    case base::FunctionCode::WriteMultipleCoils:
    case base::FunctionCode::WriteMultipleRegisters:
        if (data.size() < 5 ||
            !modbus::base::readBigEndian<uint16_t>(data, 0, startAddress) ||
            !modbus::base::readBigEndian<uint16_t>(data, 2, quantity)) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Invalid write-multiple request payload length: %1").arg(data.size())};
        }
        declaredByteCount = static_cast<uint8_t>(data[4]);
        if (quantity < config::Modbus::kMinQuantity) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write quantity must be at least %1")
                .arg(config::Modbus::kMinQuantity)};
        }
        if (!base::address_range::isAddressRangeValid(startAddress, quantity)) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write address range exceeds limit: start=%1 quantity=%2")
                .arg(startAddress)
                .arg(quantity)};
        }
        if (static_cast<int>(declaredByteCount) != data.size() - 5) {
            return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write request byte count mismatch: declared %1, actual %2")
                .arg(declaredByteCount)
                .arg(data.size() - 5)};
        }
        if (request.functionCode() == base::FunctionCode::WriteMultipleCoils) {
            if (quantity > config::Modbus::kMaxWriteCoilsQuantity) {
                return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write coil quantity exceeds limit: %1").arg(quantity)};
            }
            const int expectedByteCount = base::function_traits::coilByteCount(quantity);
            if (declaredByteCount != expectedByteCount) {
                return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write coil byte count mismatch: declared %1, expected %2")
                    .arg(declaredByteCount)
                    .arg(expectedByteCount)};
            }
        } else {
            if (quantity > config::Modbus::kMaxWriteRegistersQuantity) {
                return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write register quantity exceeds limit: %1").arg(quantity)};
            }
            const int expectedByteCount = static_cast<int>(quantity) * 2;
            if (declaredByteCount != expectedByteCount) {
                return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Write register byte count mismatch: declared %1, expected %2")
                    .arg(declaredByteCount)
                    .arg(expectedByteCount)};
            }
        }
        break;
    default:
        return {false, QCoreApplication::translate("modbus::session::RequestValidator", "Unsupported function code: 0x%1")
            .arg(::core::common::hex::hexPadded(static_cast<uint8_t>(request.functionCode()), 2))
            .toUpper()};
    }

    const int tcpMbapLength = 2 + data.size();
    if (tcpMbapLength > config::Modbus::kMaxTcpMbapLength) {
        return {false, QCoreApplication::translate("modbus::session::RequestValidator", "TCP MBAP length exceeds limit: %1").arg(tcpMbapLength)};
    }

    const int rtuAduLength = 4 + data.size();
    if (rtuAduLength > config::Modbus::kMaxRtuAduSize) {
        return {false, QCoreApplication::translate("modbus::session::RequestValidator", "RTU ADU length exceeds limit: %1").arg(rtuAduLength)};
    }

    return {true, QString()};
}

} // namespace modbus::session::request_validator
