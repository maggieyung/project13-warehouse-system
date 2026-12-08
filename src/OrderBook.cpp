#include "OrderBook.h"

#include <limits>
#include <map>

namespace {

// True when every SKU's total quantity (duplicate lines added together) fits in an int, so
// mergeDuplicateLines cannot overflow.
bool totalsFit(const std::vector<OrderLine>& lines)
{
    std::map<std::string, long long> totals;
    for (const OrderLine& line : lines) {
        long long& total = totals[line.sku];
        total += line.quantity;
        if (total > std::numeric_limits<int>::max()) {
            return false;
        }
    }
    return true;
}

// Reserves every line, or none: if one fails, the lines already reserved are released.
bool reserveAll(const std::vector<OrderLine>& lines, Inventory& stock)
{
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!stock.reserveStock(lines[i].sku, lines[i].quantity)) {
            for (std::size_t j = 0; j < i; ++j) {
                stock.releaseStock(lines[j].sku, lines[j].quantity);
            }
            return false;
        }
    }
    return true;
}

} // namespace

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
        return "each SKU's quantity must be from 1 to 2147483647";
    case OrderResult::UnknownSku:
        return "unknown SKU";
    case OrderResult::Backordered:
        return "backordered";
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
    if (!totalsFit(lines)) {
        return OrderResult::InvalidQuantity;
    }

    std::vector<OrderLine> merged = mergeDuplicateLines(lines);
    if (!findUnknownSkus(merged, stock).empty()) {
        return OrderResult::UnknownSku;
    }
    if (!shortages(merged, stock).empty()) {
        // Whole order or nothing: keep it as a backorder and reserve none of it.
        newId = nextId_++;
        orders_.push_back(
            std::make_unique<Order>(newId, customerId, merged, OrderStatus::Backordered));
        return OrderResult::Backordered;
    }

    // shortages() found every merged line available; still, never store an order whose
    // stock was not reserved.
    if (!reserveAll(merged, stock)) {
        return OrderResult::InvalidQuantity;
    }
    newId = nextId_++;
    orders_.push_back(std::make_unique<Order>(newId, customerId, merged));
    return OrderResult::Ok;
}

std::vector<Shortage> OrderBook::shortages(const std::vector<OrderLine>& lines,
                                           const StockMap& stock) const
{
    std::vector<Shortage> missing;
    for (const OrderLine& line : mergeDuplicateLines(lines)) {
        const int available = stock.quantity(line.sku);
        if (line.quantity > available) {
            missing.push_back({line.sku, line.quantity, available});
        }
    }
    return missing;
}

std::vector<std::string> OrderBook::findShortages(const std::vector<OrderLine>& lines,
                                                  const StockMap& stock) const
{
    std::vector<std::string> skus;
    for (const Shortage& shortage : shortages(lines, stock)) {
        skus.push_back(shortage.sku);
    }
    return skus;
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

StatusChangeResult OrderBook::shipOrder(int id, StockMap& stock)
{
    Order* order = findMutableOrder(id);
    if (order == nullptr) {
        return StatusChangeResult::OrderNotFound;
    }
    if (!order->transitionTo(OrderStatus::Shipped)) {
        return StatusChangeResult::InvalidTransition;
    }
    // A fulfilled order holds a reservation for every line, so each one ships.
    for (const OrderLine& line : order->lines()) {
        stock.shipStock(line.sku, line.quantity);
    }
    return StatusChangeResult::Ok;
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

    // A pending order reserved every (merged) line, so each release succeeds. A backorder
    // reserved nothing.
    if (holdsReservation(order->status())) {
        for (const OrderLine& line : order->lines()) {
            stock.releaseStock(line.sku, line.quantity);
        }
    }
    order->transitionTo(OrderStatus::Cancelled);
    return StatusChangeResult::Ok;
}

StatusChangeResult OrderBook::confirmBackorder(int id, StockMap& stock)
{
    Order* order = findMutableOrder(id);
    if (order == nullptr) {
        return StatusChangeResult::OrderNotFound;
    }
    if (order->status() != OrderStatus::Backordered) {
        return StatusChangeResult::InvalidTransition;
    }
    if (!shortages(order->lines(), stock).empty() || !reserveAll(order->lines(), stock)) {
        return StatusChangeResult::InsufficientStock;
    }
    order->transitionTo(OrderStatus::Pending);
    return StatusChangeResult::Ok;
}

std::vector<int> OrderBook::fillableBackorders(const StockMap& stock) const
{
    // Work on a copy, reserving for each fillable backorder in turn (orders_ is oldest first).
    StockMap left = stock;
    std::vector<int> fillable;
    for (const std::unique_ptr<Order>& order : orders_) {
        if (order->status() != OrderStatus::Backordered ||
            !shortages(order->lines(), left).empty()) {
            continue;
        }
        for (const OrderLine& line : order->lines()) {
            left.reserveStock(line.sku, line.quantity);
        }
        fillable.push_back(order->id());
    }
    return fillable;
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