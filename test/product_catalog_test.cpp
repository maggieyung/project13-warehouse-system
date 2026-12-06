#include <gtest/gtest.h>
#include "ProductCatalog.h"

TEST(ProductCatalogTest, AddsProducts) {
    ProductCatalog catalog;

    EXPECT_TRUE(catalog.addProduct(
        Product("KB001", "Keyboard")));

    EXPECT_TRUE(catalog.addProduct(
        Product("MS001", "Mouse")));

    EXPECT_EQ(catalog.getAllProducts().size(), 2);
}

TEST(ProductCatalogTest, RejectsDuplicateSku) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard"));

    EXPECT_FALSE(catalog.addProduct(
        Product("KB001", "Gaming Keyboard")));

    EXPECT_EQ(catalog.getAllProducts().size(), 1);
}

TEST(ProductCatalogTest, FindsProduct) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard"));

    const Product* product =
        catalog.findProduct("KB001");

    ASSERT_NE(product, nullptr);
    EXPECT_EQ(product->getName(), "Keyboard");
}

TEST(ProductCatalogTest, RejectsUnknownSku) {
    ProductCatalog catalog;

    EXPECT_EQ(
        catalog.findProduct("UNKNOWN"),
        nullptr
    );
}

TEST(ProductCatalogTest, SearchesByName) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Mechanical Keyboard"));

    catalog.addProduct(
        Product("MS001", "Mouse"));

    std::vector<Product> results =
        catalog.searchByName("Keyboard");

    ASSERT_EQ(results.size(), 1);
    EXPECT_EQ(results[0].getSku(), "KB001");
}

TEST(ProductCatalogTest, EditsProduct) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard"));

    EXPECT_TRUE(catalog.editProduct(
        "KB001",
        "Gaming Keyboard",
        "RGB keyboard",
        59.99,
        "B12",
        15
    ));

    const Product* product =
        catalog.findProduct("KB001");

    ASSERT_NE(product, nullptr);
    EXPECT_EQ(product->getName(), "Gaming Keyboard");
}

TEST(ProductCatalogTest, DeactivatesProduct) {
    ProductCatalog catalog;

    catalog.addProduct(
        Product("KB001", "Keyboard"));

    EXPECT_TRUE(catalog.deactivateProduct("KB001"));

    EXPECT_FALSE(catalog.isActiveProduct("KB001"));

    EXPECT_NE(catalog.findProduct("KB001"), nullptr);
}