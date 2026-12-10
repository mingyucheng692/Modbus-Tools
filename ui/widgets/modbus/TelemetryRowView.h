// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QString>
#include <cstdint>
#include "common/HexFormat.h"
#include "common/TrafficEvent.h"
#include "modbus/parser/ModbusFrameParser.h"

namespace ui::widgets::modbus {

enum class StatusCategory : uint8_t {
    None = 0,
    Info,
    Warning,
    Error,
    Success
};

enum class RowStatusKind : uint8_t {
    Custom = 0,
    Error,
    Warning,
    Info,
    TxDash,
    Success,
    Exception,
    CrcError,
    LrcError,
    Malformed
};

/// Role: Lightweight row-level cache for telemetry table rendering and status derivation.
/// Thread-safety: Thread-compatible value structure.
/// Ownership: Value object stored in TelemetryTableModel ring buffer.
struct TelemetryRowView {
    uint64_t rowId = 0;              // Monotonic row ID to prevent ring buffer eviction index drift
    ::ui::common::TrafficEvent event;
    ::modbus::parser::ParseResult parseResult; // Lightweight parse result cache
    QString statusText;
    QColor statusColor;
    StatusCategory statusCategory = StatusCategory::None;
    RowStatusKind statusKind = RowStatusKind::Custom;
    uint8_t exceptionCode = 0;
};

[[nodiscard]] inline QString translateRowStatus(RowStatusKind kind, uint8_t exceptionCode = 0) {
    constexpr auto kCtx = "ui::widgets::modbus::TelemetryTableModel";
    switch (kind) {
    case RowStatusKind::Error:
        return QCoreApplication::translate(kCtx, "Error");
    case RowStatusKind::Warning:
        return QCoreApplication::translate(kCtx, "Warning");
    case RowStatusKind::Info:
        return QCoreApplication::translate(kCtx, "Info");
    case RowStatusKind::TxDash:
        return QStringLiteral("-");
    case RowStatusKind::Success:
        return QCoreApplication::translate(kCtx, "Success");
    case RowStatusKind::Exception:
        return QCoreApplication::translate(kCtx, "Exception (0x%1)")
            .arg(::core::common::hex::hexPadded(exceptionCode, 2)).toUpper();
    case RowStatusKind::CrcError:
        return QCoreApplication::translate(kCtx, "CRC Error");
    case RowStatusKind::LrcError:
        return QCoreApplication::translate(kCtx, "LRC Error");
    case RowStatusKind::Malformed:
        return QCoreApplication::translate(kCtx, "Malformed");
    case RowStatusKind::Custom:
    default:
        return {};
    }
}

inline void deriveRowStatus(const ::ui::common::TrafficEvent& event,
                            const ::modbus::parser::ParseResult& parseResult,
                            QString& outText,
                            QColor& outColor,
                            StatusCategory& outCategory,
                            RowStatusKind* outKind = nullptr,
                            uint8_t* outExceptionCode = nullptr) noexcept {
    using ::ui::common::TrafficDirection;
    using ::ui::common::TrafficEventLevel;
    using ::modbus::parser::ProtocolType;

    auto finish = [&](RowStatusKind kind, QColor color, StatusCategory cat, uint8_t exCode = 0) {
        outColor = color;
        outCategory = cat;
        outText = translateRowStatus(kind, exCode);
        if (outKind) {
            *outKind = kind;
        }
        if (outExceptionCode) {
            *outExceptionCode = exCode;
        }
    };

    if (event.direction == TrafficDirection::None) {
        switch (event.level) {
        case TrafficEventLevel::Error:
            finish(RowStatusKind::Error, QColor(220, 53, 69), StatusCategory::Error);
            break;
        case TrafficEventLevel::Warning:
            finish(RowStatusKind::Warning, QColor(255, 193, 7), StatusCategory::Warning);
            break;
        case TrafficEventLevel::Info:
        default:
            finish(RowStatusKind::Info, QColor(13, 110, 253), StatusCategory::Info);
            break;
        }
        return;
    }

    if (event.direction == TrafficDirection::Tx) {
        finish(RowStatusKind::TxDash, QColor(108, 117, 125), StatusCategory::None);
        return;
    }

    // Rx handling
    if (parseResult.isException) {
        finish(RowStatusKind::Exception,
               QColor(220, 53, 69),
               StatusCategory::Error,
               static_cast<uint8_t>(parseResult.exceptionCode));
        return;
    }

    if (!parseResult.isValid) {
        if (parseResult.protocol == ProtocolType::Rtu && !parseResult.checksumValid) {
            finish(RowStatusKind::CrcError, QColor(220, 53, 69), StatusCategory::Error);
        } else if (parseResult.protocol == ProtocolType::Ascii && !parseResult.checksumValid) {
            finish(RowStatusKind::LrcError, QColor(220, 53, 69), StatusCategory::Error);
        } else {
            finish(RowStatusKind::Malformed, QColor(255, 140, 0), StatusCategory::Error);
        }
        return;
    }

    finish(RowStatusKind::Success, QColor(25, 135, 84), StatusCategory::Success);
}

inline void deriveRowStatus(TelemetryRowView& row) noexcept {
    deriveRowStatus(row.event,
                    row.parseResult,
                    row.statusText,
                    row.statusColor,
                    row.statusCategory,
                    &row.statusKind,
                    &row.exceptionCode);
}

inline void deriveRowStatus(const ::ui::common::TrafficEvent& event,
                            const ::modbus::parser::ParseResult& parseResult,
                            QString& outText,
                            QColor& outColor) noexcept {
    StatusCategory unused = StatusCategory::None;
    deriveRowStatus(event, parseResult, outText, outColor, unused);
}

} // namespace ui::widgets::modbus

