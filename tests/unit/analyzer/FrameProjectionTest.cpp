// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include <limits>
#include "analyzer/FrameProjection.h"

using namespace modbus::analyzer;

TEST(FrameProjectionTest, MetadataTypeAndChangeDetection) {
    QMap<uint16_t, DataMetadata> map;
    EXPECT_FALSE(wouldChangeMetadataType(map, 10, std::nullopt));
    EXPECT_TRUE(wouldChangeMetadataType(map, 10, RegisterDataType::Float32));

    map = setMetadataType(std::move(map), 10, RegisterDataType::Float32);
    ASSERT_TRUE(map.contains(10));
    EXPECT_EQ(map.value(10).customType, RegisterDataType::Float32);
    EXPECT_DOUBLE_EQ(map.value(10).scale, 1.0);
    EXPECT_FALSE(wouldChangeMetadataType(map, 10, RegisterDataType::Float32));
    EXPECT_TRUE(wouldChangeMetadataType(map, 10, std::nullopt));
}

TEST(FrameProjectionTest, MetadataScaleValidation) {
    QMap<uint16_t, DataMetadata> map;
    // Invalid scales must not insert or modify entries
    for (const double bad : {0.0, -0.0, std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(),
                             -std::numeric_limits<double>::infinity()}) {
        map = setMetadataScale(std::move(map), 5, bad);
        EXPECT_FALSE(map.contains(5));
    }

    map = setMetadataScale(std::move(map), 5, 2.5);
    ASSERT_TRUE(map.contains(5));
    EXPECT_DOUBLE_EQ(map.value(5).scale, 2.5);

    // Invalid scale preserves existing valid entry
    map = setMetadataScale(std::move(map), 5, 0.0);
    EXPECT_DOUBLE_EQ(map.value(5).scale, 2.5);
}

TEST(FrameProjectionTest, MetadataDescriptionAndResetAllPreservesScaleAndDescription) {
    QMap<uint16_t, DataMetadata> map;
    map = setMetadataType(std::move(map), 1, RegisterDataType::Int32);
    map = setMetadataScale(std::move(map), 1, 0.1);
    map = setMetadataDescription(std::move(map), 1, QStringLiteral("Bus Voltage"));

    map = resetAllRegisterTypes(std::move(map));
    ASSERT_TRUE(map.contains(1));
    EXPECT_FALSE(map.value(1).customType.has_value());
    EXPECT_DOUBLE_EQ(map.value(1).scale, 0.1);
    EXPECT_EQ(map.value(1).description, QStringLiteral("Bus Voltage"));
}
