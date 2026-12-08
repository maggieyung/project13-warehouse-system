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
    InsufficientStock
};

// Result of fulfilling, shipping, delivering, or cancelling an order.
enum class StatusChangeResult {
    Ok,
    OrderNotFound,
    InvalidTransition  // the order's current status does not allow this change
};

std::string toString(OrderResult result);

class OrderBook {
public:
    using StockMap = Inventory;

    // Validates the order and, if every line can be filled, reserves the stock and stores the order.
    // Any failure rejects the whole order and leaves `stock` unchanged.
    OrderResult createOrder(const std::string& customerId, const std::vector<OrderLine>& lines,
                            StockMap& stock, int& newId);

    // SKUs (after merging duplicates) whose requested quantity exceeds available stock.
    std::vector<std::string> findShortages(const std::vector<OrderLine>& lines,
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
    StatusChangeResult shipOrder(int id);
    StatusChangeResult deliverOrder(int id);

    // Pending -> Cancelled. Gives every reserved line back to `stock`.
    // Fulfilled, shipped, or delivered orders cannot be cancelled, and then stock is unchanged.
    StatusChangeResult cancelOrder(int id, StockMap& stock);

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
