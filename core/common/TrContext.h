// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QCoreApplication>

// Role: Compile-time translation wrapper binding QCoreApplication::translate to a fixed context string.
// Note: Distinct from infra/logging/TraceContext.h (modbus::trace thread-local request trace-id).
// Boundary: Currently used only by ModbusProtocolChecks; other i18n call sites invoke
// QCoreApplication::translate() directly — this dual track is intentional and not migrated.
// Thread-safety: Thread-safe (relies on Qt's reentrant QCoreApplication::translate).
// Ownership: Pure template utility struct; non-instantiable statically accessed wrapper.
template <const char* Context>
struct TrContext {
    static QString tr(const char* sourceText,
                      const char* disambiguation = nullptr,
                      int n = -1)
    {
        return QCoreApplication::translate(Context, sourceText, disambiguation, n);
    }
};
