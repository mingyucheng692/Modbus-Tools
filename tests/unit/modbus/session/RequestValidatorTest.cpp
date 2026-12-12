// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "Config.h"
#include "modbus/session/RequestValidator.h"
#include "modbus/base/ModbusFrame.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/base/ModbusConfig.h"

using namespace modbus::base;
using namespace modbus::session::request_validator;

TEST(RequestValidatorTest, AcceptsValidReadHoldingRegisters) {
    const Pdu request(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("00100002"));
    const auto result = validate(request, 1, ModbusMode::TCP);
    EXPECT_TRUE(result.valid) << result.error.toStdString();
    EXPECT_TRUE(result.error.isEmpty());
}

TEST(RequestValidatorTest, RejectsInvalidRtuSlaveId) {
    const Pdu request(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("00100002"));
    // Negative slave ID
    auto result = validate(request, -1, ModbusMode::RTU);
    EXPECT_FALSE(result.valid);
    EXPECT_FALSE(result.error.isEmpty());

    // Slave ID > 247
    result = validate(request, 248, ModbusMode::RTU);
    EXPECT_FALSE(result.valid);
    EXPECT_FALSE(result.error.isEmpty());
}

TEST(RequestValidatorTest, RejectsInvalidReadPayloadLength) {
    // Truncated payload (< 4 bytes)
    const Pdu shortRequest(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("001000"));
    auto result = validate(shortRequest, 1, ModbusMode::TCP);
    EXPECT_FALSE(result.valid);

    // Zero quantity
    const Pdu zeroQtyRequest(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("00100000"));
    result = validate(zeroQtyRequest, 1, ModbusMode::TCP);
    EXPECT_FALSE(result.valid);
}

TEST(RequestValidatorTest, RejectsReadQuantityExceedingLimit) {
    // Read holding registers limit is 125 (0x007D)
    const Pdu tooManyRegisters(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("0000007E"));
    const auto result = validate(tooManyRegisters, 1, ModbusMode::TCP);
    EXPECT_FALSE(result.valid);
}

TEST(RequestValidatorTest, AcceptsValidWriteSingleCoilAndRejectsInvalidValue) {
    // Valid ON (0xFF00)
    const Pdu coilOn(FunctionCode::WriteSingleCoil, QByteArray::fromHex("0001FF00"));
    auto result = validate(coilOn, 1, ModbusMode::TCP);
    EXPECT_TRUE(result.valid);

    // Valid OFF (0x0000)
    const Pdu coilOff(FunctionCode::WriteSingleCoil, QByteArray::fromHex("00010000"));
    result = validate(coilOff, 1, ModbusMode::TCP);
    EXPECT_TRUE(result.valid);

    // Invalid value (0x0100 and 0xAB00 to pin uppercase hex)
    const Pdu invalidCoil(FunctionCode::WriteSingleCoil, QByteArray::fromHex("00010100"));
    result = validate(invalidCoil, 1, ModbusMode::TCP);
    EXPECT_FALSE(result.valid);

    const Pdu invalidHexCoil(FunctionCode::WriteSingleCoil, QByteArray::fromHex("0001AB00"));
    result = validate(invalidHexCoil, 1, ModbusMode::TCP);
    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(result.error.contains(QStringLiteral("0XAB00")) ||
                result.error.contains(QStringLiteral("0xAB00"))) << result.error.toStdString();
}

TEST(RequestValidatorTest, ValidatesWriteMultipleRegisters) {
    // Valid: Start=0, Qty=2, ByteCount=4, Data=4 bytes
    const Pdu validMulti(FunctionCode::WriteMultipleRegisters, QByteArray::fromHex("000000020412345678"));
    auto result = validate(validMulti, 1, ModbusMode::TCP);
    EXPECT_TRUE(result.valid);

    // Mismatched ByteCount: declared 4 bytes but provided only 2 bytes
    const Pdu shortData(FunctionCode::WriteMultipleRegisters, QByteArray::fromHex("00000002041234"));
    result = validate(shortData, 1, ModbusMode::TCP);
    EXPECT_FALSE(result.valid);
}

TEST(RequestValidatorTest, LayeredSlaveIdPolicy_RtuVsTcpBoundary) {
    const Pdu request(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("00100002"));
    // RTU caps at kMaxSlaveId (247)
    EXPECT_TRUE(validate(request, 247, ModbusMode::RTU).valid);
    EXPECT_FALSE(validate(request, 248, ModbusMode::RTU).valid);
    // TCP permits 248..255 at core protocol layer (intentional layered design; app gate caps all modes at 247)
    EXPECT_TRUE(validate(request, 247, ModbusMode::TCP).valid);
    EXPECT_TRUE(validate(request, 248, ModbusMode::TCP).valid);
}

TEST(RequestValidatorTest, RtuAduSizeBoundary) {
    static_assert(config::Modbus::kMaxRtuAduSize == 256);
    static_assert(config::Modbus::kMaxPduDataLength == 252);
    // Max standard FC 0x10 write: qty=123 -> 5 + 246 = 251 data bytes -> RTU ADU = 255 <= 256.
    QByteArray validData(5 + 246, '\x00');
    validData[0] = 0x00;
    validData[1] = 0x00;
    validData[2] = 0x00;
    validData[3] = 0x7B; // 123
    validData[4] = static_cast<char>(246);
    const Pdu maxValidWrite(FunctionCode::WriteMultipleRegisters, validData);
    EXPECT_TRUE(validate(maxValidWrite, 1, ModbusMode::RTU).valid);

    // For standard FCs, data.size() > kMaxPduDataLength (252) rejects 253B payloads
    // before the defense-in-depth rtuAduLength (4 + data.size() > kMaxRtuAduSize) check.
    QByteArray oversizedData(253, '\x00');
    const Pdu oversizedWrite(FunctionCode::WriteMultipleRegisters, oversizedData);
    const auto res = validate(oversizedWrite, 1, ModbusMode::RTU);
    EXPECT_FALSE(res.valid);
    EXPECT_TRUE(res.error.contains(QStringLiteral("PDU data too long"))) << res.error.toStdString();
}
