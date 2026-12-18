// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FrameAnalyzerPresenter.h"
#include "Config.h"
#include "common/HexFormat.h"
#include "analyzer/AnalyzerExporter.h"
#include "common/SettingsKeys.h"
#include "common/ThreadGuard.h"
#include "infra/config/ISettingsService.h"
#include "modbus/parser/FrameParseWorker.h"
#include <QDateTime>
#include <QMetaObject>
#include <QRegularExpression>

namespace ui::application::analyzer {

namespace {

using ::modbus::analyzer::RegisterDataType;
using ::modbus::base::RegisterOrder;
using ::modbus::parser::FrameType;
using ::modbus::parser::ParseResult;
using ::modbus::parser::ProtocolType;

QString normalizeAsciiInput(const QString& text) {
    const QString trimmed = text.trimmed();
    if (!trimmed.startsWith(QLatin1Char(':'))) {
        return {};
    }
    const int crlfPos = trimmed.indexOf(QStringLiteral("\r\n"));
    QString hexBody = (crlfPos > 0) ? trimmed.mid(1, crlfPos - 1) : trimmed.mid(1);
    hexBody.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
    if (hexBody.size() % 2 != 0) {
        hexBody.chop(1);
    }
    if (hexBody.size() >= 6) {
        return QStringLiteral(":") + hexBody.toUpper() + QStringLiteral("\r\n");
    }
    return {};
}

QString normalizeHexTokens(const QString& text) {
    const QStringList rawTokens = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QString normalized;
    normalized.reserve(rawTokens.size() * 2);

    for (QString token : rawTokens) {
        token = token.trimmed();
        const QString upper = token.toUpper();
        if (token.isEmpty() || upper == QStringLiteral("RX") || upper == QStringLiteral("TX")
            || upper == QStringLiteral("FAIL") || upper == QStringLiteral("RTT")
            || token.contains(QLatin1Char(':')) || token.contains(QLatin1Char('.'))
            || token.contains(QLatin1Char('-'))) {
            continue;
        }
        if (token.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
            token = token.mid(2);
        }
        token.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
        if (token.size() >= 2) {
            if (token.size() % 2 != 0) {
                token.chop(1);
            }
            normalized.append(token);
        }
    }
    return normalized;
}

RegisterDataType decodeTypeFromSettingsValue(const QVariant& rawValue) {
    if (!rawValue.isValid()) {
        return RegisterDataType::UInt16;
    }
    const int idx = rawValue.toInt();
    switch (idx) {
    case 1: return RegisterDataType::Int16;
    case 2: return RegisterDataType::Float32;
    case 3: return RegisterDataType::Int32;
    case 4: return RegisterDataType::UInt32;
    case 5: return RegisterDataType::Float64;
    default: return RegisterDataType::UInt16;
    }
}

int settingsIndexFromDecodeType(RegisterDataType type) {
    switch (type) {
    case RegisterDataType::Int16: return 1;
    case RegisterDataType::Float32: return 2;
    case RegisterDataType::Int32: return 3;
    case RegisterDataType::UInt32: return 4;
    case RegisterDataType::Float64: return 5;
    case RegisterDataType::UInt16:
    default: return 0;
    }
}

RegisterOrder registerOrderFromSettingsValue(const QVariant& rawValue) {
    if (!rawValue.isValid()) {
        return RegisterOrder::ABCD;
    }
    const int val = rawValue.toInt();
    switch (val) {
    case static_cast<int>(RegisterOrder::BADC): return RegisterOrder::BADC;
    case static_cast<int>(RegisterOrder::CDAB): return RegisterOrder::CDAB;
    case static_cast<int>(RegisterOrder::DCBA): return RegisterOrder::DCBA;
    case static_cast<int>(RegisterOrder::ABCD):
    default: return RegisterOrder::ABCD;
    }
}

} // namespace

FrameAnalyzerPresenter::FrameAnalyzerPresenter(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<::modbus::parser::ProtocolType>();
    qRegisterMetaType<::modbus::parser::ParseResult>();
    qRegisterMetaType<::modbus::base::RegisterOrder>();

    parseThread_ = std::shared_ptr<QThread>(
        new QThread(), &core::common::ThreadGuard::releaseThread);
    parseWorker_ = std::shared_ptr<::modbus::parser::FrameParseWorker>(
        new ::modbus::parser::FrameParseWorker(),
        &core::common::ThreadGuard::releaseWorker<::modbus::parser::FrameParseWorker>);
    parseWorker_->moveToThread(parseThread_.get());

    connect(parseWorker_.get(), &::modbus::parser::FrameParseWorker::parseFinished,
            this, &FrameAnalyzerPresenter::onWorkerParseFinished);

    parseThread_->start();
}

FrameAnalyzerPresenter::~FrameAnalyzerPresenter() = default;

void FrameAnalyzerPresenter::setSettingsService(infra::config::ISettingsService* settingsService) {
    settingsService_ = settingsService;
}

void FrameAnalyzerPresenter::enqueueParse(const QString& input,
                                          ProtocolType type,
                                          uint16_t startAddress,
                                          RegisterOrder order,
                                          quint64 requestId)
{
    if (!parseWorker_) {
        return;
    }
    QMetaObject::invokeMethod(parseWorker_.get(),
                              [worker = parseWorker_.get(), input, type,
                               startAddress, order, requestId]() {
        worker->enqueueParse(input, type, startAddress, order, requestId);
    }, Qt::QueuedConnection);
}

QString FrameAnalyzerPresenter::normalizeFrameInput(const QString& rawInput) {
    QString text = rawInput;
    text.remove(QRegularExpression(QStringLiteral("\\[[^\\]]*\\]")));

    const QString asciiFastPath = normalizeAsciiInput(text);
    if (!asciiFastPath.isEmpty()) {
        return asciiFastPath;
    }

    const QString normalized = normalizeHexTokens(text);
    if (!normalized.isEmpty()) {
        return normalized;
    }

    QString plain = rawInput;
    plain.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
    if (plain.size() % 2 != 0) {
        plain.chop(1);
    }
    return plain;
}

QString FrameAnalyzerPresenter::formatFrameInput(const QString& rawInput, ProtocolType protocol) {
    const QString rawTrimmed = rawInput.trimmed();
    if (rawTrimmed.startsWith(QLatin1Char(':'))) {
        const QString normalizedAscii = normalizeFrameInput(rawInput);
        if (normalizedAscii.startsWith(QLatin1Char(':'))) {
            return normalizedAscii;
        }
        QString hexBody = rawTrimmed.mid(1);
        hexBody.remove(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")));
        return QStringLiteral(":") + hexBody.toUpper();
    }

    const QString text = normalizeFrameInput(rawInput);
    if (protocol == ProtocolType::Ascii && text.isEmpty() && !rawTrimmed.isEmpty()) {
        return rawInput;
    }

    QString formatted;
    for (int i = 0; i < text.length(); i += 2) {
        formatted.append(text.mid(i, 2));
        if (i + 2 < text.length()) {
            formatted.append(QLatin1Char(' '));
        }
    }
    return formatted.toUpper();
}

bool FrameAnalyzerPresenter::looksLikePasteableFrame(const QString& text) {
    constexpr int kPasteHexDigitThreshold = 6;
    const QString trimmed = text.trimmed();
    if (trimmed.contains(QLatin1Char(':'))) {
        return trimmed.size() >= kPasteHexDigitThreshold;
    }
    int hexDigits = 0;
    for (const QChar ch : trimmed) {
        const char c = ch.toLatin1();
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
            if (++hexDigits >= kPasteHexDigitThreshold) {
                return true;
            }
        }
    }
    return false;
}

AnalyzerSettingsSnapshot FrameAnalyzerPresenter::loadSettings() const {
    AnalyzerSettingsSnapshot snapshot;
    if (!settingsService_) {
        snapshot.startAddress = ::modbus::address::toDisplayAddress(
            ::config::Modbus::kDefaultStandardStartAddress, snapshot.addressBase, false);
        return snapshot;
    }

    if (settingsService_->contains(core::common::settings_keys::kModbusAddressBase)) {
        const QVariant val = settingsService_->value(core::common::settings_keys::kModbusAddressBase);
        if (val.isValid()) {
            snapshot.addressBase = static_cast<::modbus::address::AddressBase>(val.toInt());
        }
    }

    const QString savedStartAddr =
        settingsService_->value(core::common::settings_keys::kFrameAnalyzerStartAddr).toString();
    if (savedStartAddr.isEmpty()) {
        snapshot.startAddress = ::modbus::address::toDisplayAddress(
            ::config::Modbus::kDefaultStandardStartAddress, snapshot.addressBase, false);
    } else if (snapshot.addressBase == ::modbus::address::AddressBase::PlcAddress1Based
               && !::modbus::address::toPduAddress(savedStartAddr, snapshot.addressBase).isValid) {
        const QString converted = ::modbus::address::convertAddressBaseDisplay(
            savedStartAddr, ::modbus::address::AddressBase::Offset0Based, snapshot.addressBase);
        snapshot.startAddress = ::modbus::address::toPduAddress(converted, snapshot.addressBase).isValid
            ? converted
            : ::modbus::address::toDisplayAddress(
                ::config::Modbus::kDefaultStandardStartAddress, snapshot.addressBase, false);
    } else {
        snapshot.startAddress = savedStartAddr;
    }

    snapshot.decodeType = decodeTypeFromSettingsValue(
        settingsService_->value(core::common::settings_keys::kFrameAnalyzerDecodeType));
    snapshot.registerOrder = registerOrderFromSettingsValue(
        settingsService_->value(core::common::settings_keys::kFrameAnalyzerRegisterOrder));

    if (settingsService_->contains(core::common::settings_keys::kFrameAnalyzerHistoryCollapsed)) {
        snapshot.userHistoryVisible =
            !settingsService_->value(core::common::settings_keys::kFrameAnalyzerHistoryCollapsed).toBool();
    }
    return snapshot;
}

void FrameAnalyzerPresenter::saveSettings(const AnalyzerSettingsSnapshot& settings) const {
    if (!settingsService_) {
        return;
    }
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerStartAddr, settings.startAddress);
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerDecodeType,
                               settingsIndexFromDecodeType(settings.decodeType));
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerRegisterOrder,
                               static_cast<int>(settings.registerOrder));
    settingsService_->setValue(core::common::settings_keys::kFrameAnalyzerHistoryCollapsed,
                               !settings.userHistoryVisible);
}

