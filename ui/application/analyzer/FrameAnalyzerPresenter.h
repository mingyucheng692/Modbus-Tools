// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>
#include <memory>
#include <optional>
#include "analyzer/AnalyzerCommon.h"
#include "analyzer/FrameProjection.h"
#include "analyzer/ValueFormatter.h"
#include "modbus/base/ModbusAddressMapping.h"
#include "modbus/base/ModbusFrame.h"
#include "modbus/base/ModbusTypes.h"
#include "modbus/parser/ModbusFrameParser.h"

namespace infra::config {
class ISettingsService;
}

namespace modbus::parser {
class FrameParseWorker;
}

namespace ui::application::analyzer {

enum class AnalyzerMode {
    ManualIdle,
    ManualParsing,
    LiveActive,
    LivePaused
};

struct ManualParseRequest {
    QString rawInput;
    ::modbus::parser::ProtocolType protocol = ::modbus::parser::ProtocolType::Unknown;
    QString startAddressText;
    ::modbus::base::RegisterOrder order = ::modbus::base::RegisterOrder::ABCD;
    bool recordHistory = true;
    bool autoSelectTab = true;
    ::modbus::address::AddressBase addressBase = ::modbus::address::AddressBase::Offset0Based;
};

struct LivePduOutcome {
    ::modbus::parser::ParseResult result;
    ::modbus::analyzer::FrameSummaryData summary;
    bool shouldUpdateDisplay = false;
    bool shouldRenderFullTable = false;
};

struct AnalyzerSettingsSnapshot {
    QString startAddress;
    ::modbus::analyzer::RegisterDataType decodeType = ::modbus::analyzer::RegisterDataType::UInt16;
    ::modbus::base::RegisterOrder registerOrder = ::modbus::base::RegisterOrder::ABCD;
    bool userHistoryVisible = true;
    ::modbus::address::AddressBase addressBase = ::modbus::address::AddressBase::Offset0Based;
};

struct MetadataConfigImportResult {
    bool success = false;
    QString error;
    QString startAddress;
    std::optional<::modbus::analyzer::RegisterDataType> defaultDecodeType;
    QMap<uint16_t, ::modbus::analyzer::DataMetadata> metadata;
};

// Role: Owns the background parse worker, input normalization, settings/config orchestration,
//       live PDU dissection, structure/summary projection, and deduplicated history state.
// Thread-safety: Single-threaded (bound to GUI thread); cross-thread worker calls queued.
// Ownership: Owned by QObject parent (FrameAnalyzerView); manages background worker and QThread.
class FrameAnalyzerPresenter : public QObject {
    Q_OBJECT
public:
    explicit FrameAnalyzerPresenter(QObject* parent = nullptr);
    ~FrameAnalyzerPresenter() override;

    void setSettingsService(infra::config::ISettingsService* settingsService);

    // Queues a parse request onto the worker thread; input must be pre-normalized hex string.
    void enqueueParse(const QString& input,
                      ::modbus::parser::ProtocolType type,
                      uint16_t startAddress,
                      ::modbus::base::RegisterOrder order,
                      quint64 requestId);

    [[nodiscard]] static QString normalizeFrameInput(const QString& rawInput);
    [[nodiscard]] static QString formatFrameInput(const QString& rawInput,
                                                  ::modbus::parser::ProtocolType protocol);
    [[nodiscard]] static bool looksLikePasteableFrame(const QString& text);

    [[nodiscard]] AnalyzerSettingsSnapshot loadSettings() const;
    void saveSettings(const AnalyzerSettingsSnapshot& settings) const;

    [[nodiscard]] bool parseStartAddress(const QString& text,
                                         uint16_t* addressOut,
                                         QString* errorOut = nullptr,
                                         ::modbus::address::AddressBase addressBase = ::modbus::address::AddressBase::Offset0Based) const;
    [[nodiscard]] static QString formatStartAddressPreview(std::optional<uint16_t> pduAddress);
    [[nodiscard]] static QString formatStartAddressForBaseChange(const QString& currentText,
                                                                 ::modbus::address::AddressBase oldBase,
                                                                 ::modbus::address::AddressBase newBase);
    [[nodiscard]] static QString canonicalStartAddressForExport(const QString& text,
                                                                ::modbus::address::AddressBase addressBase);
    [[nodiscard]] static QString formatSummaryStripText(const ::modbus::analyzer::FrameSummaryData& summary);

    [[nodiscard]] bool submitManualParse(const ManualParseRequest& request,
                                         QString* errorOut = nullptr);
    [[nodiscard]] bool submitManualParse(const QString& rawInput,
                                         ::modbus::parser::ProtocolType protocol,
                                         const QString& startAddressText,
                                         ::modbus::base::RegisterOrder order,
                                         QString* errorOut = nullptr);

