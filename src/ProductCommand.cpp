#include "ProductCommand.h"
#include <sstream>

// Display the information of one product.
void displayProduct(
    const Product& product,
    std::ostream& output)
{
    output << "SKU: " << product.getSku() << "\n";
    output << "Name: " << product.getName() << "\n";
    output << "Description: "
           << product.getDescription() << "\n";
    output << "Price: "
           << product.getUnitPrice() << "\n";
    output << "Location: "
           << product.getLocation() << "\n";
    output << "Reorder threshold: "
           << product.getReorderThreshold() << "\n";

    if (product.isActive()) {
        output << "Status: Active\n";
    } else {
        output << "Status: Inactive\n";
    }

    output << "\n";
}

// Read the editable information of a product.
bool readProductDetails(
    std::string& name,
    std::string& description,
    double& price,
    std::string& location,
    int& threshold,
    std::istream& input,
    std::ostream& output)
{
    std::string priceText;
    std::string thresholdText;
    char extra;

    output << "Enter product name: ";
    if (!std::getline(input, name)) {
        return false;
    }

    output << "Enter description: ";
    if (!std::getline(input, description)) {
        return false;
    }

    output << "Enter unit price: ";
    if (!std::getline(input, priceText)) {
        return false;
    }

    std::istringstream priceInput(priceText);

    if (!(priceInput >> price) ||
        (priceInput >> extra) || price < 0) {
        output << "Error: Invalid price.\n";
        return false;
    }

    output << "Enter location: ";
    if (!std::getline(input, location)) {
        return false;
    }

    output << "Enter reorder threshold: ";
    if (!std::getline(input, thresholdText)) {
        return false;
    }

    std::istringstream thresholdInput(thresholdText);

    if (!(thresholdInput >> threshold) ||
        (thresholdInput >> extra) || threshold < 0) {
        output << "Error: Invalid threshold.\n";
        return false;
    }

    return true;
}

// Handle the product commands.
void runProductCommand(
    ProductCatalog& catalog,
    const std::string& command,
    std::istream& input,
    std::ostream& output)
{
    std::istringstream commandInput(command);

    std::string prefix;
    std::string action;
    std::string sku;

    commandInput >> prefix >> action;

    if (action == "add") {
        std::string name;
        std::string description;
        std::string location;
        double price;
        int threshold;

        output << "Enter SKU: ";
        if (!std::getline(input, sku)) {
            return;
        }

        if (sku.empty() ||
            sku.find_first_of(" \t:") != std::string::npos) {
            output << "Error: Invalid SKU.\n";
            return;
        }

        if (catalog.findProduct(sku) != nullptr) {
            output << "Error: SKU already exists.\n";
            return;
        }

        if (!readProductDetails(
                name, description, price, location,
                threshold, input, output)) {
            return;
        }

        if (!isValidProduct(sku, name, price, threshold)) {
            output << "Error: Invalid product information.\n";
            return;
        }

        Product product(
            sku, name, description,
            price, location, threshold
        );

        catalog.addProduct(product);

        output << "Product created successfully.\n";
    }

    else if (action == "list") {
        std::vector<Product> products =
            catalog.getAllProducts();

        if (products.empty()) {
            output << "No products found.\n";
            return;
        }

        for (const Product& product : products) {
            displayProduct(product, output);
        }
    }

    else if (action == "find") {
        commandInput >> sku;

        const Product* product =
            catalog.findProduct(sku);

        if (product == nullptr) {
            output << "Error: Product not found.\n";
        } else {
            displayProduct(*product, output);
        }
    }

    else if (action == "search") {
        std::string name;

        std::getline(commandInput >> std::ws, name);

        std::vector<Product> results =
            catalog.searchByName(name);

        if (results.empty()) {
            output << "No matching products found.\n";
        } else {
            for (const Product& product : results) {
                displayProduct(product, output);
            }
        }
    }

    else if (action == "edit") {
        commandInput >> sku;

        if (catalog.findProduct(sku) == nullptr) {
            output << "Error: Product not found.\n";
            return;
        }

        std::string name;
        std::string description;
        std::string location;
        double price;
        int threshold;

        if (!readProductDetails(
                name, description, price, location,
                threshold, input, output)) {
            return;
        }

        bool updated = catalog.editProduct(
            sku, name, description,
            price, location, threshold
        );

        if (updated) {
            output << "Product updated successfully.\n";
        } else {
            output << "Error: Invalid product information.\n";
        }
    }

    else if (action == "deactivate") {
        commandInput >> sku;

        if (catalog.deactivateProduct(sku)) {
            output << "Product deactivated successfully.\n";
        } else {
            output << "Error: Product not found.\n";
        }
    }

    else {
        output << "Available product commands:\n";
        output << "product add\n";
        output << "product list\n";
        output << "product find <SKU>\n";
        output << "product search <name>\n";
        output << "product edit <SKU>\n";
        output << "product deactivate <SKU>\n";
    }
}