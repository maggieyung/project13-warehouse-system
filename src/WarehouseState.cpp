#include "WarehouseState.h"

void addSampleData(WarehouseState& state)
{
    state.catalog.addProduct(Product("SKU-100", "Sample Product 1"));
    state.catalog.addProduct(Product("SKU-200", "Sample Product 2"));

    state.stock.addStock("SKU-100", 10);
    state.stock.addStock("SKU-200", 5);
}
