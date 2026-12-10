// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <cstdint>
#include "../../Config.h"

// Cross-reference (N16):
//   - modbus::address (ModbusAddressMapping.h): translates user address notation (0-based/1-based/Modicon)
//     to 0-based PDU offsets (depends on Qt string parsing).
//   - modbus::base::address_range (this header): notation-independent 16-bit PDU address range validity
//     (pure constexpr, zero Qt dependency; intentionally separate from ModbusAddressMapping.h).

namespace modbus::base::address_range {

/// Returns true iff quantity > 0 and the inclusive range [start, start + quantity - 1]
/// fits within [0, config::Modbus::kMaxAddress] (65535).
[[nodiscard]] constexpr bool isAddressRangeValid(uint16_t start, uint16_t quantity) noexcept {
    if (quantity == 0) {
        return false;
    }
    const uint32_t endAddress = static_cast<uint32_t>(start) + static_cast<uint32_t>(quantity) - 1U;
    return endAddress <= static_cast<uint32_t>(config::Modbus::kMaxAddress);
}

} // namespace modbus::base::address_range