bool FrameAnalyzerPresenter::parseStartAddress(const QString& text,
                                                 uint16_t* addressOut,
                                                 QString* errorOut,
                                                 ::modbus::address::AddressBase addressBase) const {
    const auto mapped = ::modbus::address::toPduAddress(text, addressBase);
    if (!mapped.isValid) {
        if (errorOut) {
            *errorOut = (addressBase == ::modbus::address::AddressBase::PlcAddress1Based)
                ? tr("Invalid 1-based Address (1-65536 or Modicon): %1").arg(text)
                : tr("Invalid Address (0-65535): %1").arg(text);
        }
        return false;
    }
    if (addressOut) {
        *addressOut = mapped.pduAddress;
    }
    return true;
}

QString FrameAnalyzerPresenter::formatStartAddressPreview(std::optional<uint16_t> pduAddress) {
    if (!pduAddress.has_value()) {
        return tr("PDU: --");
    }
    return tr("PDU: 0x%1 (%2)")
        .arg(::core::common::hex::hexPadded(*pduAddress, 4))
        .arg(*pduAddress);
}

QString FrameAnalyzerPresenter::formatStartAddressForBaseChange(const QString& currentText,
                                                                ::modbus::address::AddressBase oldBase,
                                                                ::modbus::address::AddressBase newBase) {
    return ::modbus::address::convertAddressBaseDisplay(currentText, oldBase, newBase);
}

