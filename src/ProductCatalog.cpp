#include "ProductCatalog.h"

// Add a product
bool ProductCatalog::addProduct(
    const Product& product)
{
    for (const Product& existing : products) {
        if (existing.getSku() == product.getSku()) {
            return false;
        }
    }

    products.push_back(product);
    return true;
}

// Find a product by SKU
const Product* ProductCatalog::findProduct(
    std::string sku) const
{
    for (const Product& product : products) {
        if (product.getSku() == sku) {
            return &product;
        }
    }

    return nullptr;
}

// Return all products
std::vector<Product>
ProductCatalog::getAllProducts() const {
    return products;
}

// Search products by name
std::vector<Product>
ProductCatalog::searchByName(
    std::string name) const
{
    std::vector<Product> results;

    if (name.empty()) {
        return results;
    }

    for (const Product& product : products) {
        if (product.getName().find(name) !=
            std::string::npos) {
            results.push_back(product);
        }
    }

    return results;
}

// Edit an existing product
bool ProductCatalog::editProduct(
    std::string sku,
    std::string name,
    std::string description,
    double price,
    std::string location,
    int reorderThreshold)
{
    for (Product& product : products) {
        if (product.getSku() == sku) {
            return product.updateDetails(
                name,
                description,
                price,
                location,
                reorderThreshold
            );
        }
    }

    return false;
}

// Deactivate an existing product
bool ProductCatalog::deactivateProduct(
    std::string sku)
{
    for (Product& product : products) {
        if (product.getSku() == sku) {
            product.deactivate();
            return true;
        }
    }

    return false;
}

// Check if a product is active
bool ProductCatalog::isActiveProduct(
    std::string sku) const
{
    for (const Product& product : products) {
        if (product.getSku() == sku) {
            return product.isActive();
        }
    }

    return false;
}