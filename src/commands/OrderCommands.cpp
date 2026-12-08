#include "Commands.h"
#include "OrderCommand.h"

#include <string>
#include <vector>

namespace {

std::string formatLines(const std::vector<OrderLine>& lines)
{
    std::string text;
    for (const OrderLine& line : lines) {
        if (!text.empty()) {
            text += ", ";
        }
        text += line.sku + " x" + std::to_string(line.quantity);
    }
    return text;
}

// "SKU-200 short by 4 (need 6, available 2), SKU-300 short by 1 (need 1, available 0)"
std::string formatShortages(const std::vector<Shortage>& shortages)
{
    std::string text;
    for (const Shortage& shortage : shortages) {
        if (!text.empty()) {
            text += ", ";
        }
        text += shortage.sku + " short by " + std::to_string(shortage.missing()) + " (need " +
                std::to_string(shortage.requested) + ", available " +
                std::to_string(shortage.available) + ")";
    }
    return text;
}

std::string joinSkus(const std::vector<std::string>& skus)
{
    std::string joined;
    for (const std::string& sku : skus) {
        if (!joined.empty()) {
            joined += ", ";
        }
        joined += sku;
    }
    return joined;
}

// Reads the single <orderId> argument of fulfill/ship/deliver/cancel/status.
// Returns an empty string on success, or the error message to show.
std::string readOrderId(const std::string& command, const std::vector<std::string>& args, int& id)
{
    if (args.size() != 1) {
        return "Error: use " + command + " <orderId>";
    }
    if (!parsePositiveInt(args[0], id)) {
        return "Error: order id must be a positive integer";
    }
    return "";
}

// Message for a fulfill/ship/deliver/cancel attempt that did not succeed.
std::string describeFailure(const OrderBook& book, int id, StatusChangeResult result,
                            OrderStatus target)
{
    const std::string name = "Order " + std::to_string(id);
    if (result == StatusChangeResult::OrderNotFound) {
        return name + " was not found.";
    }
    const OrderStatus current = book.findOrder(id)->status();
    if (current == target) {
        return name + " is already " + toString(target) + ".";
    }
    return name + " cannot be " + toString(target) + ": it is " + toString(current) + ".";
}

// fulfill, ship, and deliver only differ in the target status and the OrderBook call.
CommandHandler statusCommand(const std::string& command, OrderStatus target,
                             StatusChangeResult (OrderBook::*change)(int))
{
    return [command, target, change](AppContext& ctx, const std::vector<std::string>& args) {
        int id = 0;
        std::string error = readOrderId(command, args, id);
        if (!error.empty()) {
            return error;
        }
        StatusChangeResult result = (ctx.book.*change)(id);
        if (result == StatusChangeResult::Ok) {
            return "Order " + std::to_string(id) + " marked " + toString(target) + ".";
        }
        return describeFailure(ctx.book, id, result, target);
    };
}

std::string runOrder(AppContext& ctx, const std::vector<std::string>& args)
{
    std::string input = "order";
    for (const std::string& arg : args) {
        input += " " + arg;
    }

    ParsedOrder parsed;
    std::string error;
    if (!parseOrderCommand(input, parsed, error)) {
        return "Error: " + error;
    }

    if (ctx.catalog != nullptr) {
        for (const OrderLine& line : parsed.lines) {
            const Product* product = ctx.catalog->findProduct(line.sku);
            if (product == nullptr) {
                return "Error: Product " + line.sku + " does not exist.";
            }
            if (!product->isActive()) {
                return "Error: Product " + line.sku + " is inactive.";
            }
        }
        // An active product that has never had stock has no inventory entry yet. Give it a
        // zero one, so an order for it is backordered (demand is recorded) instead of
        // rejected as an unknown SKU.
        for (const OrderLine& line : parsed.lines) {
            if (!ctx.stock.contains(line.sku)) {
                ctx.stock.setLevels(line.sku, 0, 0);
            }
        }
    }

    int newId = 0;
    OrderResult result = ctx.book.createOrder(parsed.customerId, parsed.lines, ctx.stock, newId);
    switch (result) {
    case OrderResult::Ok:
        return "Order " + std::to_string(newId) + " created for " + parsed.customerId +
               ". Reserved: " + formatLines(ctx.book.findOrder(newId)->lines());
    case OrderResult::Backordered:
        return "Order " + std::to_string(newId) + " created for " + parsed.customerId +
               " as backordered: " + formatShortages(ctx.book.shortages(parsed.lines, ctx.stock)) +
               ". No stock was reserved. Run confirm " + std::to_string(newId) +
               " once the stock is in.";
    case OrderResult::UnknownSku:
        return "Rejected: unknown SKU " +
               joinSkus(ctx.book.findUnknownSkus(parsed.lines, ctx.stock)) +
               ". No stock was reserved.";
    default:
        return "Rejected: " + toString(result);
    }
}

std::string runCancel(AppContext& ctx, const std::vector<std::string>& args)
{
    int id = 0;
    std::string error = readOrderId("cancel", args, id);
    if (!error.empty()) {
        return error;
    }
    const Order* before = ctx.book.findOrder(id);
    const bool wasBackordered = before != nullptr && before->status() == OrderStatus::Backordered;
    StatusChangeResult result = ctx.book.cancelOrder(id, ctx.stock);
    if (result == StatusChangeResult::Ok) {
        if (wasBackordered) {
            return "Order " + std::to_string(id) +
                   " cancelled. It was backordered, so no stock was reserved.";
        }
        return "Order " + std::to_string(id) + " cancelled. Released: " +
               formatLines(ctx.book.findOrder(id)->lines());
    }
    return describeFailure(ctx.book, id, result, OrderStatus::Cancelled);
}

std::string runShip(AppContext& ctx, const std::vector<std::string>& args)
{
    int id = 0;
    std::string error = readOrderId("ship", args, id);
    if (!error.empty()) {
        return error;
    }
    StatusChangeResult result = ctx.book.shipOrder(id, ctx.stock);
    if (result == StatusChangeResult::Ok) {
        return "Order " + std::to_string(id) + " marked shipped.";
    }
    return describeFailure(ctx.book, id, result, OrderStatus::Shipped);
}

// confirm <orderId>: reserves a backordered order's stock once all of it is available.
std::string runConfirm(AppContext& ctx, const std::vector<std::string>& args)
{
    int id = 0;
    std::string error = readOrderId("confirm", args, id);
    if (!error.empty()) {
        return error;
    }
    const std::string name = "Order " + std::to_string(id);
    StatusChangeResult result = ctx.book.confirmBackorder(id, ctx.stock);
    const Order* order = ctx.book.findOrder(id);
    switch (result) {
    case StatusChangeResult::Ok:
        return name + " confirmed and pending. Reserved: " + formatLines(order->lines());
    case StatusChangeResult::InsufficientStock:
        return name + " is still backordered: " +
               formatShortages(ctx.book.shortages(order->lines(), ctx.stock)) +
               ". No stock was reserved.";
    case StatusChangeResult::InvalidTransition:
        return name + " cannot be confirmed: it is " + toString(order->status()) +
               ", not backordered.";
    default:
        return name + " was not found.";
    }
}

std::string runStatus(AppContext& ctx, const std::vector<std::string>& args)
{
    int id = 0;
    std::string error = readOrderId("status", args, id);
    if (!error.empty()) {
        return error;
    }
    const Order* order = ctx.book.findOrder(id);
    if (order == nullptr) {
        return "Order " + std::to_string(id) + " was not found.";
    }
    return "Order " + std::to_string(id) + " for " + order->customerId() + " is " +
           toString(order->status()) + ". Lines: " + formatLines(order->lines());
}

} // namespace

void registerOrderCommands(CommandRegistry& registry)
{
    registry.add("order", "order <customerId> <SKU>:<qty> [<SKU>:<qty> ...]", runOrder);
    registry.add("fulfill", "fulfill <orderId>",
                 statusCommand("fulfill", OrderStatus::Fulfilled, &OrderBook::fulfillOrder));
    registry.add("ship", "ship <orderId>", runShip);
    registry.add("deliver", "deliver <orderId>",
                 statusCommand("deliver", OrderStatus::Delivered, &OrderBook::deliverOrder));
    registry.add("cancel", "cancel <orderId>", runCancel);
    registry.add("confirm", "confirm <orderId>", runConfirm);
    registry.add("status", "status <orderId>", runStatus);
}
