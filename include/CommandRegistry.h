#ifndef COMMANDREGISTRY_H
#define COMMANDREGISTRY_H

#include <functional>
#include <iostream>
#include <string>
#include <vector>
#include "OrderBook.h"
#include "ProductCatalog.h"
#include "inventory.h"

// Everything a console command may read or change.
struct AppContext {
    OrderBook& book;
    Inventory& stock;

    // Optional. When set, `stock` and `order` only accept active catalog products,
    // and the `product` and `report inventory|lowstock` commands can run.
    ProductCatalog* catalog = nullptr;

    // Where interactive commands (product add/edit) read answers and print prompts.
    std::istream& in = std::cin;
    std::ostream& out = std::cout;
};

// Handles one command. `args` are the words after the command name.
// Returns the message to show the user.
using CommandHandler =
    std::function<std::string(AppContext& ctx, const std::vector<std::string>& args)>;

class CommandRegistry {
public:
    // Registers `name` with a usage line such as "cancel <orderId>".
    // Returns false and changes nothing if `name` is empty or already registered.
    bool add(const std::string& name, const std::string& usage, CommandHandler handler);

    bool has(const std::string& name) const;

    // Splits `line` on whitespace, finds the command named by the first word, and runs it.
    // Blank or unknown input returns "Unknown command. Use: ..." listing every command.
    std::string run(AppContext& ctx, const std::string& line) const;

    // Every usage line in registration order, joined with " | ".
    std::string usage() const;

private:
    struct Entry {
        std::string name;
        std::string usage;
        CommandHandler handler;
    };

    std::vector<Entry> entries_;
};

// Helpers shared by command handlers.
std::vector<std::string> splitWhitespace(const std::string& input);

// Accepts only a whole number greater than 0 with no sign or trailing characters.
bool parsePositiveInt(const std::string& text, int& value);

#endif