QString FrameAnalyzerPresenter::canonicalStartAddressForExport(const QString& text,
                                                               ::modbus::address::AddressBase addressBase) {
    const auto mapped = ::modbus::address::toPduAddress(text, addressBase);
    return mapped.isValid ? QString::number(mapped.pduAddress) : text.trimmed();
}

QString FrameAnalyzerPresenter::formatSummaryStripText(const ::modbus::analyzer::FrameSummaryData& summary) {
    if (!summary.valid) {
        return summary.statusLineText;
    }
    QStringList parts;
    parts << summary.statusLineText
          << tr("ID %1").arg(summary.unitText)
          << tr("FC %1").arg(summary.functionText)
          << summary.typeText
          << summary.payloadSummaryText;
    if (!summary.checksumText.isEmpty()) {
        parts << summary.checksumText;
    }
    return parts.join(QStringLiteral(" | "));
}

bool FrameAnalyzerPresenter::submitManualParse(const ManualParseRequest& request,
                                                 QString* errorOut) {
    const QString normalized = normalizeFrameInput(request.rawInput);
    if (normalized.isEmpty()) {
        cancelPendingManualParse();
        if (errorOut) {
            *errorOut = tr("Error: Empty input");
        }
        return false;
    }

    uint16_t startAddr = 0;
    if (!parseStartAddress(request.startAddressText, &startAddr, errorOut, request.addressBase)) {
        cancelPendingManualParse();
        return false;
    }

    const quint64 requestId = nextRequestId();
    pendingRequests_.insert(requestId, PendingRequestOptions{request.recordHistory, request.autoSelectTab});
    mode_ = AnalyzerMode::ManualParsing;
    enqueueParse(normalized, request.protocol, startAddr, request.order, requestId);
    return true;
}

