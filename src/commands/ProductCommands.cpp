#include "Commands.h"
#include "ProductCommand.h"

#include <string>
#include <vector>

namespace {

// product add|list|find|search|edit|deactivate. These print straight to ctx.out because
// add and edit prompt for details and must show each prompt before reading the answer.
std::string runProduct(AppContext& ctx, const std::vector<std::string>& args)
{
    if (ctx.catalog == nullptr) {
        return "Error: product catalog is not available.";
    }

    std::string line = "product";
    for (const std::string& arg : args) {
        line += " " + arg;
    }
    runProductCommand(*ctx.catalog, line, ctx.in, ctx.out);
    return "";
}

} // namespace

void registerProductCommands(CommandRegistry& registry)
{
    registry.add("product",
                 "product add|list|find <SKU>|search <name>|edit <SKU>|deactivate <SKU>",
                 runProduct);
}
