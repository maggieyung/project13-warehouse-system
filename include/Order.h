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
enum class OrderStatus {
    Pending,
    Fulfilled,
    Shipped,
    Delivered,
    Cancelled
};

std::string toString(OrderStatus status);

// Reverse of toString. Returns false and leaves `status` unchanged for unknown text.
bool parseOrderStatus(const std::string& text, OrderStatus& status);

// True when an order in status `from` may move to status `to`.
bool canTransition(OrderStatus from, OrderStatus to);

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
