#include <gtest/gtest.h>
#include <string>
#include "Order.h"
#include "OrderBook.h"
#include "OrderCommand.h"

// Order lifecycle: issues #1 (track order status) and #9 (cancel and release inventory).
//   Pending -> Fulfilled -> Shipped -> Delivered
//   Pending -> Cancelled

namespace {

// Same sample stock as src/main.cpp, so the tests show what a user sees.
OrderBook::StockMap sampleStock()
{
    OrderBook::StockMap stock;
    stock.addStock("SKU-100", 10);
    stock.addStock("SKU-200", 5);
    return stock;
}

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

int placeOrder(OrderBook& book, OrderBook::StockMap& stock)
{
    int id = 0;
    EXPECT_EQ(book.createOrder("C1", {{"SKU-100", 3}, {"SKU-200", 2}}, stock, id), OrderResult::Ok);
    return id;
}

} // namespace

// --- Transition table ---

TEST(OrderStatusTest, AllowedTransitions)
{
    EXPECT_TRUE(canTransition(OrderStatus::Pending, OrderStatus::Fulfilled));
    EXPECT_TRUE(canTransition(OrderStatus::Pending, OrderStatus::Cancelled));
    EXPECT_TRUE(canTransition(OrderStatus::Fulfilled, OrderStatus::Shipped));
    EXPECT_TRUE(canTransition(OrderStatus::Shipped, OrderStatus::Delivered));
}

TEST(OrderStatusTest, RejectedTransitions)
{
    // Skipping steps
    EXPECT_FALSE(canTransition(OrderStatus::Pending, OrderStatus::Shipped));
    EXPECT_FALSE(canTransition(OrderStatus::Pending, OrderStatus::Delivered));
    EXPECT_FALSE(canTransition(OrderStatus::Fulfilled, OrderStatus::Delivered));
    // Going backwards or repeating
    EXPECT_FALSE(canTransition(OrderStatus::Shipped, OrderStatus::Fulfilled));
    EXPECT_FALSE(canTransition(OrderStatus::Fulfilled, OrderStatus::Fulfilled));
    // Cancelling after fulfillment (#9)
    EXPECT_FALSE(canTransition(OrderStatus::Fulfilled, OrderStatus::Cancelled));
    EXPECT_FALSE(canTransition(OrderStatus::Shipped, OrderStatus::Cancelled));
    EXPECT_FALSE(canTransition(OrderStatus::Delivered, OrderStatus::Cancelled));
    // Final states
    EXPECT_FALSE(canTransition(OrderStatus::Delivered, OrderStatus::Pending));
    EXPECT_FALSE(canTransition(OrderStatus::Cancelled, OrderStatus::Pending));
    EXPECT_FALSE(canTransition(OrderStatus::Cancelled, OrderStatus::Fulfilled));
}

TEST(OrderStatusTest, StatusNames)
{
    EXPECT_EQ(toString(OrderStatus::Pending), "pending");
    EXPECT_EQ(toString(OrderStatus::Fulfilled), "fulfilled");
    EXPECT_EQ(toString(OrderStatus::Shipped), "shipped");
    EXPECT_EQ(toString(OrderStatus::Delivered), "delivered");
    EXPECT_EQ(toString(OrderStatus::Cancelled), "cancelled");
}

// --- OrderBook ---

TEST(OrderLifecycleTest, FullLifecycleReachesDelivered)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = placeOrder(book, stock);

    EXPECT_EQ(book.fulfillOrder(id), StatusChangeResult::Ok);
    // Still reserved, still on hand.
    EXPECT_EQ(stock.onHand("SKU-100"), 10);
    EXPECT_EQ(stock.reserved("SKU-100"), 3);
    EXPECT_EQ(book.shipOrder(id, stock), StatusChangeResult::Ok);
    EXPECT_EQ(book.deliverOrder(id), StatusChangeResult::Ok);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Delivered);
    // Requirement 9: shipping takes the units off on hand and ends their reservation, so
    // available stock does not change.
    EXPECT_EQ(stock.onHand("SKU-100"), 7);
    EXPECT_EQ(stock.reserved("SKU-100"), 0);
    EXPECT_EQ(stock.quantity("SKU-100"), 7);
    EXPECT_EQ(stock.onHand("SKU-200"), 3);
    EXPECT_EQ(stock.reserved("SKU-200"), 0);
}

TEST(OrderLifecycleTest, CannotShipBeforeFulfilling)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = placeOrder(book, stock);

    EXPECT_EQ(book.shipOrder(id, stock), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.deliverOrder(id), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Pending);
}

// Business rule (#9): cancelling gives the reserved stock back.
TEST(OrderLifecycleTest, CancelPendingOrderReleasesStock)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = placeOrder(book, stock);
    ASSERT_EQ(stock.quantity("SKU-100"), 7);

    EXPECT_EQ(book.cancelOrder(id, stock), StatusChangeResult::Ok);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Cancelled);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
    EXPECT_EQ(stock.quantity("SKU-200"), 5);
}

TEST(OrderLifecycleTest, CancelReleasesMergedDuplicateLines)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = 0;
    ASSERT_EQ(book.createOrder("C1", {{"SKU-100", 2}, {"SKU-100", 3}}, stock, id), OrderResult::Ok);
    ASSERT_EQ(stock.quantity("SKU-100"), 5);

    EXPECT_EQ(book.cancelOrder(id, stock), StatusChangeResult::Ok);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

