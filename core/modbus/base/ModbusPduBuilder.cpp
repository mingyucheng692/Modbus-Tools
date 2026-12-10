// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusPduBuilder.h"
#include "ModbusAddressRange.h"
#include "ModbusEndianCodec.h"
#include "ModbusFunctionTraits.h"
#include "common/HexFormat.h"
#include <QCoreApplication>

namespace modbus::base {

namespace {

void setAddressRangeOverflowError(int startAddress, int quantity, QString* errorOut) {
    if (errorOut) {
        *errorOut = QCoreApplication::translate("ModbusPduBuilder",
            "Address range overflow: start %1 + quantity %2 exceeds 65536")
                        .arg(startAddress)
                        .arg(quantity);
    }
}

} // namespace

QByteArray coilValueBytes(bool on) {
    QByteArray bytes;
    bytes.reserve(2);
    appendBigEndian(bytes, on ? kCoilOnValue : kCoilOffValue);
    return bytes;
}

std::optional<Pdu> pdu_builder::buildReadRequest(FunctionCode fc, int startAddress, int quantity,
                                                  QString* errorOut) {
    if (startAddress < 0 || startAddress > 0xFFFF) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid start address");
        return std::nullopt;
    }
    const int maxQuantity = function_traits::maxAllowedQuantity(fc);
    if (quantity <= 0 || quantity > maxQuantity) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ModbusPduBuilder",
                "Invalid quantity for function code 0x%1 (allowed 1-%2)")
                            .arg(::core::common::hex::hexPadded(static_cast<uint8_t>(fc), 2))
                            .arg(maxQuantity);
        }
        return std::nullopt;
    }
    // Renamed and negated from addressRangeOverflows; quantity >= 1 is guarded above.
    if (!address_range::isAddressRangeValid(static_cast<uint16_t>(startAddress), static_cast<uint16_t>(quantity))) {
        setAddressRangeOverflowError(startAddress, quantity, errorOut);
        return std::nullopt;
    }

    QByteArray data;
    data.resize(4);
    writeBigEndian(data, 0, static_cast<uint16_t>(startAddress));
    writeBigEndian(data, 2, static_cast<uint16_t>(quantity));

    return Pdu(fc, data);
}

std::optional<Pdu> pdu_builder::buildWriteRequest(FunctionCode fc, int startAddress, int quantity,
                                                   const QByteArray& rawData, QString* errorOut) {
    const uint8_t fcValue = static_cast<uint8_t>(fc);

    if (fcValue == 0x05) {
        if (rawData.isEmpty()) {
            // An empty payload used to silently write coil OFF; reject it so
            // a malformed request never reaches the wire as a real write.
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Missing coil value for 0x05");
            }
            return std::nullopt;
        }
        // value: 0xFF00 = ON, 0x0000 = OFF
        bool value = false;
        if (rawData.size() >= 2) {
            // Triage #3 (Appendix A, case 1: rawData.size() >= 2 guarded above)
            uint16_t raw = 0;
            if (!readBigEndian(rawData, 0, raw)) {
                return std::nullopt;
            }
            value = (raw == kCoilOnValue);
        } else if (rawData.size() == 1) {
            value = (static_cast<uint8_t>(rawData[0]) != 0x00);
        }
        return buildWriteSingleCoil(startAddress, value, errorOut);
    }

    if (fcValue == 0x06) {
        uint16_t val = 0;
        if (rawData.size() == 1) {
            val = static_cast<uint8_t>(rawData[0]);
        } else if (rawData.size() >= 2) {
            // Triage #4 (Appendix A, case 1: rawData.size() >= 2 guarded above)
            if (!readBigEndian(rawData, 0, val)) {
                return std::nullopt;
            }
        }
        return buildWriteSingleRegister(startAddress, val, errorOut);
    }

    if (fcValue == 0x0F) {
        return buildWriteMultipleCoils(startAddress, quantity, rawData, errorOut);
    }

    if (fcValue == 0x10) {
        return buildWriteMultipleRegisters(startAddress, quantity, rawData, errorOut);
    }

    if (errorOut) {
        *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Unsupported function code");
    }
    return std::nullopt;
}

