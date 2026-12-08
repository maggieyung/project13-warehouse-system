#include "Commands.h"

#include <string>
#include <vector>

namespace {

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
    return "Stock added successfully.\nAvailable quantity: " +
           std::to_string(ctx.stock.quantity(sku));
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

    return "Stock removed successfully.\nAvailable quantity: " +
           std::to_string(ctx.stock.quantity(sku));
}

} // namespace

void registerInventoryCommands(CommandRegistry& registry)
{
    registry.add("stock", "stock <SKU> <quantity>", runStock);
    registry.add("remove", "remove <SKU> <quantity>", runRemove);
}