// Business rule (#9): a fulfilled order cannot be cancelled, and stock stays as it is.
TEST(OrderLifecycleTest, CannotCancelFulfilledOrder)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = placeOrder(book, stock);
    ASSERT_EQ(book.fulfillOrder(id), StatusChangeResult::Ok);

    EXPECT_EQ(book.cancelOrder(id, stock), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Fulfilled);
    EXPECT_EQ(stock.quantity("SKU-100"), 7);
    EXPECT_EQ(stock.quantity("SKU-200"), 3);
}

// Boundary: cancelling twice must not release the stock twice.
TEST(OrderLifecycleTest, CancellingTwiceReleasesStockOnce)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = placeOrder(book, stock);

    EXPECT_EQ(book.cancelOrder(id, stock), StatusChangeResult::Ok);
    EXPECT_EQ(book.cancelOrder(id, stock), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
    EXPECT_EQ(stock.quantity("SKU-200"), 5);
}

TEST(OrderLifecycleTest, CancelledOrderCannotBeFulfilled)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    int id = placeOrder(book, stock);
    ASSERT_EQ(book.cancelOrder(id, stock), StatusChangeResult::Ok);

    EXPECT_EQ(book.fulfillOrder(id), StatusChangeResult::InvalidTransition);
    EXPECT_EQ(book.findOrder(id)->status(), OrderStatus::Cancelled);
}

TEST(OrderLifecycleTest, UnknownOrderIsReported)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();

    EXPECT_EQ(book.shipOrder(42, stock), StatusChangeResult::OrderNotFound);
    EXPECT_EQ(book.deliverOrder(42), StatusChangeResult::OrderNotFound);
    EXPECT_EQ(book.cancelOrder(42, stock), StatusChangeResult::OrderNotFound);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

TEST(OrderLifecycleTest, AllOrdersListsOldestFirst)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    EXPECT_TRUE(book.allOrders().empty());

    int first = placeOrder(book, stock);
    int second = placeOrder(book, stock);
    std::vector<const Order*> all = book.allOrders();

    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0]->id(), first);
    EXPECT_EQ(all[1]->id(), second);
}

// --- Console commands (end to end) ---

TEST(OrderLifecycleCommandTest, ShipAndDeliverFromConsole)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    ASSERT_TRUE(contains(runOrderCommand(book, stock, "order C1 SKU-100:3"), "Order 1 created"));

    EXPECT_EQ(runOrderCommand(book, stock, "fulfill 1"), "Order 1 marked fulfilled.");
    EXPECT_EQ(runOrderCommand(book, stock, "ship 1"), "Order 1 marked shipped.");
    EXPECT_EQ(runOrderCommand(book, stock, "ship 1"), "Order 1 is already shipped.");
    EXPECT_EQ(runOrderCommand(book, stock, "deliver 1"), "Order 1 marked delivered.");
    EXPECT_EQ(book.findOrder(1)->status(), OrderStatus::Delivered);
}

TEST(OrderLifecycleCommandTest, ShipPendingOrderExplainsWhy)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-100:3");

    EXPECT_EQ(runOrderCommand(book, stock, "ship 1"), "Order 1 cannot be shipped: it is pending.");
    EXPECT_EQ(book.findOrder(1)->status(), OrderStatus::Pending);
}

TEST(OrderLifecycleCommandTest, CancelFromConsoleReleasesStock)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-100:3 SKU-200:2");

    EXPECT_EQ(runOrderCommand(book, stock, "cancel 1"),
              "Order 1 cancelled. Released: SKU-100 x3, SKU-200 x2");
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
    EXPECT_EQ(stock.quantity("SKU-200"), 5);
    EXPECT_EQ(runOrderCommand(book, stock, "cancel 1"), "Order 1 is already cancelled.");
}

TEST(OrderLifecycleCommandTest, CancelFulfilledOrderIsRejected)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-100:3");
    runOrderCommand(book, stock, "fulfill 1");

    EXPECT_EQ(runOrderCommand(book, stock, "cancel 1"),
              "Order 1 cannot be cancelled: it is fulfilled.");
    EXPECT_EQ(stock.quantity("SKU-100"), 7);
}

TEST(OrderLifecycleCommandTest, StatusShowsCustomerStatusAndLines)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();
    runOrderCommand(book, stock, "order C1 SKU-100:3 SKU-200:2");

    EXPECT_EQ(runOrderCommand(book, stock, "status 1"),
              "Order 1 for C1 is pending. Lines: SKU-100 x3, SKU-200 x2");
    runOrderCommand(book, stock, "fulfill 1");
    EXPECT_TRUE(contains(runOrderCommand(book, stock, "status 1"), "is fulfilled"));
    EXPECT_EQ(runOrderCommand(book, stock, "status 7"), "Order 7 was not found.");
}

TEST(OrderLifecycleCommandTest, BadOrderIdsAreRejected)
{
    OrderBook book;
    OrderBook::StockMap stock = sampleStock();

    for (const std::string command : {"fulfill", "ship", "deliver", "cancel", "status"}) {
        EXPECT_EQ(runOrderCommand(book, stock, command), "Error: use " + command + " <orderId>");
        EXPECT_EQ(runOrderCommand(book, stock, command + " 1 2"),
                  "Error: use " + command + " <orderId>");
        for (const std::string bad : {"x", "0", "-1", "+1", "1abc"}) {
            EXPECT_EQ(runOrderCommand(book, stock, command + " " + bad),
                      "Error: order id must be a positive integer")
                << command << " " << bad;
        }
    }
}
