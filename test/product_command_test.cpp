#include <gtest/gtest.h>
#include <sstream>
#include "ProductCommand.h"

TEST(ProductCommandTest, CreatesProduct) {
    ProductCatalog catalog;

    std::istringstream input(
        "KB001\nKeyboard\nWired keyboard\n"
        "49.99\nA12\n10\n"
    );

    std::ostringstream output;

    runProductCommand(
        catalog, "product add", input, output
    );

    EXPECT_NE(catalog.findProduct("KB001"), nullptr);
    EXPECT_EQ(catalog.getAllProducts().size(), 1);

    EXPECT_NE(
        output.str().find("Product created successfully."),
        std::string::npos
    );
}

TEST(ProductCommandTest, RejectsDuplicateSku) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard")
    );

    std::istringstream input("KB001\n");
    std::ostringstream output;

    runProductCommand(
        catalog, "product add", input, output
    );

    EXPECT_EQ(catalog.getAllProducts().size(), 1);

    EXPECT_NE(
        output.str().find("SKU already exists."),
        std::string::npos
    );
}

TEST(ProductCommandTest, ListsProducts) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard")
    );

    catalog.addProduct(
        Product("MS001", "Mouse")
    );

    std::istringstream input;
    std::ostringstream output;

    runProductCommand(
        catalog, "product list", input, output
    );

    EXPECT_NE(
        output.str().find("Keyboard"),
        std::string::npos
    );

    EXPECT_NE(
        output.str().find("Mouse"),
        std::string::npos
    );
}

TEST(ProductCommandTest, FindsProduct) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard")
    );

    std::istringstream input;
    std::ostringstream output;

    runProductCommand(
        catalog, "product find KB001",
        input, output
    );

    EXPECT_NE(
        output.str().find("Keyboard"),
        std::string::npos
    );
}

TEST(ProductCommandTest, RejectsUnknownProduct) {
    ProductCatalog catalog;

    std::istringstream input;
    std::ostringstream output;

    runProductCommand(
        catalog, "product find UNKNOWN",
        input, output
    );

    EXPECT_NE(
        output.str().find("Product not found."),
        std::string::npos
    );
}

TEST(ProductCommandTest, SearchesProducts) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Mechanical Keyboard")
    );

    catalog.addProduct(
        Product("MS001", "Mouse")
    );

    std::istringstream input;
    std::ostringstream output;

    runProductCommand(
        catalog, "product search Keyboard",
        input, output
    );

    EXPECT_NE(
        output.str().find("Mechanical Keyboard"),
        std::string::npos
    );

    EXPECT_EQ(
        output.str().find("Mouse"),
        std::string::npos
    );
}

TEST(ProductCommandTest, EditsProduct) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard")
    );

    std::istringstream input(
        "Gaming Keyboard\nRGB keyboard\n"
        "59.99\nB15\n15\n"
    );

    std::ostringstream output;

    runProductCommand(
        catalog, "product edit KB001",
        input, output
    );

    const Product* product =
        catalog.findProduct("KB001");

    ASSERT_NE(product, nullptr);

    EXPECT_EQ(
        product->getName(), "Gaming Keyboard"
    );
}

TEST(ProductCommandTest, DeactivatesProduct) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard")
    );

    std::istringstream input;
    std::ostringstream output;

    runProductCommand(
        catalog, "product deactivate KB001",
        input, output
    );

    EXPECT_FALSE(
        catalog.isActiveProduct("KB001")
    );
}

TEST(ProductCommandTest, RejectsInvalidPrice) {
    ProductCatalog catalog;

    std::istringstream input(
        "KB001\nKeyboard\nWired keyboard\n-10\n"
    );

    std::ostringstream output;

    runProductCommand(
        catalog, "product add", input, output
    );

    EXPECT_EQ(catalog.getAllProducts().size(), 0);

    EXPECT_NE(
        output.str().find("Invalid price."),
        std::string::npos
    );
}

TEST(ProductCommandTest, RejectsInvalidThreshold) {
    ProductCatalog catalog;

    std::istringstream input(
        "KB001\nKeyboard\nWired keyboard\n"
        "49.99\nA12\n-5\n"
    );

    std::ostringstream output;

    runProductCommand(
        catalog, "product add", input, output
    );

    EXPECT_EQ(catalog.getAllProducts().size(), 0);

    EXPECT_NE(
        output.str().find("Invalid threshold."),
        std::string::npos
    );
}