std::optional<Pdu> pdu_builder::buildWriteSingleCoil(int startAddress, bool value,
                                                      QString* errorOut) {
    if (startAddress < 0 || startAddress > 0xFFFF) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid start address");
        return std::nullopt;
    }

    QByteArray data;
    data.resize(4);
    writeBigEndian(data, 0, static_cast<uint16_t>(startAddress));
    const uint16_t coilValue = value ? kCoilOnValue : kCoilOffValue;
    writeBigEndian(data, 2, coilValue);

    return Pdu(FunctionCode::WriteSingleCoil, data);
}

std::optional<Pdu> pdu_builder::buildWriteSingleRegister(int startAddress, uint16_t value,
                                                         QString* errorOut) {
    if (startAddress < 0 || startAddress > 0xFFFF) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid start address");
        return std::nullopt;
    }

    QByteArray data;
    data.resize(4);
    writeBigEndian(data, 0, static_cast<uint16_t>(startAddress));
    writeBigEndian(data, 2, value);

    return Pdu(FunctionCode::WriteSingleRegister, data);
}

std::optional<Pdu> pdu_builder::buildWriteMultipleCoils(int startAddress, int quantity,
                                                         const QByteArray& packedData,
                                                         QString* errorOut) {
    if (startAddress < 0 || startAddress > 0xFFFF) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid start address");
        return std::nullopt;
    }
    const int maxQuantity = function_traits::maxAllowedQuantity(FunctionCode::WriteMultipleCoils);
    if (quantity <= 0 || quantity > maxQuantity) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid quantity for 0x0F");
        return std::nullopt;
    }
    // Renamed and negated from addressRangeOverflows; quantity >= 1 is guarded above.
    if (!address_range::isAddressRangeValid(static_cast<uint16_t>(startAddress), static_cast<uint16_t>(quantity))) {
        setAddressRangeOverflowError(startAddress, quantity, errorOut);
        return std::nullopt;
    }

    const int expectedBytes = function_traits::coilByteCount(static_cast<uint16_t>(quantity));
    if (packedData.size() != expectedBytes) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Data length mismatch for 0x0F");
        return std::nullopt;
    }

    QByteArray data;
    data.reserve(5 + packedData.size());

    // Address (2 bytes)
    appendBigEndian(data, static_cast<uint16_t>(startAddress));

    // Quantity (2 bytes)
    appendBigEndian(data, static_cast<uint16_t>(quantity));

    // Byte Count (1 byte)
    data.append(static_cast<char>(expectedBytes));

    // Data
    data.append(packedData);

    return Pdu(FunctionCode::WriteMultipleCoils, data);
}

std::optional<Pdu> pdu_builder::buildWriteMultipleRegisters(int startAddress, int quantity,
                                                            const QByteArray& packedData,
                                                            QString* errorOut) {
    if (startAddress < 0 || startAddress > 0xFFFF) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid start address");
        return std::nullopt;
    }
    const int maxQuantity = function_traits::maxAllowedQuantity(FunctionCode::WriteMultipleRegisters);
    if (quantity <= 0 || quantity > maxQuantity) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Invalid quantity for 0x10");
        return std::nullopt;
    }
    // Renamed and negated from addressRangeOverflows; quantity >= 1 is guarded above.
    if (!address_range::isAddressRangeValid(static_cast<uint16_t>(startAddress), static_cast<uint16_t>(quantity))) {
        setAddressRangeOverflowError(startAddress, quantity, errorOut);
        return std::nullopt;
    }

    if (packedData.size() != quantity * 2) {
        if (errorOut) *errorOut = QCoreApplication::translate("ModbusPduBuilder", "Data length mismatch for 0x10");
        return std::nullopt;
    }

    QByteArray data;
    data.reserve(5 + packedData.size());

    // Address (2 bytes)
    appendBigEndian(data, static_cast<uint16_t>(startAddress));

    // Quantity (2 bytes)
    appendBigEndian(data, static_cast<uint16_t>(quantity));

    // Byte Count (1 byte)
    data.append(static_cast<char>(quantity * 2));

    // Data
    data.append(packedData);

    return Pdu(FunctionCode::WriteMultipleRegisters, data);
}

} // namespace modbus::base
