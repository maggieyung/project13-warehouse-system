#ifndef INVENTORY_H
#define INVENTORY_H

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class Inventory {
public:
    int quantity(const std::string& sku) const;
    bool contains(const std::string& sku) const;
    bool addStock(const std::string& sku, int amount);
    bool reserveStock(const std::string& sku, int amount);
    bool removeStock(const std::string& sku, int amount);

    // Gives back stock that an order had reserved (for example when the order is cancelled).
    // Returns false and changes nothing if the SKU is unknown or the amount is not positive.
    bool releaseStock(const std::string& sku, int amount);

    // Sets the exact available quantity, creating the SKU if needed. Used when loading saved
    // stock, where 0 is valid (the SKU is known but sold out). Returns false for an empty SKU
    // or a negative quantity.
    bool setQuantity(const std::string& sku, int quantity);

    // Every SKU with its available quantity, sorted by SKU.
    std::vector<std::pair<std::string, int>> entries() const;

private:
    std::unordered_map<std::string, int> quantities_;
};

#endif
