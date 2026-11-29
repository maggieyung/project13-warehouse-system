#include <gtest/gtest.h>
#include "product.h"

TEST(ProductTest, CreatesValidProduct)
{
    ASSERT_TRUE(isValidProduct("KB001", "Keyboard"));

    Product product("KB001", "Keyboard");

    EXPECT_EQ(product.getSku(), "KB001");
    EXPECT_EQ(product.getName(), "Keyboard");
}

TEST(ProductTest, RejectsEmptySku)
{
    EXPECT_FALSE(isValidProduct("", "Keyboard"));
}

TEST(ProductTest, RejectsEmptyName)
{
    EXPECT_FALSE(isValidProduct("KB001", ""));
}

TEST(ProductTest, StoresProductDetails) {
    Product product(
        "KB001",
        "Keyboard",
        "Wired keyboard",
        49.99,
        "A12",
        10
    );

    EXPECT_EQ(product.getDescription(), "Wired keyboard");
    EXPECT_DOUBLE_EQ(product.getUnitPrice(), 49.99);
    EXPECT_EQ(product.getLocation(), "A12");
    EXPECT_EQ(product.getReorderThreshold(), 10);
}

TEST(ProductTest, RejectsNegativePrice) {
    EXPECT_FALSE(
        isValidProduct("KB001", "Keyboard", -10.0)
    );
}

TEST(ProductTest, RejectsNegativeThreshold) {
    EXPECT_FALSE(
        isValidProduct("KB001", "Keyboard", 49.99, -1)
    );
}

TEST(ProductTest, UpdatesProduct) {
    Product product("KB001", "Keyboard");

    EXPECT_TRUE(product.updateDetails(
        "Gaming Keyboard",
        "RGB keyboard",
        59.99,
        "B12",
        15
    ));

    EXPECT_EQ(product.getName(), "Gaming Keyboard");
    EXPECT_EQ(product.getSku(), "KB001");
}

TEST(ProductTest, RejectsInvalidUpdate) {
    Product product("KB001", "Keyboard");

    EXPECT_FALSE(product.updateDetails(
        "", "", -10.0, "", -1
    ));

    EXPECT_EQ(product.getName(), "Keyboard");
}

TEST(ProductTest, DeactivatesProduct) {
    Product product("KB001", "Keyboard");

    EXPECT_TRUE(product.isActive());

    product.deactivate();

    EXPECT_FALSE(product.isActive());
}
