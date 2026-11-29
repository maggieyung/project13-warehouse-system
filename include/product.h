#ifndef PRODUCT_H
#define PRODUCT_H

#include <string>

class Product {
private:
    std::string sku;
    std::string name;
    std::string description;
    double unitPrice;
    std::string location;
    int reorderThreshold;
    bool active;

public:
    Product(std::string productSku,
            std::string productName,
            std::string productDescription = "",
            double productPrice = 0.0,
            std::string productLocation = "",
            int productReorderThreshold = 0);

    std::string getSku() const;
    std::string getName() const;
    std::string getDescription() const;
    double getUnitPrice() const;
    std::string getLocation() const;
    int getReorderThreshold() const;
    bool isActive() const;

    bool updateDetails(std::string newName,
                       std::string newDescription,
                       double newPrice,
                       std::string newLocation,
                       int newReorderThreshold);

    void deactivate();
};

bool isValidProduct(std::string sku,
                    std::string name,
                    double price = 0.0,
                    int reorderThreshold = 0);

#endif
