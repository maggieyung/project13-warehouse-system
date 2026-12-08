// On-hand vs reserved stock and backorders (requirements 3, 6, 7, 9, 10, 11).

#include <gtest/gtest.h>

#include <limits>

#include "OrderBook.h"
#include "OrderCommand.h"

namespace {

Inventory sampleStock()
{
    Inventory stock;
    stock.addStock("SKU-100", 10);
    stock.addStock("SKU-200", 5);
    return stock;
}

} // namespace

// ---- Inventory: on hand, reserved, available ----

TEST(StockLevelsTest, ReservingKeepsUnitsOnHand)
{
    Inventory stock = sampleStock();
    ASSERT_TRUE(stock.reserveStock("SKU-100", 4));
    EXPECT_EQ(stock.onHand("SKU-100"), 10);
    EXPECT_EQ(stock.reserved("SKU-100"), 4);
    EXPECT_EQ(stock.quantity("SKU-100"), 6);
    EXPECT_FALSE(stock.reserveStock("SKU-100", 7));  // only 6 available
}

TEST(StockLevelsTest, ShippingTakesReservedUnitsOffOnHand)
{
    Inventory stock = sampleStock();
    stock.reserveStock("SKU-100", 4);
    ASSERT_TRUE(stock.shipStock("SKU-100", 4));
    EXPECT_EQ(stock.onHand("SKU-100"), 6);
    EXPECT_EQ(stock.reserved("SKU-100"), 0);
    EXPECT_EQ(stock.quantity("SKU-100"), 6);
    EXPECT_FALSE(stock.shipStock("SKU-100", 1));  // nothing reserved to ship
}

TEST(StockLevelsTest, RemovingCannotTouchReservedUnits)
{
    Inventory stock = sampleStock();
    stock.reserveStock("SKU-200", 3);
    EXPECT_FALSE(stock.removeStock("SKU-200", 3));  // only 2 unreserved
    ASSERT_TRUE(stock.removeStock("SKU-200", 2));
    EXPECT_EQ(stock.onHand("SKU-200"), 3);
    EXPECT_EQ(stock.reserved("SKU-200"), 3);
    EXPECT_EQ(stock.quantity("SKU-200"), 0);
}

