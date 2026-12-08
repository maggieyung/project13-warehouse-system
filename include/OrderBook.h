#ifndef ORDERBOOK_H
#define ORDERBOOK_H

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "Order.h"
#include "inventory.h"

enum class OrderResult {
    Ok,
    MissingCustomer,
    EmptyOrder,
    InvalidQuantity,
    UnknownSku,
    // Not every line had enough available stock: the order was saved as Backordered and
    // nothing was reserved. `newId` is set.
    Backordered
};

// One line of an order that available stock cannot cover.
struct Shortage {
    std::string sku;
    int requested;
    int available;

    int missing() const { return requested - available; }
};

// Result of fulfilling, shipping, delivering, or cancelling an order.
enum class StatusChangeResult {
    Ok,
    OrderNotFound,
    InvalidTransition,  // the order's current status does not allow this change
    InsufficientStock   // confirmBackorder: some line still lacks available stock
};

std::string toString(OrderResult result);

class OrderBook {
public:
    using StockMap = Inventory;

    // Validates the order, then:
    //   every line can be filled  -> reserves all of it and stores a Pending order (Ok)
    //   any line is short         -> stores a Backordered order and reserves nothing
    //                                (Backordered; see shortages())
    // Invalid input or an unknown SKU rejects the order: nothing is stored or reserved.
    OrderResult createOrder(const std::string& customerId, const std::vector<OrderLine>& lines,
                            StockMap& stock, int& newId);

    // SKUs (after merging duplicates) whose requested quantity exceeds available stock.
    std::vector<std::string> findShortages(const std::vector<OrderLine>& lines,
                                           const StockMap& stock) const;

    // The lines (after merging duplicates) that available stock cannot cover, with how much
    // is missing.
    std::vector<Shortage> shortages(const std::vector<OrderLine>& lines,
                                    const StockMap& stock) const;

    // SKUs (after merging duplicates) that do not exist in `stock`.
    std::vector<std::string> findUnknownSkus(const std::vector<OrderLine>& lines,
                                             const StockMap& stock) const;

    std::vector<const Order*> getAllOrders() const;

    const Order* findOrder(int id) const;

    // Every order, oldest (lowest id) first. For reports.
    std::vector<const Order*> allOrders() const;

    // Pending -> Fulfilled -> Shipped -> Delivered.
    StatusChangeResult fulfillOrder(int id);
    // Fulfilled -> Shipped. The order's units leave on-hand stock and their reservation ends.
    StatusChangeResult shipOrder(int id, StockMap& stock);
    StatusChangeResult deliverOrder(int id);

    // Pending -> Cancelled gives every reserved line back to `stock`.
    // Backordered -> Cancelled has nothing reserved to give back.
    // Fulfilled, shipped, or delivered orders cannot be cancelled, and then stock is unchanged.
    StatusChangeResult cancelOrder(int id, StockMap& stock);

    // Backordered -> Pending, reserving every line, if all of them are available now.
    // Otherwise InsufficientStock and nothing changes.
    StatusChangeResult confirmBackorder(int id, StockMap& stock);

    // Backordered orders that available stock can fill now, oldest first. Each one counts
    // against the stock left after the older ones, so the list never promises the same
    // units twice.
    std::vector<int> fillableBackorders(const StockMap& stock) const;

    std::size_t size() const;

    // Puts back an order loaded from the database, exactly as saved: no stock is reserved
    // (the saved stock already reflects it). Later orders get ids after the highest restored id.
    // Returns false and changes nothing if `id` is not positive or is already used.
    bool restoreOrder(int id, const std::string& customerId, const std::vector<OrderLine>& lines,
                      OrderStatus status);

private:
    Order* findMutableOrder(int id);
    StatusChangeResult changeStatus(int id, OrderStatus next);

    std::vector<std::unique_ptr<Order>> orders_;
    int nextId_ = 1;
};

#endif
