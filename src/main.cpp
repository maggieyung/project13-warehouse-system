#include <iostream>
#include <string>
#include <sstream>
#include "OrderBook.h"
#include "OrderCommand.h"
#include "ProductCatalog.h"
#include "ProductCommand.h"
#include "ReportService.h"

int main()
{
    OrderBook book;
    OrderBook::StockMap stock;
    ProductCatalog catalog;
    ReportService reports;

    // Add sample products.
    catalog.addProduct(
        Product("SKU-100", "Sample Product 1"));

    catalog.addProduct(
        Product("SKU-200", "Sample Product 2"));

    // Add sample inventory.
    stock.addStock("SKU-100", 10);
    stock.addStock("SKU-200", 5);

    std::cout << "Warehouse Order Fulfillment\n";
    std::cout << "Sample stock: SKU-100 x10, SKU-200 x5\n";

    std::cout << "\nAvailable commands:\n";
    std::cout << "product add\n";
    std::cout << "product list\n";
    std::cout << "product find <SKU>\n";
    std::cout << "product search <name>\n";
    std::cout << "product edit <SKU>\n";
    std::cout << "product deactivate <SKU>\n";
    std::cout << "stock <SKU> <quantity>\n";
    std::cout << "order <customerId> <SKU>:<qty>\n";
    std::cout << "fulfill <orderId>\n";
    std::cout << "quit\n\n";

    std::cout << "report orders\n";
    std::cout << "report summary\n";
    std::cout << "report pending\n";
    std::cout << "report inventory\n";
    std::cout << "report lowstock\n";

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

        std::istringstream commandInput(line);
        std::string command;

        commandInput >> command;

        if (command == "product") {
            runProductCommand(
                catalog, line,
                std::cin, std::cout
            );
        }


        else if (command == "stock") {
            std::string sku;
            int quantity;
            std::string extra;

            if (!(commandInput >> sku >> quantity) ||
                (commandInput >> extra) ||
                quantity <= 0) {

                std::cout << "Error: Use stock <SKU> <quantity>\n";
                continue;
            }

            if (!catalog.isActiveProduct(sku)) {
                std::cout << "Error: Product does not exist "
                          << "or is inactive.\n";
                continue;
            }

            if (stock.addStock(sku, quantity)) {
                std::cout << "Stock added successfully.\n";

                std::cout << "Available quantity: "
                          << stock.quantity(sku) << "\n";
            } else {
                std::cout << "Error: Unable to add stock.\n";
            }
        }

        else if (command == "order") {
            ParsedOrder parsed;
            std::string error;

            if (!parseOrderCommand(line, parsed, error)) {
                std::cout << "Error: " << error << "\n";
                continue;
            }

            bool validProducts = true;

            for (const OrderLine& item : parsed.lines) {

                const Product* product =
                    catalog.findProduct(item.sku);

                if (product == nullptr) {
                    std::cout << "Error: Product "
                              << item.sku
                              << " does not exist.\n";

                    validProducts = false;
                    break;
                }

                if (!product->isActive()) {
                    std::cout << "Error: Product "
                              << item.sku
                              << " is inactive.\n";

                    validProducts = false;
                    break;
                }
            }

            if (validProducts) {
                std::cout << runOrderCommand(
                    book, stock, line
                ) << "\n";
            }
        }

        else if (command == "report") {
            std::string reportType;

            commandInput >> reportType;

            if (reportType == "orders") {
                reports.showOrders(
                    book, std::cout
                );
            }

            else if (reportType == "summary") {
                reports.showOrderSummary(
                    book, std::cout
                );
            }

            else if (reportType == "pending") {
                reports.showPendingOrders(
                    book, std::cout
                );
            }

            else if (reportType == "inventory") {
                reports.showInventory(
                    catalog, stock, std::cout
                );
            }

            else if (reportType == "lowstock") {
                reports.showLowStock(
                    catalog, stock, std::cout
                );
            }

            else {
                std::cout << "Available reports:\n";
                std::cout << "report orders\n";
                std::cout << "report summary\n";
                std::cout << "report pending\n";
                std::cout << "report inventory\n";
                std::cout << "report lowstock\n";
            }
        }

        else {
            std::cout << runOrderCommand(
                book, stock, line
            ) << "\n";
        }
    }

    return 0;
}
