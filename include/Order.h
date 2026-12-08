#ifndef ORDER_H
#define ORDER_H

#include <string>
#include <vector>

struct OrderLine {
    std::string sku;
    int quantity;
};

// Allowed changes (see canTransition):
//   Pending -> Fulfilled -> Shipped -> Delivered
//   Pending -> Cancelled
//   Backordered -> Pending      (once its stock is available; see OrderBook::confirmBackorder)
//   Backordered -> Cancelled
//
// Pending and Fulfilled orders hold reserved stock. A Backordered order reserves nothing.
// Shipping takes the reserved units off on-hand stock.
enum class OrderStatus {
    Pending,
    Fulfilled,
    Shipped,
    Delivered,
    Cancelled,
    Backordered
};

std::string toString(OrderStatus status);

// Reverse of toString. Returns false and leaves `status` unchanged for unknown text.
bool parseOrderStatus(const std::string& text, OrderStatus& status);

// True when an order in status `from` may move to status `to`.
bool canTransition(OrderStatus from, OrderStatus to);

// True for the statuses whose order has stock reserved (Pending, Fulfilled).
bool holdsReservation(OrderStatus status);

class Order {
public:
    // `status` is only set to something other than Pending when restoring a saved order.
    Order(int id, std::string customerId, std::vector<OrderLine> lines,
          OrderStatus status = OrderStatus::Pending);

    int id() const;
    const std::string& customerId() const;
    const std::vector<OrderLine>& lines() const;
    OrderStatus status() const;

    // Moves to `next` if the transition table allows it. Returns false and changes nothing otherwise.
    bool transitionTo(OrderStatus next);
    bool markFulfilled();

private:
    int id_;
    std::string customerId_;
    std::vector<OrderLine> lines_;
    OrderStatus status_ = OrderStatus::Pending;
};

// Combines lines with the same SKU into one line, keeping first-seen order.
std::vector<OrderLine> mergeDuplicateLines(const std::vector<OrderLine>& lines);

#endif
