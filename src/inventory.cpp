#include "inventory.h"

#include <algorithm>
#include <limits>

int Inventory::quantity(const std::string& sku) const
{
    auto it = levels_.find(sku);
    return it == levels_.end() ? 0 : it->second.onHand - it->second.reserved;
}

int Inventory::onHand(const std::string& sku) const
{
    auto it = levels_.find(sku);
    return it == levels_.end() ? 0 : it->second.onHand;
}

int Inventory::reserved(const std::string& sku) const
{
    auto it = levels_.find(sku);
    return it == levels_.end() ? 0 : it->second.reserved;
}

bool Inventory::contains(const std::string& sku) const
{
    return levels_.find(sku) != levels_.end();
}

Inventory::Level* Inventory::find(const std::string& sku, int amount)
{
    if (sku.empty() || amount <= 0) {
        return nullptr;
    }
    auto it = levels_.find(sku);
    return it == levels_.end() ? nullptr : &it->second;
}

bool Inventory::addStock(const std::string& sku, int amount)
{
    if (sku.empty() || amount <= 0) {
        return false;
    }
    Level& level = levels_[sku];  // a new SKU starts at 0, which no int amount overflows
    if (amount > std::numeric_limits<int>::max() - level.onHand) {
        return false;
    }
    level.onHand += amount;
    return true;
}

bool Inventory::reserveStock(const std::string& sku, int amount)
{
    Level* level = find(sku, amount);
    if (level == nullptr || level->onHand - level->reserved < amount) {
        return false;
    }
    level->reserved += amount;
    return true;
}

bool Inventory::releaseStock(const std::string& sku, int amount)
{
    Level* level = find(sku, amount);
    if (level == nullptr || level->reserved < amount) {
        return false;
    }
    level->reserved -= amount;
    return true;
}

bool Inventory::shipStock(const std::string& sku, int amount)
{
    Level* level = find(sku, amount);
    if (level == nullptr || level->reserved < amount) {
        return false;
    }
    level->reserved -= amount;
    level->onHand -= amount;
    return true;
}

bool Inventory::removeStock(const std::string& sku, int amount)
{
    Level* level = find(sku, amount);
    if (level == nullptr || level->onHand - level->reserved < amount) {
        return false;
    }
    level->onHand -= amount;
    return true;
}

bool Inventory::setLevels(const std::string& sku, int onHand, int reserved)
{
    if (sku.empty() || onHand < 0 || reserved < 0 || reserved > onHand) {
        return false;
    }
    levels_[sku] = Level{onHand, reserved};
    return true;
}

bool Inventory::setQuantity(const std::string& sku, int quantity)
{
    return setLevels(sku, quantity, 0);
}

std::vector<std::pair<std::string, int>> Inventory::entries() const
{
    std::vector<std::pair<std::string, int>> all;
    all.reserve(levels_.size());
    for (const auto& entry : levels_) {
        all.emplace_back(entry.first, entry.second.onHand - entry.second.reserved);
    }
    std::sort(all.begin(), all.end());
    return all;
}

std::vector<StockLevel> Inventory::levels() const
{
    std::vector<StockLevel> all;
    all.reserve(levels_.size());
    for (const auto& entry : levels_) {
        all.push_back({entry.first, entry.second.onHand, entry.second.reserved});
    }
    std::sort(all.begin(), all.end(),
              [](const StockLevel& a, const StockLevel& b) { return a.sku < b.sku; });
    return all;
}
