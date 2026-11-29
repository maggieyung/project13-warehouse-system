#include "product.h"
#include <cmath>
#include <stdexcept>

// Constructor
Product::Product(std::string productSku,
                 std::string productName,
                 std::string productDescription,
                 double productPrice,
                 std::string productLocation,
                 int productReorderThreshold)
{
    if (!isValidProduct(productSku, productName,
                        productPrice, productReorderThreshold)) {
        throw std::invalid_argument("Invalid product information.");
    }

    sku = productSku;
    name = productName;
    description = productDescription;
    unitPrice = productPrice;
    location = productLocation;
    reorderThreshold = productReorderThreshold;
    active = true;
}

std::string Product::getSku() const {
    return sku;
}

std::string Product::getName() const {
    return name;
}

std::string Product::getDescription() const {
    return description;
}

double Product::getUnitPrice() const {
    return unitPrice;
}

std::string Product::getLocation() const {
    return location;
}

int Product::getReorderThreshold() const {
    return reorderThreshold;
}

bool Product::isActive() const {
    return active;
}

// Update product information
bool Product::updateDetails(
    std::string newName,
    std::string newDescription,
    double newPrice,
    std::string newLocation,
    int newReorderThreshold)
{
    if (!isValidProduct(sku, newName,
                        newPrice, newReorderThreshold)) {
        return false;
    }

    name = newName;
    description = newDescription;
    unitPrice = newPrice;
    location = newLocation;
    reorderThreshold = newReorderThreshold;

    return true;
}

// Deactivate a product
void Product::deactivate() {
    active = false;
}

// Validate product information
bool isValidProduct(std::string sku,
                    std::string name,
                    double price,
                    int reorderThreshold)
{
    if (sku.empty() || name.empty()) {
        return false;
    }

    if (sku.find_first_not_of(" \t\r\n") ==
        std::string::npos) {
        return false;
    }

    if (name.find_first_not_of(" \t\r\n") ==
        std::string::npos) {
        return false;
    }

    if (!std::isfinite(price) || price < 0) {
        return false;
    }

    if (reorderThreshold < 0) {
        return false;
    }

    return true;
}