#include <iostream>
#include <string>
#include "CommandRegistry.h"
#include "Commands.h"
#include "OrderBook.h"

int main()
{
    OrderBook book;
    OrderBook::StockMap stock;
    stock.addStock("SKU-100", 10);
    stock.addStock("SKU-200", 5);

    CommandRegistry commands;
    registerAllCommands(commands);
    AppContext ctx{book, stock};

    std::cout << "Warehouse Order Fulfillment\n"
              << "Sample stock: SKU-100 x10, SKU-200 x5\n"
              << "Commands: " << commands.usage() << " | quit\n";

    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        if (line == "quit") {
            break;
        }
        if (line.find_first_not_of(" \t") == std::string::npos) {
            continue;
        }
        std::cout << commands.run(ctx, line) << '\n';
    }
    return 0;
}
