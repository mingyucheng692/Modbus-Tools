// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include <QCoreApplication>
#include <QEventLoop>
#include <QSignalSpy>
#include <QTimer>
#include <memory>

#include "application/analyzer/FrameAnalyzerPresenter.h"
#include "common/SettingsKeys.h"
#include "mocks/UiTestDoubles.h"
#include "modbus/base/ModbusAduBuilder.h"

#include <QFile>
#include <QTemporaryDir>

using modbus::base::FunctionCode;
using modbus::base::RegisterOrder;
using modbus::parser::ParseResult;
using modbus::parser::ProtocolType;
using ui::application::analyzer::FrameAnalyzerPresenter;

namespace {

bool waitForSpyCount(QSignalSpy& spy, int expectedCount, int timeoutMs = 2000) {
    if (spy.count() >= expectedCount) {
        return true;
    }
    QEventLoop loop;
    QTimer pollTimer;
    pollTimer.setInterval(5);
    QObject::connect(&pollTimer, &QTimer::timeout, &loop, [&]() {
        if (spy.count() >= expectedCount) {
            loop.quit();
        }
    });
    QTimer budgetTimer;
    budgetTimer.setSingleShot(true);
    QObject::connect(&budgetTimer, &QTimer::timeout, &loop, &QEventLoop::quit);
    pollTimer.start();
    budgetTimer.start(timeoutMs);
    loop.exec();
    return spy.count() >= expectedCount;
}

} // namespace

TEST(FrameAnalyzerPresenterTest, EnqueueParse_EmitsParsedResultOnGuiThread) {
    FrameAnalyzerPresenter presenter;
    QSignalSpy finishedSpy(&presenter, &FrameAnalyzerPresenter::parseFinished);
    ASSERT_TRUE(finishedSpy.isValid());

    presenter.enqueueParse(QStringLiteral("01 03 00 00 00 02 C4 0B"),
                           ProtocolType::Rtu, 0, RegisterOrder::ABCD, 42);

    ASSERT_TRUE(waitForSpyCount(finishedSpy, 1));
    const QList<QVariant> args = finishedSpy.takeFirst();
    const auto result = args.at(0).value<ParseResult>();
    const auto requestId = args.at(1).toULongLong();

    EXPECT_EQ(requestId, 42ULL);
    EXPECT_TRUE(result.isValid);
    EXPECT_EQ(result.slaveId, 1);
    EXPECT_EQ(result.functionCode, FunctionCode::ReadHoldingRegisters);
}

