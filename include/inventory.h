#ifndef INVENTORY_H
#define INVENTORY_H

#include <string>
#include <unordered_map>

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

private:
    std::unordered_map<std::string, int> quantities_;
};

#endif