TEST(StockLevelsTest, ReleasingMoreThanReservedChangesNothing)
{
    Inventory stock = sampleStock();
    stock.reserveStock("SKU-100", 2);
    EXPECT_FALSE(stock.releaseStock("SKU-100", 3));
    EXPECT_EQ(stock.reserved("SKU-100"), 2);
    EXPECT_TRUE(stock.releaseStock("SKU-100", 2));
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

TEST(StockLevelsTest, SetLevelsRejectsImpossibleLevels)
{
    Inventory stock;
    EXPECT_FALSE(stock.setLevels("SKU-1", 3, 4));  // more reserved than on hand
    EXPECT_FALSE(stock.setLevels("SKU-1", -1, 0));
    EXPECT_FALSE(stock.setLevels("SKU-1", 3, -1));
    EXPECT_FALSE(stock.setLevels("", 3, 0));
    EXPECT_FALSE(stock.contains("SKU-1"));

    ASSERT_TRUE(stock.setLevels("SKU-1", 8, 3));
    EXPECT_EQ(stock.quantity("SKU-1"), 5);
    ASSERT_EQ(stock.levels().size(), 1u);
    EXPECT_EQ(stock.levels()[0].onHand, 8);
    EXPECT_EQ(stock.levels()[0].reserved, 3);
    EXPECT_EQ(stock.levels()[0].available(), 5);
}

TEST(StockLevelsTest, AddingCannotOverflowOnHand)
{
    const int max = std::numeric_limits<int>::max();
    Inventory stock;
    ASSERT_TRUE(stock.setLevels("SKU-1", max - 1, 0));
    EXPECT_FALSE(stock.addStock("SKU-1", 2));
    EXPECT_EQ(stock.onHand("SKU-1"), max - 1);
    EXPECT_TRUE(stock.addStock("SKU-1", 1));
    EXPECT_EQ(stock.onHand("SKU-1"), max);
}

// ---- OrderBook: backorders ----

// Repeated lines for one SKU are added together; a total past the int range is refused
// before anything is merged, stored, or reserved.
TEST(BackorderTest, OverflowingDuplicateLinesAreRejected)
{
    OrderBook book;
    Inventory stock = sampleStock();
    int id = 0;
    EXPECT_EQ(book.createOrder("C1",
                               {{"SKU-100", 999999999}, {"SKU-100", 999999999},
                                {"SKU-100", 999999999}},
                               stock, id),
              OrderResult::InvalidQuantity);
    EXPECT_EQ(book.size(), 0u);
    EXPECT_EQ(stock.onHand("SKU-100"), 10);
    EXPECT_EQ(stock.reserved("SKU-100"), 0);
}

TEST(BackorderCommandTest, OverflowingDuplicateLinesAreRejectedAtTheConsole)
{
    OrderBook book;
    Inventory stock = sampleStock();
    EXPECT_EQ(runOrderCommand(book, stock,
                              "order C1 SKU-100:999999999 SKU-100:999999999 SKU-100:999999999"),
              "Rejected: each SKU's quantity must be from 1 to 2147483647");
    EXPECT_EQ(book.size(), 0u);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

TEST(BackorderTest, BackorderCannotBeFulfilledOrShipped)
{
    OrderBook book;
    Inventory stock = sampleStock();
    int id = 0;
    ASSERT_EQ(book.createOrder("C1", {{"SKU-200", 9}}, stock, id), OrderResult::Backordered);

    EXPECT_EQ(book.fulfillOrder(id), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.shipOrder(id, stock), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Backordered);
}

TEST(BackorderTest, CancellingABackorderReleasesNothing)
{
    OrderBook book;
    Inventory stock = sampleStock();
    int reservedId = 0;
    int backorderId = 0;
    book.createOrder("C1", {{"SKU-200", 2}}, stock, reservedId);
    book.createOrder("C2", {{"SKU-200", 9}}, stock, backorderId);

    EXPECT_EQ(book.cancelOrder(backorderId, stock), StatusChangeResult::Ok);
    EXPECT_EQ(book.findOrder(backorderId)->status(), OrderStatus::Cancelled);
    // The other order's reservation is untouched.
    EXPECT_EQ(stock.reserved("SKU-200"), 2);
    EXPECT_EQ(stock.quantity("SKU-200"), 3);
}

TEST(BackorderTest, ConfirmWaitsUntilEveryLineIsAvailable)
{
    OrderBook book;
    Inventory stock = sampleStock();
    int id = 0;
    book.createOrder("C1", {{"SKU-100", 2}, {"SKU-200", 8}}, stock, id);

    EXPECT_EQ(book.confirmBackorder(id, stock), StatusChangeResult::InsufficientStock);
    EXPECT_EQ(stock.reserved("SKU-100"), 0);  // the line that fits is not reserved alone

    stock.addStock("SKU-200", 3);
    EXPECT_EQ(book.confirmBackorder(id, stock), StatusChangeResult::Ok);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Pending);
    EXPECT_EQ(stock.reserved("SKU-100"), 2);
    EXPECT_EQ(stock.reserved("SKU-200"), 8);

    // Now it moves on like any order, and it cannot be confirmed twice.
    EXPECT_EQ(book.confirmBackorder(id, stock), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.fulfillOrder(id), StatusChangeResult::Ok);
    EXPECT_EQ(book.confirmBackorder(99, stock), StatusChangeResult::OrderNotFound);
}

// Requirement 11: oldest first, and never promising the same units to two orders.
TEST(BackorderTest, FillableBackordersAreOldestFirstWithoutDoublePromising)
{
    OrderBook book;
    Inventory stock = sampleStock();  // SKU-200: 5
    int id = 0;
    book.createOrder("C1", {{"SKU-200", 7}}, stock, id);  // #1 backordered
    book.createOrder("C2", {{"SKU-200", 6}}, stock, id);  // #2 backordered
    book.createOrder("C3", {{"SKU-200", 2}}, stock, id);  // #3 pending, reserves 2
    book.createOrder("C4", {{"SKU-200", 4}}, stock, id);  // #4 backordered (3 left)
    EXPECT_TRUE(book.fillableBackorders(stock).empty());

    stock.addStock("SKU-200", 8);  // 11 available
    // #1 takes 7 (4 left), #2 needs 6 and does not fit, #4 takes 4.
    EXPECT_EQ(book.fillableBackorders(stock), std::vector<int>({1, 4}));
    // Listing them reserves nothing.
    EXPECT_EQ(stock.quantity("SKU-200"), 11);
}

// ---- Console commands ----

TEST(BackorderCommandTest, StockReportsFillableBackordersAndConfirmReservesThem)
{
    OrderBook book;
    Inventory stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-200:6");

    EXPECT_EQ(runOrderCommand(book, stock, "confirm 1"),
              "Order 1 is still backordered: SKU-200 short by 1 (need 6, available 5). "
              "No stock was reserved.");
    EXPECT_EQ(runOrderCommand(book, stock, "stock SKU-200 1"),
              "Stock added successfully.\nAvailable quantity: 6\nOn hand: 6, reserved: 0\n"
              "Backordered orders that can now be filled (oldest first): #1. Run confirm "
              "<orderId> to reserve their stock.");
    EXPECT_EQ(runOrderCommand(book, stock, "confirm 1"),
              "Order 1 confirmed and pending. Reserved: SKU-200 x6");
    EXPECT_EQ(runOrderCommand(book, stock, "confirm 1"),
              "Order 1 cannot be confirmed: it is pending, not backordered.");
    EXPECT_EQ(runOrderCommand(book, stock, "confirm 7"), "Order 7 was not found.");
    EXPECT_EQ(runOrderCommand(book, stock, "confirm"), "Error: use confirm <orderId>");
}

TEST(BackorderCommandTest, CancellingABackorderSaysNothingWasReserved)
{
    OrderBook book;
    Inventory stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-200:6");
    EXPECT_EQ(runOrderCommand(book, stock, "cancel 1"),
              "Order 1 cancelled. It was backordered, so no stock was reserved.");
    EXPECT_EQ(stock.quantity("SKU-200"), 5);
}

TEST(BackorderCommandTest, ShippedUnitsLeaveOnHandStock)
{
    OrderBook book;
    Inventory stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-100:3");
    runOrderCommand(book, stock, "fulfill 1");
    EXPECT_EQ(runOrderCommand(book, stock, "ship 1"), "Order 1 marked shipped.");
    EXPECT_EQ(stock.onHand("SKU-100"), 7);
    EXPECT_EQ(stock.reserved("SKU-100"), 0);
}
