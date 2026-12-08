#include "OrderBook.h"

std::string toString(OrderResult result)
{
    switch (result) {
    case OrderResult::Ok:
        return "ok";
    case OrderResult::MissingCustomer:
        return "missing customer id";
    case OrderResult::EmptyOrder:
        return "order has no lines";
    case OrderResult::InvalidQuantity:
        return "quantity must be greater than 0";
    case OrderResult::UnknownSku:
        return "unknown SKU";
    case OrderResult::InsufficientStock:
        return "insufficient stock";
    }
    return "unknown result";
}

OrderResult OrderBook::createOrder(const std::string& customerId,
                                   const std::vector<OrderLine>& lines,
                                   StockMap& stock, int& newId)
{
    if (customerId.empty()) {
        return OrderResult::MissingCustomer;
    }
    if (lines.empty()) {
        return OrderResult::EmptyOrder;
    }
    for (const OrderLine& line : lines) {
        if (line.quantity <= 0) {
            return OrderResult::InvalidQuantity;
        }
    }

    std::vector<OrderLine> merged = mergeDuplicateLines(lines);
    if (!findUnknownSkus(merged, stock).empty()) {
        return OrderResult::UnknownSku;
    }
    if (!findShortages(merged, stock).empty()) {
        return OrderResult::InsufficientStock;
    }

    // Every line fits, so reserve all of them together.
    for (const OrderLine& line : merged) {
        if (!stock.reserveStock(line.sku, line.quantity)) {
            return OrderResult::InsufficientStock;
        }
    }
    newId = nextId_++;
    orders_.push_back(std::make_unique<Order>(newId, customerId, merged));
    return OrderResult::Ok;
}

std::vector<std::string> OrderBook::findShortages(const std::vector<OrderLine>& lines,
                                                  const StockMap& stock) const
{
    std::vector<std::string> shortages;
    for (const OrderLine& line : mergeDuplicateLines(lines)) {
        if (line.quantity > stock.quantity(line.sku)) {
            shortages.push_back(line.sku);
        }
    }
    return shortages;
}

std::vector<std::string> OrderBook::findUnknownSkus(const std::vector<OrderLine>& lines,
                                                    const StockMap& stock) const
{
    std::vector<std::string> unknown;
    for (const OrderLine& line : mergeDuplicateLines(lines)) {
        if (!stock.contains(line.sku)) {
            unknown.push_back(line.sku);
        }
    }
    return unknown;
}

const Order* OrderBook::findOrder(int id) const
{
    for (const std::unique_ptr<Order>& order : orders_) {
        if (order->id() == id) {
            return order.get();
        }
    }
    return nullptr;
}

Order* OrderBook::findMutableOrder(int id)
{
    for (const std::unique_ptr<Order>& order : orders_) {
        if (order->id() == id) {
            return order.get();
        }
    }
    return nullptr;
}

std::vector<const Order*> OrderBook::allOrders() const
{
    // Ids are handed out in increasing order, so storage order is already oldest first.
    std::vector<const Order*> all;
    all.reserve(orders_.size());
    for (const std::unique_ptr<Order>& order : orders_) {
        all.push_back(order.get());
    }
    return all;
}

StatusChangeResult OrderBook::changeStatus(int id, OrderStatus next)
{
    Order* order = findMutableOrder(id);
    if (order == nullptr) {
        return StatusChangeResult::OrderNotFound;
    }
    return order->transitionTo(next) ? StatusChangeResult::Ok
                                     : StatusChangeResult::InvalidTransition;
}

StatusChangeResult OrderBook::fulfillOrder(int id)
{
    return changeStatus(id, OrderStatus::Fulfilled);
}

StatusChangeResult OrderBook::shipOrder(int id)
{
    return changeStatus(id, OrderStatus::Shipped);
}

StatusChangeResult OrderBook::deliverOrder(int id)
{
    return changeStatus(id, OrderStatus::Delivered);
}

StatusChangeResult OrderBook::cancelOrder(int id, StockMap& stock)
{
    Order* order = findMutableOrder(id);
    if (order == nullptr) {
        return StatusChangeResult::OrderNotFound;
    }
    if (!canTransition(order->status(), OrderStatus::Cancelled)) {
        return StatusChangeResult::InvalidTransition;
    }

    // Lines were merged and reserved against existing SKUs at creation, so each release succeeds.
    for (const OrderLine& line : order->lines()) {
        stock.releaseStock(line.sku, line.quantity);
    }
    order->transitionTo(OrderStatus::Cancelled);
    return StatusChangeResult::Ok;
}

bool OrderBook::restoreOrder(int id, const std::string& customerId,
                             const std::vector<OrderLine>& lines, OrderStatus status)
{
    if (id <= 0 || findOrder(id) != nullptr) {
        return false;
    }
    auto order = std::make_unique<Order>(id, customerId, lines, status);
    // Keep orders_ sorted by id so allOrders() stays oldest first.
    auto position = orders_.begin();
    while (position != orders_.end() && (*position)->id() < id) {
        ++position;
    }
    orders_.insert(position, std::move(order));
    if (id >= nextId_) {
        nextId_ = id + 1;
    }
    return true;
}

std::size_t OrderBook::size() const
{
    return orders_.size();
}

std::vector<const Order*>
OrderBook::getAllOrders() const
{
    std::vector<const Order*> results;

    for (const std::unique_ptr<Order>& order : orders_) {
        results.push_back(order.get());
    }

    return results;
}