    void cancelPendingManualParse() noexcept;
    [[nodiscard]] std::optional<::modbus::parser::ParseResult> resetSession(bool clearLastLive);
    [[nodiscard]] LivePduOutcome handleLivePdu(const ::modbus::base::Pdu& pdu,
                                               ::modbus::parser::ProtocolType protocol,
                                               uint16_t startAddress);
    void setLivePaused(bool paused) noexcept;
    [[nodiscard]] std::optional<::modbus::parser::ParseResult> selectHistoryEntry(int row);

    [[nodiscard]] AnalyzerMode mode() const noexcept { return mode_; }
    [[nodiscard]] bool isLiveMode() const noexcept {
        return mode_ == AnalyzerMode::LiveActive || mode_ == AnalyzerMode::LivePaused;
    }
    [[nodiscard]] bool isLivePaused() const noexcept { return mode_ == AnalyzerMode::LivePaused; }
    [[nodiscard]] bool isParsing() const noexcept { return mode_ == AnalyzerMode::ManualParsing; }
    [[nodiscard]] const ::modbus::parser::ParseResult& currentResult() const noexcept { return currentResult_; }
    [[nodiscard]] const ::modbus::parser::ParseResult& lastLiveResult() const noexcept { return lastLiveResult_; }
    [[nodiscard]] const ::modbus::parser::ParseResult& activeResult() const noexcept {
        return (isLiveMode() && lastLiveResult_.isValid) ? lastLiveResult_ : currentResult_;
    }

    [[nodiscard]] quint64 nextRequestId() noexcept { return ++latestRequestId_; }
    [[nodiscard]] quint64 latestRequestId() const noexcept { return latestRequestId_; }

    [[nodiscard]] ::modbus::parser::ParseResult parseLivePdu(const ::modbus::base::Pdu& pdu,
                                                             ::modbus::parser::ProtocolType protocol,
                                                             uint16_t startAddress) const;

    [[nodiscard]] ::modbus::analyzer::value_formatter::FrameDecodeEvaluation evaluateCapability(
        const ::modbus::parser::ParseResult& result) const;
    [[nodiscard]] ::modbus::analyzer::StructureNode buildStructureTree(
        const ::modbus::parser::ParseResult& result,
        bool isLiveMode) const;
    [[nodiscard]] ::modbus::analyzer::FrameSummaryData buildSummary(
        const ::modbus::parser::ParseResult& result,
        bool isLiveMode) const;

    [[nodiscard]] MetadataConfigImportResult importMetadataConfig(
        const QString& filePath,
        ::modbus::address::AddressBase addressBase = ::modbus::address::AddressBase::Offset0Based) const;
    [[nodiscard]] bool exportMetadataConfig(const QString& filePath,
                                            const QString& startAddressText,
                                            ::modbus::analyzer::RegisterDataType decodeType,
                                            const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& metadata,
                                            QString* error = nullptr) const;

    void recordHistory(const ::modbus::parser::ParseResult& result);
    void clearHistory();
    [[nodiscard]] const QList<::modbus::parser::ParseResult>& historyEntries() const noexcept {
        return historyEntries_;
    }
    [[nodiscard]] std::optional<::modbus::parser::ParseResult> historyEntryAt(int row) const;
    [[nodiscard]] QStringList historyItemLabels() const;

signals:
    /// Relay of FrameParseWorker::parseFinished, delivered on the GUI thread.
    void parseFinished(::modbus::parser::ParseResult result, quint64 requestId);
    /// Settled manual parse result after stale-request/mode gating and optional history recording.
    void manualParseSettled(::modbus::parser::ParseResult result, bool autoSelectTab, bool historyUpdated);

private:
    struct PendingRequestOptions {
        bool recordHistory = true;
        bool autoSelectTab = true;
    };

    void onWorkerParseFinished(const ::modbus::parser::ParseResult& result, quint64 requestId);
    [[nodiscard]] QString formatHistoryLabel(const ::modbus::parser::ParseResult& result) const;

    // Declaration order is load-bearing (reverse destruction): the worker's
    // deleteLater must be queued while the thread is still alive.
    std::shared_ptr<QThread> parseThread_;
    std::shared_ptr<::modbus::parser::FrameParseWorker> parseWorker_;
    infra::config::ISettingsService* settingsService_ = nullptr;
    QList<::modbus::parser::ParseResult> historyEntries_;
    quint64 latestRequestId_ = 0;
    AnalyzerMode mode_ = AnalyzerMode::ManualIdle;
    QHash<quint64, PendingRequestOptions> pendingRequests_;
    ::modbus::parser::ParseResult currentResult_;
    ::modbus::parser::ParseResult lastLiveResult_;
};

} // namespace ui::application::analyzer
