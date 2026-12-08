#include <iostream>
#include <memory>
#include <string>
#include "CommandRegistry.h"
#include "Commands.h"
#include "PostgresStore.h"
#include "WarehouseState.h"

namespace {

void printUsage()
{
    std::cout << "Usage: warehouse [--db <connection-url>] [--memory]\n"
              << "  --db       PostgreSQL URL (default: $WAREHOUSE_DB_URL, or the\n"
              << "             docker-compose database on localhost:5432)\n"
              << "  --memory   keep everything in memory with the sample data; nothing is saved\n";
}

} // namespace

int main(int argc, char* argv[])
{
    std::string url = defaultConnectionString();
    bool inMemory = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--memory") {
            inMemory = true;
        } else if (arg == "--db" && i + 1 < argc) {
            url = argv[++i];
        } else {
            printUsage();
            return arg == "--help" || arg == "-h" ? 0 : 2;
        }
    }

    std::unique_ptr<PostgresStore> store;
    WarehouseState memoryState;
    if (inMemory) {
        addSampleData(memoryState);
    } else {
        try {
            store = std::make_unique<PostgresStore>(url);
            store->initialize();
        } catch (const DatabaseError& error) {
            std::cerr << error.what() << "\n\n"
                      << "Start the database with `docker compose up -d` (see README.md),\n"
                      << "set WAREHOUSE_DB_URL, or run `warehouse --memory` to try it without one.\n";
            return 1;
        }
    }

    CommandRegistry commands;
    registerAllCommands(commands);

    std::cout << "Warehouse Order Fulfillment\n"
              << (inMemory ? "In-memory session with sample stock (SKU-100 x10, SKU-200 x5). "
                             "Nothing is saved.\n"
                           : "Connected to PostgreSQL. Changes are saved as you go.\n")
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
        std::string reply;
        auto runLine = [&](WarehouseState& state) {
            AppContext ctx{state.book, state.stock, &state.catalog};
            reply = commands.run(ctx, line);
            return true;  // only rows that actually changed are written
        };

        try {
            if (store) {
                store->transact(runLine);
            } else {
                runLine(memoryState);
            }
        } catch (const DatabaseError& error) {
            reply = std::string(error.what()) + "\nNothing was saved for that command.";
        }

        if (!reply.empty()) {
            std::cout << reply << '\n';
        }
    }

    return 0;
}
