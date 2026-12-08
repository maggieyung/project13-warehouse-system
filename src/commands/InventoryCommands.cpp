#include "Commands.h"

#include <string>
#include <vector>

namespace {

// "Available quantity: 12\nOn hand: 15, reserved: 3"
std::string describeLevels(const Inventory& stock, const std::string& sku)
{
    return "Available quantity: " + std::to_string(stock.quantity(sku)) +
           "\nOn hand: " + std::to_string(stock.onHand(sku)) +
           ", reserved: " + std::to_string(stock.reserved(sku));
}

// After stock comes in: the backordered orders it can now fill, oldest first.
std::string describeFillableBackorders(const OrderBook& book, const Inventory& stock)
{
    const std::vector<int> fillable = book.fillableBackorders(stock);
    if (fillable.empty()) {
        return "";
    }
    std::string ids;
    for (int id : fillable) {
        ids += (ids.empty() ? "#" : ", #") + std::to_string(id);
    }
    return "\nBackordered orders that can now be filled (oldest first): " + ids +
           ". Run confirm <orderId> to reserve their stock.";
}

std::string runStock(AppContext& ctx, const std::vector<std::string>& args)
{
    int quantity = 0;
    if (args.size() != 2 || !parsePositiveInt(args[1], quantity)) {
        return "Error: Use stock <SKU> <quantity>";
    }

    const std::string& sku = args[0];
    if (ctx.catalog != nullptr && !ctx.catalog->isActiveProduct(sku)) {
        return "Error: Product does not exist or is inactive.";
    }

    if (!ctx.stock.addStock(sku, quantity)) {
        return "Error: Unable to add stock.";
    }
    return "Stock added successfully.\n" + describeLevels(ctx.stock, sku) +
           describeFillableBackorders(ctx.book, ctx.stock);
}

std::string runRemove(AppContext& ctx, const std::vector<std::string>& args)
{
    int quantity = 0;

    if (args.size() != 2 || !parsePositiveInt(args[1], quantity)) {
        return "Error: Use remove <SKU> <quantity>";
    }

    const std::string& sku = args[0];

    if (ctx.catalog != nullptr && !ctx.catalog->isActiveProduct(sku)) {
        return "Error: Product does not exist or is inactive.";
    }

    if (!ctx.stock.removeStock(sku, quantity)) {
        return "Error: Unable to remove stock. Check available quantity.";
    }

    return "Stock removed successfully.\n" + describeLevels(ctx.stock, sku);
}

} // namespace

void registerInventoryCommands(CommandRegistry& registry)
{
    registry.add("stock", "stock <SKU> <quantity>", runStock);
    registry.add("remove", "remove <SKU> <quantity>", runRemove);
}