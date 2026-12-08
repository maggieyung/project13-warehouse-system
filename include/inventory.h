#ifndef INVENTORY_H
#define INVENTORY_H

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// One SKU's stock. Available = on hand - reserved, and never goes below 0.
struct StockLevel {
    std::string sku;
    int onHand = 0;
    int reserved = 0;

    int available() const { return onHand - reserved; }
};

// Stock per SKU, tracked as on hand and reserved:
//   receiving stock        adds to on hand            (addStock)
//   confirming an order    reserves part of it        (reserveStock)
//   cancelling the order   releases the reservation   (releaseStock)
//   shipping the order     takes it off on hand too   (shipStock)
//   damage, recount        removes unreserved units   (removeStock)
class Inventory {
public:
    // Available quantity (on hand - reserved): what new orders can still reserve.
    int quantity(const std::string& sku) const;
    int onHand(const std::string& sku) const;
    int reserved(const std::string& sku) const;
    bool contains(const std::string& sku) const;

    // Received stock: adds `amount` to on hand. False for an empty SKU, amount <= 0, or if
    // on hand would exceed the largest int (2147483647); then nothing changes.
    bool addStock(const std::string& sku, int amount);

    // Reserves `amount` for an order if that much is available. False otherwise.
    bool reserveStock(const std::string& sku, int amount);

    // Gives back stock that an order had reserved (for example when the order is cancelled).
    // False and nothing changes if the SKU is unknown, the amount is not positive, or more
    // than is reserved.
    bool releaseStock(const std::string& sku, int amount);

    // A shipped order's units leave the warehouse: takes `amount` off on hand and releases
    // the same amount of reservation. False and nothing changes if less is reserved.
    bool shipStock(const std::string& sku, int amount);

    // Manual removal (damage, recount). Only unreserved units can be removed, so the stock
    // held for orders stays covered. False and nothing changes if less is available.
    bool removeStock(const std::string& sku, int amount);

    // Sets exact levels, creating the SKU if needed. Used when loading saved stock.
    // False for an empty SKU, negative numbers, or more reserved than on hand.
    bool setLevels(const std::string& sku, int onHand, int reserved);

    // setLevels(sku, quantity, 0).
    bool setQuantity(const std::string& sku, int quantity);

    // Every SKU with its available quantity, sorted by SKU.
    std::vector<std::pair<std::string, int>> entries() const;

    // Every SKU with on hand and reserved, sorted by SKU.
    std::vector<StockLevel> levels() const;

private:
    struct Level {
        int onHand = 0;
        int reserved = 0;
    };

    // The SKU's level for a change, or nullptr for an empty or unknown SKU or amount <= 0.
    Level* find(const std::string& sku, int amount);

    std::unordered_map<std::string, Level> levels_;
};

#endif