TEST(FrameAnalyzerPresenterTest, DestroyImmediatelyAfterEnqueue_NoUseAfterFree) {
    // Regression: enqueueParse previously captured raw `this` in the lambda
    // dispatched onto parseWorker_->thread(). Destroying the presenter before
    // the background worker runs must not touch a dangling presenter pointer.
    for (int iteration = 0; iteration < 20; ++iteration) {
        auto presenter = std::make_unique<FrameAnalyzerPresenter>();
        presenter->enqueueParse(QStringLiteral("01 03 00 00 00 02 C4 0B"),
                                ProtocolType::Rtu, 0, RegisterOrder::ABCD,
                                static_cast<quint64>(iteration + 1));
        presenter->enqueueParse(QStringLiteral("01 03 00 0A 00 01 A4 08"),
                                ProtocolType::Rtu, 10, RegisterOrder::ABCD,
                                static_cast<quint64>(iteration + 101));
        presenter.reset();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    SUCCEED();
}

TEST(FrameAnalyzerPresenterTest, NormalizeFormatSettingsHistoryAndLegacyConfigBoundary) {
    EXPECT_EQ(FrameAnalyzerPresenter::normalizeFrameInput(QStringLiteral("[12:00:00] [RX] 01 03 00 00 00 02 C4 0B")),
              QStringLiteral("010300000002C40B"));
    EXPECT_EQ(FrameAnalyzerPresenter::formatFrameInput(QStringLiteral(":010300000002fa"), ProtocolType::Ascii),
              QStringLiteral(":010300000002FA\r\n"));

    tests::mocks::FakeSettingsService settings;
    FrameAnalyzerPresenter presenter;
    presenter.setSettingsService(&settings);

    ui::application::analyzer::AnalyzerSettingsSnapshot saved;
    saved.startAddress = QStringLiteral("0x10");
    saved.decodeType = modbus::analyzer::RegisterDataType::Float32;
    saved.registerOrder = RegisterOrder::CDAB;
    saved.userHistoryVisible = false;
    presenter.saveSettings(saved);

    const auto loaded = presenter.loadSettings();
    EXPECT_EQ(loaded.startAddress, QStringLiteral("0x10"));
    EXPECT_EQ(loaded.decodeType, modbus::analyzer::RegisterDataType::Float32);
    EXPECT_EQ(loaded.registerOrder, RegisterOrder::CDAB);
    EXPECT_FALSE(loaded.userHistoryVisible);

    // Consecutive identical frames deduplicate in history.
    ParseResult first;
    first.isValid = true;
    first.protocol = ProtocolType::Rtu;
    first.rawFrame = QByteArray::fromHex("010302000A");
    presenter.recordHistory(first);
    presenter.recordHistory(first);
    EXPECT_EQ(presenter.historyEntries().size(), 1);

    // Legacy "displayMode": "signed" maps cleanly at import boundary.
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString jsonPath = tempDir.filePath(QStringLiteral("legacy.json"));
    QFile file(jsonPath);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(R"({"startAddress":"10","displayMode":"signed","metadata":{}})");
    file.close();

    const auto imported = presenter.importMetadataConfig(jsonPath);
    ASSERT_TRUE(imported.success);
    ASSERT_TRUE(imported.defaultDecodeType.has_value());
    EXPECT_EQ(*imported.defaultDecodeType, modbus::analyzer::RegisterDataType::Int16);
}

TEST(FrameAnalyzerPresenterTest, AnalyzerModeTransitionsAndStaleRequestGating) {
    using ui::application::analyzer::AnalyzerMode;
    using ui::application::analyzer::ManualParseRequest;

    FrameAnalyzerPresenter presenter;
    EXPECT_EQ(presenter.mode(), AnalyzerMode::ManualIdle);
    EXPECT_TRUE(FrameAnalyzerPresenter::looksLikePasteableFrame(QStringLiteral("01 03 00 00")));
    EXPECT_FALSE(FrameAnalyzerPresenter::looksLikePasteableFrame(QStringLiteral("01 03")));

    QSignalSpy settledSpy(&presenter, &FrameAnalyzerPresenter::manualParseSettled);
    QSignalSpy rawSpy(&presenter, &FrameAnalyzerPresenter::parseFinished);

    QString error;
    ASSERT_TRUE(presenter.submitManualParse(
        ManualParseRequest{QStringLiteral("01 03 02 00 64 B9 AF"), ProtocolType::Rtu, QStringLiteral("0"), RegisterOrder::ABCD, true, true},
        &error));
    EXPECT_EQ(presenter.mode(), AnalyzerMode::ManualParsing);

    // Live PDU supersedes in-flight manual parse and switches mode to LiveActive.
    const ::modbus::base::Pdu livePdu(FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("04006400C8"));
    const auto outcome = presenter.handleLivePdu(livePdu, ProtocolType::Rtu, 10);
    EXPECT_EQ(presenter.mode(), AnalyzerMode::LiveActive);
    EXPECT_TRUE(outcome.shouldUpdateDisplay);
    EXPECT_TRUE(outcome.shouldRenderFullTable);

    // Old worker parse finishes later: raw relay fires, but settled UI signal must NOT fire.
    ASSERT_TRUE(waitForSpyCount(rawSpy, 1));
    EXPECT_EQ(settledSpy.count(), 0);

    // Pause / resume and exit live retains lastLiveResult as currentResult.
    presenter.setLivePaused(true);
    EXPECT_EQ(presenter.mode(), AnalyzerMode::LivePaused);
    const auto pausedOutcome = presenter.handleLivePdu(livePdu, ProtocolType::Rtu, 10);
    EXPECT_FALSE(pausedOutcome.shouldUpdateDisplay);

    const auto retained = presenter.resetSession(false);
    EXPECT_EQ(presenter.mode(), AnalyzerMode::ManualIdle);
    ASSERT_TRUE(retained.has_value());
    EXPECT_TRUE(retained->isValid);
    EXPECT_TRUE(presenter.currentResult().isValid);

    const auto cleared = presenter.resetSession(true);
    EXPECT_FALSE(cleared.has_value());
    EXPECT_FALSE(presenter.currentResult().isValid);
}

TEST(FrameAnalyzerPresenterTest, AddressBaseMappingPreviewConversionAndJsonRoundTrip) {
    using ::modbus::address::AddressBase;
    FrameAnalyzerPresenter presenter;
    uint16_t pdu = 0;
    QString err;

    ASSERT_TRUE(presenter.parseStartAddress(QStringLiteral("0"), &pdu, &err, AddressBase::Offset0Based));
    EXPECT_EQ(pdu, 0);
    ASSERT_TRUE(presenter.parseStartAddress(QStringLiteral("0x10"), &pdu, &err, AddressBase::Offset0Based));
    EXPECT_EQ(pdu, 16);
    ASSERT_TRUE(presenter.parseStartAddress(QStringLiteral("10H"), &pdu, &err, AddressBase::Offset0Based));
    EXPECT_EQ(pdu, 16);
    EXPECT_FALSE(presenter.parseStartAddress(QStringLiteral("65536"), &pdu, &err, AddressBase::Offset0Based));

    EXPECT_FALSE(presenter.parseStartAddress(QStringLiteral("0"), &pdu, &err, AddressBase::PlcAddress1Based));
    ASSERT_TRUE(presenter.parseStartAddress(QStringLiteral("1"), &pdu, &err, AddressBase::PlcAddress1Based));
    EXPECT_EQ(pdu, 0);
    ASSERT_TRUE(presenter.parseStartAddress(QStringLiteral("40001"), &pdu, &err, AddressBase::PlcAddress1Based));
    EXPECT_EQ(pdu, 0);
    ASSERT_TRUE(presenter.parseStartAddress(QStringLiteral("0x0001"), &pdu, &err, AddressBase::PlcAddress1Based));
    EXPECT_EQ(pdu, 0);

    EXPECT_EQ(FrameAnalyzerPresenter::formatStartAddressPreview(std::nullopt), QStringLiteral("PDU: --"));
    EXPECT_EQ(FrameAnalyzerPresenter::formatStartAddressPreview(16), QStringLiteral("PDU: 0x0010 (16)"));

    EXPECT_EQ(FrameAnalyzerPresenter::formatStartAddressForBaseChange(
                  QStringLiteral("0"), AddressBase::Offset0Based, AddressBase::PlcAddress1Based),
              QStringLiteral("1"));
    EXPECT_EQ(FrameAnalyzerPresenter::formatStartAddressForBaseChange(
                  QStringLiteral("0x000A"), AddressBase::Offset0Based, AddressBase::PlcAddress1Based),
              QStringLiteral("0x000B"));
    EXPECT_EQ(FrameAnalyzerPresenter::formatStartAddressForBaseChange(
                  QStringLiteral("40001"), AddressBase::PlcAddress1Based, AddressBase::Offset0Based),
              QStringLiteral("0"));
    EXPECT_EQ(FrameAnalyzerPresenter::formatStartAddressForBaseChange(
                  QStringLiteral("invalid"), AddressBase::Offset0Based, AddressBase::PlcAddress1Based),
              QStringLiteral("invalid"));

    EXPECT_EQ(FrameAnalyzerPresenter::canonicalStartAddressForExport(
                  QStringLiteral("1"), AddressBase::PlcAddress1Based),
              QStringLiteral("0"));
    EXPECT_EQ(FrameAnalyzerPresenter::canonicalStartAddressForExport(
                  QStringLiteral("40005"), AddressBase::PlcAddress1Based),
              QStringLiteral("4"));

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString jsonPath = tempDir.filePath(QStringLiteral("addr_base.json"));
    ASSERT_TRUE(presenter.exportMetadataConfig(
        jsonPath,
        FrameAnalyzerPresenter::canonicalStartAddressForExport(QStringLiteral("11"), AddressBase::PlcAddress1Based),
        ::modbus::analyzer::RegisterDataType::UInt16,
        {},
        &err));
    const auto imported0 = presenter.importMetadataConfig(jsonPath, AddressBase::Offset0Based);
    ASSERT_TRUE(imported0.success);
    EXPECT_EQ(imported0.startAddress, QStringLiteral("10"));
    const auto imported1 = presenter.importMetadataConfig(jsonPath, AddressBase::PlcAddress1Based);
    ASSERT_TRUE(imported1.success);
    EXPECT_EQ(imported1.startAddress, QStringLiteral("11"));

    tests::mocks::FakeSettingsService settings1Based;
    settings1Based.setValue(QString::fromLatin1(core::common::settings_keys::kModbusAddressBase), 1);
    FrameAnalyzerPresenter presenter1Based;
    presenter1Based.setSettingsService(&settings1Based);
    EXPECT_EQ(presenter1Based.loadSettings().startAddress, QStringLiteral("1"));

    // Cross-session config mismatch: "0" left from 0-based mode converts to "1" (PDU 0) in 1-based mode.
    settings1Based.setValue(QString::fromLatin1(core::common::settings_keys::kFrameAnalyzerStartAddr),
                            QStringLiteral("0"));
    EXPECT_EQ(presenter1Based.loadSettings().startAddress, QStringLiteral("1"));
    settings1Based.setValue(QString::fromLatin1(core::common::settings_keys::kFrameAnalyzerStartAddr),
                            QStringLiteral("garbage"));
    EXPECT_EQ(presenter1Based.loadSettings().startAddress, QStringLiteral("1"));
}
