#include <gtest/gtest.h>

import std;
import protocol_types;
import delivery_messages;

TEST(DeliveryMessages, TypesMatchProtocolCodes) {
    EXPECT_EQ(std::to_underlying(DeliverMessage::type), 0x90);
    EXPECT_EQ(std::to_underlying(ShutdownMessage::type), 0x91);
}

TEST(DeliveryMessages, DeliverComparesAllFields) {
    const DeliverMessage a{.offset = 3, .key = {std::byte{'k'}}, .value = {std::byte{'v'}}};

    EXPECT_EQ(a, a);
    EXPECT_NE(a, (DeliverMessage{.offset = 4, .key = a.key, .value = a.value}));
    EXPECT_NE(a, (DeliverMessage{.offset = 3, .key = {}, .value = a.value}));
    EXPECT_NE(a, (DeliverMessage{.offset = 3, .key = a.key, .value = {}}));
}

TEST(DeliveryMessages, VariantHoldsEitherMessage) {
    const Delivery deliver = DeliverMessage{.offset = 1, .key = {}, .value = {}};
    const Delivery shutdown = ShutdownMessage{};

    EXPECT_TRUE(std::holds_alternative<DeliverMessage>(deliver));
    EXPECT_TRUE(std::holds_alternative<ShutdownMessage>(shutdown));
    EXPECT_NE(deliver, shutdown);
}
