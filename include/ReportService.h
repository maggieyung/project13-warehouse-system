#ifndef REPORTSERVICE_H
#define REPORTSERVICE_H

#include "OrderBook.h"
#include "ProductCatalog.h"
#include <iostream>

class ReportService {
public:
    void showOrders(
        const OrderBook& book,
        std::ostream& output) const;

    void showOrderSummary(
        const OrderBook& book,
        std::ostream& output) const;

    void showPendingOrders(
        const OrderBook& book,
        std::ostream& output) const;

    void showInventory(
        const ProductCatalog& catalog,
        const OrderBook::StockMap& stock,
        std::ostream& output) const;

    void showLowStock(
        const ProductCatalog& catalog,
        const OrderBook::StockMap& stock,
        std::ostream& output) const;
};

#endif