bool FrameAnalyzerPresenter::submitManualParse(const QString& rawInput,
                                                 ProtocolType protocol,
                                                 const QString& startAddressText,
                                                 RegisterOrder order,
                                                 QString* errorOut) {
    return submitManualParse(ManualParseRequest{rawInput, protocol, startAddressText, order, true, true}, errorOut);
}

void FrameAnalyzerPresenter::cancelPendingManualParse() noexcept {
    pendingRequests_.clear();
    (void)nextRequestId();
    if (mode_ == AnalyzerMode::ManualParsing) {
        mode_ = AnalyzerMode::ManualIdle;
    }
}

std::optional<ParseResult> FrameAnalyzerPresenter::resetSession(bool clearLastLive) {
    const bool wasLive = isLiveMode();
    cancelPendingManualParse();
    mode_ = AnalyzerMode::ManualIdle;
    if (clearLastLive) {
        currentResult_ = ParseResult{};
        lastLiveResult_ = ParseResult{};
        return std::nullopt;
    }
    if (wasLive && lastLiveResult_.isValid) {
        currentResult_ = lastLiveResult_;
        return currentResult_;
    }
    return std::nullopt;
}

LivePduOutcome FrameAnalyzerPresenter::handleLivePdu(const ::modbus::base::Pdu& pdu,
                                                     ProtocolType protocol,
                                                     uint16_t startAddress) {
    if (mode_ == AnalyzerMode::ManualParsing) {
        cancelPendingManualParse();
    }
    if (mode_ != AnalyzerMode::LivePaused) {
        mode_ = AnalyzerMode::LiveActive;
    }

    LivePduOutcome outcome;
    outcome.result = parseLivePdu(pdu, protocol, startAddress);
    outcome.summary = buildSummary(outcome.result, true);
    lastLiveResult_ = outcome.result;
    outcome.shouldUpdateDisplay = !isLivePaused();
    if (outcome.shouldUpdateDisplay) {
        const auto capability = evaluateCapability(outcome.result);
        const bool hasPayload = !outcome.result.dataItems.isEmpty()
            && (!outcome.result.dataItems[0].rawBytes.isEmpty() || outcome.result.dataItems[0].value.isValid());
        outcome.shouldRenderFullTable = (hasPayload || capability.registerCount > 0);
    }
    return outcome;
}

void FrameAnalyzerPresenter::setLivePaused(bool paused) noexcept {
    if (isLiveMode()) {
        mode_ = paused ? AnalyzerMode::LivePaused : AnalyzerMode::LiveActive;
    }
}

std::optional<ParseResult> FrameAnalyzerPresenter::selectHistoryEntry(int row) {
    const auto entry = historyEntryAt(row);
    if (entry.has_value()) {
        currentResult_ = *entry;
    }
    return entry;
}

void FrameAnalyzerPresenter::onWorkerParseFinished(const ParseResult& result, quint64 requestId) {
    emit parseFinished(result, requestId);

    const bool hasOptions = pendingRequests_.contains(requestId);
    const PendingRequestOptions options = pendingRequests_.take(requestId);
    if (!hasOptions || isLiveMode() || requestId != latestRequestId_) {
        return;
    }

    mode_ = AnalyzerMode::ManualIdle;
    currentResult_ = result;
    bool historyUpdated = false;
    if (result.isValid && options.recordHistory) {
        recordHistory(result);
        historyUpdated = true;
    }
    emit manualParseSettled(result, options.autoSelectTab, historyUpdated);
}

ParseResult FrameAnalyzerPresenter::parseLivePdu(const ::modbus::base::Pdu& pdu,
                                                 ProtocolType protocol,
                                                 uint16_t startAddress) const {
    ParseResult result;
    result.isValid = true;
    result.protocol = protocol;
    result.timestamp = QDateTime::currentDateTimeUtc();
    result.functionCode = pdu.functionCode();
    result.isException = pdu.isException();
    result.type = result.isException ? FrameType::Exception : FrameType::Response;
    ::modbus::parser::parsePdu(result, pdu.toByteArray(), startAddress, 0);
    return result;
}

::modbus::analyzer::value_formatter::FrameDecodeEvaluation FrameAnalyzerPresenter::evaluateCapability(
    const ParseResult& result) const {
    const bool isTx = (result.type == FrameType::Request);
    return ::modbus::analyzer::value_formatter::evaluateFrameDecodeCapability(result, isTx);
}

