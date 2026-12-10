// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "modbus/base/ModbusAddressRange.h"

using namespace modbus::base::address_range;

TEST(ModbusAddressRangeTest, ConstexprBoundaryAndZeroQuantityChecks) {
    static_assert(isAddressRangeValid(65535, 1));
    static_assert(!isAddressRangeValid(65535, 2));
    static_assert(isAddressRangeValid(65530, 6));
    static_assert(!isAddressRangeValid(65530, 7));
    static_assert(!isAddressRangeValid(0, 0));
    static_assert(!isAddressRangeValid(65535, 0));
    static_assert(isAddressRangeValid(0, 65535));

    EXPECT_TRUE(isAddressRangeValid(65535, 1));
    EXPECT_FALSE(isAddressRangeValid(65535, 2));
    EXPECT_TRUE(isAddressRangeValid(65530, 6));
    EXPECT_FALSE(isAddressRangeValid(65530, 7));
    EXPECT_FALSE(isAddressRangeValid(0, 0));
    EXPECT_FALSE(isAddressRangeValid(65535, 0));
    EXPECT_TRUE(isAddressRangeValid(0, 65535));
}
