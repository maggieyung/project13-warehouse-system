#include "Order.h"

#include <utility>

std::string toString(OrderStatus status)
{
    switch (status) {
    case OrderStatus::Pending:
        return "pending";
    case OrderStatus::Fulfilled:
        return "fulfilled";
    case OrderStatus::Shipped:
        return "shipped";
    case OrderStatus::Delivered:
        return "delivered";
    case OrderStatus::Cancelled:
        return "cancelled";
    case OrderStatus::Backordered:
        return "backordered";
    }
    return "unknown";
}

bool parseOrderStatus(const std::string& text, OrderStatus& status)
{
    static const OrderStatus kAll[] = {OrderStatus::Pending, OrderStatus::Fulfilled,
                                       OrderStatus::Shipped, OrderStatus::Delivered,
                                       OrderStatus::Cancelled, OrderStatus::Backordered};
    for (OrderStatus candidate : kAll) {
        if (toString(candidate) == text) {
            status = candidate;
            return true;
        }
    }
    return false;
}

bool canTransition(OrderStatus from, OrderStatus to)
{
    struct Transition {
        OrderStatus from;
        OrderStatus to;
    };
    static const Transition kAllowed[] = {
        {OrderStatus::Pending, OrderStatus::Fulfilled},
        {OrderStatus::Pending, OrderStatus::Cancelled},
        {OrderStatus::Fulfilled, OrderStatus::Shipped},
        {OrderStatus::Shipped, OrderStatus::Delivered},
        {OrderStatus::Backordered, OrderStatus::Pending},
        {OrderStatus::Backordered, OrderStatus::Cancelled},
    };
    for (const Transition& transition : kAllowed) {
        if (transition.from == from && transition.to == to) {
            return true;
        }
    }
    return false;
}

bool holdsReservation(OrderStatus status)
{
    return status == OrderStatus::Pending || status == OrderStatus::Fulfilled;
}

Order::Order(int id, std::string customerId, std::vector<OrderLine> lines, OrderStatus status)
    : id_(id), customerId_(std::move(customerId)), lines_(std::move(lines)), status_(status)
{
}

int Order::id() const
{
    return id_;
}

const std::string& Order::customerId() const
{
    return customerId_;
}

const std::vector<OrderLine>& Order::lines() const
{
    return lines_;
}

OrderStatus Order::status() const
{
    return status_;
}

bool Order::transitionTo(OrderStatus next)
{
    if (!canTransition(status_, next)) {
        return false;
    }
    status_ = next;
    return true;
}

bool Order::markFulfilled()
{
    return transitionTo(OrderStatus::Fulfilled);
}

std::vector<OrderLine> mergeDuplicateLines(const std::vector<OrderLine>& lines)
{
    std::vector<OrderLine> merged;
    for (const OrderLine& line : lines) {
        bool found = false;
        for (OrderLine& existing : merged) {
            if (existing.sku == line.sku) {
                existing.quantity += line.quantity;
                found = true;
                break;
            }
        }
        if (!found) {
            merged.push_back(line);
        }
    }
    return merged;
}