::modbus::analyzer::StructureNode FrameAnalyzerPresenter::buildStructureTree(
    const ParseResult& result,
    bool isLiveMode) const {
    return ::modbus::analyzer::buildFrameStructureTree(result, isLiveMode);
}

::modbus::analyzer::FrameSummaryData FrameAnalyzerPresenter::buildSummary(
    const ParseResult& result,
    bool isLiveMode) const {
    return ::modbus::analyzer::buildFrameSummary(result, isLiveMode);
}

MetadataConfigImportResult FrameAnalyzerPresenter::importMetadataConfig(
    const QString& filePath,
    ::modbus::address::AddressBase addressBase) const {
    MetadataConfigImportResult mapped;
    const ::modbus::analyzer::ImportResult raw = ::modbus::analyzer::exporter::loadMetadataJson(filePath);
    mapped.success = raw.success;
    mapped.error = raw.error;
    mapped.startAddress = raw.startAddress;
    if (addressBase == ::modbus::address::AddressBase::PlcAddress1Based) {
        const auto pdu = ::modbus::address::toPduAddress(raw.startAddress, ::modbus::address::AddressBase::Offset0Based);
        if (pdu.isValid) {
            mapped.startAddress = ::modbus::address::toDisplayAddress(
                pdu.pduAddress, addressBase, ::modbus::address::isHexAddressText(raw.startAddress));
        }
    }
    mapped.metadata = raw.metadata;

    // Boundary translation: legacy serialized "displayMode" strings resolve here
    // into RegisterDataType so deprecated naming never leaks into UI/Presenter state.
    if (!raw.displayMode.isEmpty()) {
        const auto parsedType = ::modbus::analyzer::stringToRegisterDataType(raw.displayMode);
        if (parsedType.has_value()) {
            mapped.defaultDecodeType = parsedType;
        } else if (raw.displayMode == QStringLiteral("signed")) {
            mapped.defaultDecodeType = RegisterDataType::Int16;
        } else {
            mapped.defaultDecodeType = RegisterDataType::UInt16;
        }
    }
    return mapped;
}

bool FrameAnalyzerPresenter::exportMetadataConfig(const QString& filePath,
                                                  const QString& startAddressText,
                                                  RegisterDataType decodeType,
                                                  const QMap<uint16_t, ::modbus::analyzer::DataMetadata>& metadata,
                                                  QString* error) const {
    return ::modbus::analyzer::exporter::saveMetadataJson(
        filePath, startAddressText, ::modbus::analyzer::registerDataTypeToString(decodeType), metadata, error);
}

void FrameAnalyzerPresenter::recordHistory(const ParseResult& result) {
    if (!historyEntries_.isEmpty()
        && historyEntries_.first().rawFrame == result.rawFrame
        && historyEntries_.first().protocol == result.protocol) {
        historyEntries_[0].timestamp = result.timestamp;
        return;
    }

    historyEntries_.prepend(result);
    while (historyEntries_.size() > ::config::Ui::kFrameAnalyzerMaxHistoryItems) {
        historyEntries_.removeLast();
    }
}

void FrameAnalyzerPresenter::clearHistory() {
    historyEntries_.clear();
}

std::optional<ParseResult> FrameAnalyzerPresenter::historyEntryAt(int row) const {
    if (row < 0 || row >= historyEntries_.size()) {
        return std::nullopt;
    }
    return historyEntries_.at(row);
}

QStringList FrameAnalyzerPresenter::historyItemLabels() const {
    QStringList labels;
    labels.reserve(historyEntries_.size());
    for (const ParseResult& res : historyEntries_) {
        labels.append(formatHistoryLabel(res));
    }
    return labels;
}

QString FrameAnalyzerPresenter::formatHistoryLabel(const ParseResult& result) const {
    const QString status = result.isValid ? tr("OK") : tr("ERR");
    const QString type =
        result.protocol == ProtocolType::Tcp ? QStringLiteral("TCP") :
        result.protocol == ProtocolType::Rtu ? QStringLiteral("RTU") :
        result.protocol == ProtocolType::Ascii ? QStringLiteral("ASCII") :
        QStringLiteral("Unknown");
    return QStringLiteral("[%1] %2 %3 - %4")
        .arg(tr("Local time %1").arg(result.timestamp.toLocalTime().toString(QStringLiteral("HH:mm:ss"))))
        .arg(type, status, ::core::common::hex::hexCompact(result.rawFrame).left(16) + QStringLiteral("..."));
}

} // namespace ui::application::analyzer
