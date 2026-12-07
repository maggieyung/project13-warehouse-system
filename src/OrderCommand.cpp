#include "OrderCommand.h"

#include "CommandRegistry.h"
#include "Commands.h"

namespace {

const char* const kOrderUsage = "order <customerId> <SKU>:<qty> [<SKU>:<qty> ...]";

CommandRegistry makeDefaultRegistry()
{
    CommandRegistry registry;
    registerAllCommands(registry);
    return registry;
}

} // namespace

bool parseOrderCommand(const std::string& input, ParsedOrder& out, std::string& error)
{
    std::vector<std::string> tokens = splitWhitespace(input);
    if (tokens.empty() || tokens[0] != "order") {
        error = std::string("command must start with 'order'. Use: ") + kOrderUsage;
        return false;
    }
    if (tokens.size() < 2) {
        error = std::string("missing customer id. Use: ") + kOrderUsage;
        return false;
    }
    if (tokens.size() < 3) {
        error = std::string("order needs at least one <SKU>:<qty> line. Use: ") + kOrderUsage;
        return false;
    }

    ParsedOrder parsed;
    parsed.customerId = tokens[1];
    for (std::size_t i = 2; i < tokens.size(); ++i) {
        const std::string& token = tokens[i];
        std::size_t colon = token.rfind(':');
        if (colon == std::string::npos) {
            error = "'" + token + "' is not in <SKU>:<qty> form";
            return false;
        }
        std::string sku = token.substr(0, colon);
        if (sku.empty()) {
            error = "'" + token + "' is missing a SKU";
            return false;
        }
        int quantity = 0;
        if (!parsePositiveInt(token.substr(colon + 1), quantity)) {
            error = "'" + token + "' needs a whole-number quantity greater than 0";
            return false;
        }
        parsed.lines.push_back({sku, quantity});
    }

    out = parsed;
    return true;
}

std::string runOrderCommand(OrderBook& book, OrderBook::StockMap& stock, const std::string& input)
{
    static const CommandRegistry registry = makeDefaultRegistry();
    AppContext ctx{book, stock};
    return registry.run(ctx, input);
}
