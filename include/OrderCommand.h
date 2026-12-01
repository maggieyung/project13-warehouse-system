#ifndef ORDERCOMMAND_H
#define ORDERCOMMAND_H

#include <string>
#include <vector>
#include "Order.h"
#include "OrderBook.h"

struct ParsedOrder {
    std::string customerId;
    std::vector<OrderLine> lines;
};

// Parses "order <customerId> <SKU>:<qty> ...". Returns false and sets `error` on bad input.
bool parseOrderCommand(const std::string& input, ParsedOrder& out, std::string& error);

// Runs one console line against the book and stock using every registered command
// (see Commands.h) and returns the message to show.
std::string runOrderCommand(OrderBook& book, OrderBook::StockMap& stock, const std::string& input);

#endif
