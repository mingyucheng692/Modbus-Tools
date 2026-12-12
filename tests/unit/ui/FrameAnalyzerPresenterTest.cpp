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
