#ifndef WAREHOUSESTATE_H
#define WAREHOUSESTATE_H

#include "OrderBook.h"
#include "ProductCatalog.h"
#include "inventory.h"

// Everything the warehouse keeps: products, available stock, and orders.
struct WarehouseState {
    OrderBook book;
    Inventory stock;
    ProductCatalog catalog;
};

// The starting sample used for a brand-new database (or --memory mode):
// SKU-100 x10 and SKU-200 x5, both active.
void addSampleData(WarehouseState& state);

#endif
