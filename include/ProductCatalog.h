#ifndef PRODUCTCATALOG_H
#define PRODUCTCATALOG_H

#include "product.h"
#include <vector>
#include <string>

class ProductCatalog {
private:
    std::vector<Product> products;

public:
    bool addProduct(const Product& product);

    const Product* findProduct(std::string sku) const;

    std::vector<Product> getAllProducts() const;

    std::vector<Product> searchByName(
        std::string name) const;

    bool editProduct(
        std::string sku,
        std::string name,
        std::string description,
        double price,
        std::string location,
        int reorderThreshold);

    bool deactivateProduct(std::string sku);

    bool isActiveProduct(std::string sku) const;
};

#endif