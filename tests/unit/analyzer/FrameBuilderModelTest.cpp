// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "analyzer/FrameBuilderModel.h"

using namespace modbus::analyzer::frame_builder;

TEST(FrameBuilderModelTest, FormRulesCoverReadAndWriteFunctionCodes) {
    const auto fc01 = evaluateFormRules(modbus::base::FunctionCode::ReadCoils);
    EXPECT_TRUE(fc01.showQuantity);
    EXPECT_EQ(fc01.maxQuantity, 2000);
    EXPECT_FALSE(fc01.showWriteData);

    const auto fc05 = evaluateFormRules(modbus::base::FunctionCode::WriteSingleCoil);
    EXPECT_FALSE(fc05.showQuantity);
    EXPECT_TRUE(fc05.showWriteData);

    const auto fc0f = evaluateFormRules(modbus::base::FunctionCode::WriteMultipleCoils);
    EXPECT_TRUE(fc0f.showQuantity);
    EXPECT_EQ(fc0f.maxQuantity, 1968);
    EXPECT_TRUE(fc0f.showWriteData);

    const auto fc10 = evaluateFormRules(modbus::base::FunctionCode::WriteMultipleRegisters);
    EXPECT_TRUE(fc10.showQuantity);
    EXPECT_EQ(fc10.maxQuantity, 123);
    EXPECT_TRUE(fc10.showWriteData);
}

TEST(FrameBuilderModelTest, BuildRtuTcpAsciiFramesAndCopyFormats) {
    FrameBuildRequest rtuReq;
    rtuReq.protocol = ::modbus::base::ModbusMode::RTU;
    rtuReq.slaveIdText = QStringLiteral("1");
    rtuReq.functionCode = modbus::base::FunctionCode::ReadHoldingRegisters;
    rtuReq.startAddressText = QStringLiteral("0x0000");
    rtuReq.quantity = 2;

    const auto rtuOut = buildFrame(rtuReq);
    ASSERT_TRUE(rtuOut.isValid);
    EXPECT_EQ(rtuOut.spacedHex, QStringLiteral("01 03 00 00 00 02 C4 0B"));
    EXPECT_EQ(rtuOut.fieldRows.size(), 5);
    EXPECT_EQ(formatHexCopy(rtuOut.adu, ::modbus::base::ModbusMode::RTU, false), QStringLiteral("010300000002C40B"));
    EXPECT_TRUE(formatCArrayCopy(rtuOut.adu, ::modbus::base::ModbusMode::RTU).contains(QStringLiteral("const uint8_t frame[8]")));

    FrameBuildRequest tcpReq = rtuReq;
    tcpReq.protocol = ::modbus::base::ModbusMode::TCP;
    tcpReq.slaveIdText = QStringLiteral("250");
    const auto tcpOut = buildFrame(tcpReq);
    ASSERT_TRUE(tcpOut.isValid);
    EXPECT_EQ(tcpOut.fieldRows.size(), 7);
    EXPECT_EQ(tcpOut.adu.size(), 12);

    FrameBuildRequest asciiReq = rtuReq;
    asciiReq.protocol = ::modbus::base::ModbusMode::ASCII;
    const auto asciiOut = buildFrame(asciiReq);
    ASSERT_TRUE(asciiOut.isValid);
    EXPECT_TRUE(asciiOut.spacedHex.startsWith(QLatin1Char(':')));
    EXPECT_EQ(asciiOut.fieldRows.size(), 7);
    EXPECT_TRUE(formatCArrayCopy(asciiOut.adu, ::modbus::base::ModbusMode::ASCII).contains(QStringLiteral("const char frame[]")));
}

TEST(FrameBuilderModelTest, WriteCoilMaskingAndValidationBoundaries) {
    FrameBuildRequest coilWrite;
    coilWrite.functionCode = modbus::base::FunctionCode::WriteMultipleCoils;
    coilWrite.startAddressText = QStringLiteral("0");
    coilWrite.slaveIdText = QStringLiteral("1");
    coilWrite.quantity = 5;
    coilWrite.dataFormatIndex = 0;
    coilWrite.writeDataText = QStringLiteral("FF");

    const auto maskedOut = buildFrame(coilWrite);
    ASSERT_TRUE(maskedOut.isValid);
    EXPECT_EQ(static_cast<uint8_t>(maskedOut.adu.at(7)), 0x1F);

    FrameBuildRequest badId = coilWrite;
    badId.slaveIdText = QStringLiteral("248");
    EXPECT_FALSE(buildFrame(badId).isValid);

    FrameBuildRequest wrapAddr;
    wrapAddr.slaveIdText = QStringLiteral("1");
    wrapAddr.functionCode = modbus::base::FunctionCode::ReadHoldingRegisters;
    wrapAddr.startAddressText = QStringLiteral("65535");
    wrapAddr.quantity = 2;
    EXPECT_FALSE(buildFrame(wrapAddr).isValid);
}

TEST(FrameBuilderModelTest, BreakdownDescriptionsPreserveCaseAndSplitAsciiWrites) {
    FrameBuildRequest req;
    req.protocol = ::modbus::base::ModbusMode::TCP;
    req.slaveIdText = QStringLiteral("1");
    req.functionCode = modbus::base::FunctionCode::ReadHoldingRegisters;
    req.startAddressText = QStringLiteral("0x1F");
    req.quantity = 30;

    const auto tcpOut = buildFrame(req);
    ASSERT_TRUE(tcpOut.isValid);
    ASSERT_GE(tcpOut.fieldRows.size(), 7);
    EXPECT_EQ(tcpOut.fieldRows[5].description, QStringLiteral("Address 31 (0x001F)"));
    EXPECT_EQ(tcpOut.fieldRows[6].description, QStringLiteral("30 registers (0x001E)"));

    FrameBuildRequest asciiWrite;
    asciiWrite.protocol = ::modbus::base::ModbusMode::ASCII;
    asciiWrite.slaveIdText = QStringLiteral("1");
    asciiWrite.functionCode = modbus::base::FunctionCode::WriteMultipleRegisters;
    asciiWrite.startAddressText = QStringLiteral("0x0010");
    asciiWrite.quantity = 2;
    asciiWrite.dataFormatIndex = 0;
    asciiWrite.writeDataText = QStringLiteral("12 34 56 78");

    const auto asciiOut = buildFrame(asciiWrite);
    ASSERT_TRUE(asciiOut.isValid);
    ASSERT_EQ(asciiOut.fieldRows.size(), 9);
    EXPECT_EQ(asciiOut.fieldRows[3].field, QStringLiteral("Start Address"));
    EXPECT_EQ(asciiOut.fieldRows[4].field, QStringLiteral("Quantity"));
    EXPECT_EQ(asciiOut.fieldRows[5].field, QStringLiteral("Byte Count"));
    EXPECT_EQ(asciiOut.fieldRows[6].field, QStringLiteral("Write Payload"));
}
