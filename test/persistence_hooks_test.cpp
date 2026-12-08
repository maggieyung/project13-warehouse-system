// The small domain hooks PostgresStore uses to put saved state back. No database needed.

#include <gtest/gtest.h>

#include "Order.h"
#include "OrderBook.h"
#include "WarehouseState.h"
#include "inventory.h"

TEST(OrderStatusText, ParsesEveryStatusBackFromToString)
{
    for (OrderStatus status : {OrderStatus::Pending, OrderStatus::Fulfilled, OrderStatus::Shipped,
                               OrderStatus::Delivered, OrderStatus::Cancelled}) {
        OrderStatus parsed = OrderStatus::Pending;
        EXPECT_TRUE(parseOrderStatus(toString(status), parsed));
        EXPECT_EQ(parsed, status);
    }
}

TEST(OrderStatusText, RejectsUnknownTextAndLeavesStatusAlone)
{
    OrderStatus status = OrderStatus::Shipped;
    EXPECT_FALSE(parseOrderStatus("Pending", status));  // case matters
    EXPECT_FALSE(parseOrderStatus("", status));
    EXPECT_EQ(status, OrderStatus::Shipped);
}

TEST(OrderRestore, KeepsIdCustomerLinesAndStatus)
{
    OrderBook book;
    ASSERT_TRUE(book.restoreOrder(7, "C1", {{"SKU-100", 3}}, OrderStatus::Shipped));

    const Order* order = book.findOrder(7);
    ASSERT_NE(order, nullptr);
    EXPECT_EQ(order->customerId(), "C1");
    EXPECT_EQ(order->status(), OrderStatus::Shipped);
    ASSERT_EQ(order->lines().size(), 1u);
    EXPECT_EQ(order->lines()[0].quantity, 3);
}

TEST(OrderRestore, NewOrdersGetIdsAfterTheHighestRestoredId)
{
    OrderBook book;
    Inventory stock;
    stock.addStock("SKU-100", 10);
    book.restoreOrder(4, "C1", {{"SKU-100", 1}}, OrderStatus::Delivered);
    book.restoreOrder(2, "C2", {{"SKU-100", 1}}, OrderStatus::Pending);

    int newId = 0;
    ASSERT_EQ(book.createOrder("C3", {{"SKU-100", 1}}, stock, newId), OrderResult::Ok);
    EXPECT_EQ(newId, 5);
}

TEST(OrderRestore, KeepsOrdersOldestFirstWhateverTheLoadOrder)
{
    OrderBook book;
    book.restoreOrder(3, "C3", {{"A", 1}}, OrderStatus::Pending);
    book.restoreOrder(1, "C1", {{"A", 1}}, OrderStatus::Pending);
    book.restoreOrder(2, "C2", {{"A", 1}}, OrderStatus::Pending);

    std::vector<const Order*> all = book.allOrders();
    ASSERT_EQ(all.size(), 3u);
    EXPECT_EQ(all[0]->id(), 1);
    EXPECT_EQ(all[1]->id(), 2);
    EXPECT_EQ(all[2]->id(), 3);
}

TEST(OrderRestore, RejectsDuplicateAndNonPositiveIds)
{
    OrderBook book;
    ASSERT_TRUE(book.restoreOrder(1, "C1", {{"A", 1}}, OrderStatus::Pending));
    EXPECT_FALSE(book.restoreOrder(1, "C2", {{"A", 1}}, OrderStatus::Pending));
    EXPECT_FALSE(book.restoreOrder(0, "C3", {{"A", 1}}, OrderStatus::Pending));
    EXPECT_FALSE(book.restoreOrder(-4, "C4", {{"A", 1}}, OrderStatus::Pending));
    EXPECT_EQ(book.size(), 1u);
    EXPECT_EQ(book.findOrder(1)->customerId(), "C1");
}

TEST(OrderRestore, RestoredPendingOrderCanBeCancelledAndReleasesStock)
{
    OrderBook book;
    Inventory stock;
    stock.setLevels("SKU-100", 10, 3);  // saved with 3 reserved for the order
    book.restoreOrder(1, "C1", {{"SKU-100", 3}}, OrderStatus::Pending);

    EXPECT_EQ(book.cancelOrder(1, stock), StatusChangeResult::Ok);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

TEST(InventorySetQuantity, SetsExactAmountIncludingZero)
{
    Inventory stock;
    EXPECT_TRUE(stock.setQuantity("SKU-100", 0));
    EXPECT_TRUE(stock.contains("SKU-100"));
    EXPECT_EQ(stock.quantity("SKU-100"), 0);

    EXPECT_TRUE(stock.setQuantity("SKU-100", 12));
    EXPECT_EQ(stock.quantity("SKU-100"), 12);
}

TEST(InventorySetQuantity, RejectsNegativeAmountsAndEmptySku)
{
    Inventory stock;
    EXPECT_FALSE(stock.setQuantity("SKU-100", -1));
    EXPECT_FALSE(stock.setQuantity("", 5));
    EXPECT_FALSE(stock.contains("SKU-100"));
}

TEST(InventoryEntries, ListsEverySkuSortedBySku)
{
    Inventory stock;
    stock.addStock("SKU-200", 5);
    stock.setQuantity("SKU-050", 0);
    stock.addStock("SKU-100", 10);

    auto entries = stock.entries();
    ASSERT_EQ(entries.size(), 3u);
    EXPECT_EQ(entries[0], std::make_pair(std::string("SKU-050"), 0));
    EXPECT_EQ(entries[1], std::make_pair(std::string("SKU-100"), 10));
    EXPECT_EQ(entries[2], std::make_pair(std::string("SKU-200"), 5));
}

TEST(SampleData, MatchesTheConsoleBanner)
{
    WarehouseState state;
    addSampleData(state);
    EXPECT_TRUE(state.catalog.isActiveProduct("SKU-100"));
    EXPECT_TRUE(state.catalog.isActiveProduct("SKU-200"));
    EXPECT_EQ(state.stock.quantity("SKU-100"), 10);
    EXPECT_EQ(state.stock.quantity("SKU-200"), 5);
    EXPECT_EQ(state.book.size(), 0u);
}
