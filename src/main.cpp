#include <iostream>
#include <string>
#include "CommandRegistry.h"
#include "Commands.h"
#include "OrderBook.h"
#include "ProductCatalog.h"

int main()
{
    OrderBook book;
    OrderBook::StockMap stock;
    ProductCatalog catalog;

    // Add sample products.
    catalog.addProduct(
        Product("SKU-100", "Sample Product 1"));

    catalog.addProduct(
        Product("SKU-200", "Sample Product 2"));

    // Add sample inventory.
    stock.addStock("SKU-100", 10);
    stock.addStock("SKU-200", 5);

    CommandRegistry commands;
    registerAllCommands(commands);
    AppContext ctx{book, stock, &catalog};

    std::cout << "Warehouse Order Fulfillment\n"
              << "Sample stock: SKU-100 x10, SKU-200 x5\n"
              << "\nAvailable commands:\n"
              << commands.usage() << " | quit\n\n";

    std::string line;

    while (std::cout << "> " &&
           std::getline(std::cin, line)) {

        if (line == "quit") {
            break;
        }

        if (line.find_first_not_of(" \t") ==
            std::string::npos) {
            continue;
        }

        // Interactive commands (product add/edit) print as they go and return "".
        std::string reply = commands.run(ctx, line);
        if (!reply.empty()) {
            std::cout << reply << '\n';
        }
    }

    return 0;
}
