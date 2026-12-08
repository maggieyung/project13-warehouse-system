#include <gtest/gtest.h>
#include <sstream>
#include <string>
#include "CommandRegistry.h"
#include "Commands.h"
#include "OrderBook.h"
#include "ProductCatalog.h"

// The stock, product, and report console commands, and the catalog check on `order`,
// run through the same registry the console app uses.
class CatalogCommandsTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        registerAllCommands(registry);
        catalog.addProduct(Product("SKU-100", "Widget"));
        catalog.addProduct(Product("SKU-200", "Gadget"));
        stock.addStock("SKU-100", 10);
        stock.addStock("SKU-200", 5);
    }

    std::string run(const std::string& line) { return registry.run(ctx, line); }

    OrderBook book;
    Inventory stock;
    ProductCatalog catalog;
    std::istringstream in;
    std::ostringstream out;
    AppContext ctx{book, stock, &catalog, in, out};
    CommandRegistry registry;
};

static bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

TEST_F(CatalogCommandsTest, StockAddsToActiveProduct)
{
    EXPECT_EQ(run("stock SKU-100 5"), "Stock added successfully.\nAvailable quantity: 15\nOn hand: 15, reserved: 0");
    EXPECT_EQ(stock.quantity("SKU-100"), 15);
}

TEST_F(CatalogCommandsTest, StockRejectsBadInputAndUnknownOrInactiveProducts)
{
    EXPECT_EQ(run("stock SKU-100"), "Error: Use stock <SKU> <quantity>");
    EXPECT_EQ(run("stock SKU-100 0"), "Error: Use stock <SKU> <quantity>");
    EXPECT_EQ(run("stock SKU-100 5 extra"), "Error: Use stock <SKU> <quantity>");
    EXPECT_EQ(run("stock SKU-999 5"), "Error: Product does not exist or is inactive.");

    catalog.deactivateProduct("SKU-200");
    EXPECT_EQ(run("stock SKU-200 5"), "Error: Product does not exist or is inactive.");
    EXPECT_EQ(stock.quantity("SKU-200"), 5);
}

TEST_F(CatalogCommandsTest, OrderRejectsProductsMissingFromCatalogOrInactive)
{
    stock.addStock("SKU-300", 5);  // in stock but never added to the catalog
    EXPECT_EQ(run("order C1 SKU-300:1"), "Error: Product SKU-300 does not exist.");

    catalog.deactivateProduct("SKU-200");
    EXPECT_EQ(run("order C1 SKU-100:1 SKU-200:1"), "Error: Product SKU-200 is inactive.");

    EXPECT_EQ(book.size(), 0u);
    EXPECT_EQ(stock.quantity("SKU-100"), 10);
    EXPECT_TRUE(contains(run("order C1 SKU-100:1"), "Order 1 created"));
}

TEST_F(CatalogCommandsTest, ProductCommandWritesToContextStream)
{
    EXPECT_EQ(run("product find SKU-100"), "");
    EXPECT_TRUE(contains(out.str(), "Name: Widget"));
}

TEST_F(CatalogCommandsTest, ReportsRunThroughRegistry)
{
    run("order C1 SKU-100:2");

    EXPECT_TRUE(contains(run("report summary"), "Total orders: 1"));
    EXPECT_TRUE(contains(run("report pending"), "Order ID: 1"));
    EXPECT_TRUE(contains(run("report inventory"), "SKU-100"));
    EXPECT_TRUE(contains(run("report"), "Available reports:"));
    EXPECT_TRUE(contains(run("report bogus"), "Available reports:"));
}

TEST(CatalogCommandsNoCatalogTest, CommandsNeedingCatalogExplainWhy)
{
    OrderBook book;
    Inventory stock;
    AppContext ctx{book, stock};
    CommandRegistry registry;
    registerAllCommands(registry);

    EXPECT_EQ(registry.run(ctx, "product list"), "Error: product catalog is not available.");
    EXPECT_EQ(registry.run(ctx, "report lowstock"), "Error: product catalog is not available.");
    EXPECT_TRUE(contains(registry.run(ctx, "report summary"), "Total orders: 0"));
}

TEST(InventoryCommandTest, RemovesStockSuccessfully)
{
    OrderBook book;
    Inventory stock;
    stock.addStock("SKU-100", 10);

    AppContext ctx{book, stock};
    CommandRegistry registry;
    registerAllCommands(registry);

    EXPECT_EQ(registry.run(ctx, "remove SKU-100 3"),
              "Stock removed successfully.\nAvailable quantity: 7\nOn hand: 7, reserved: 0");

    EXPECT_EQ(stock.quantity("SKU-100"), 7);
}

TEST(InventoryCommandTest, RejectsInsufficientStock)
{
    OrderBook book;
    Inventory stock;
    stock.addStock("SKU-100", 10);

    AppContext ctx{book, stock};
    CommandRegistry registry;
    registerAllCommands(registry);

    EXPECT_EQ(registry.run(ctx, "remove SKU-100 20"),
              "Error: Unable to remove stock. Check available quantity.");

    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

TEST(InventoryCommandTest, RejectsNegativeQuantity)
{
    OrderBook book;
    Inventory stock;
    stock.addStock("SKU-100", 10);

    AppContext ctx{book, stock};
    CommandRegistry registry;
    registerAllCommands(registry);

    EXPECT_EQ(registry.run(ctx, "remove SKU-100 -5"),
              "Error: Use remove <SKU> <quantity>");

    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}

TEST(InventoryCommandTest, RejectsUnknownProduct)
{
    OrderBook book;
    Inventory stock;
    ProductCatalog catalog;

    AppContext ctx{book, stock, &catalog};
    CommandRegistry registry;
    registerAllCommands(registry);

    EXPECT_EQ(registry.run(ctx, "remove UNKNOWN 3"),
              "Error: Product does not exist or is inactive.");

    EXPECT_EQ(stock.quantity("UNKNOWN"), 0);
}

TEST_F(CatalogCommandsTest, RemoveExactlyAvailableStock)
{
    EXPECT_EQ(run("remove SKU-100 10"),
              "Stock removed successfully.\nAvailable quantity: 0\nOn hand: 0, reserved: 0");

    EXPECT_EQ(stock.quantity("SKU-100"), 0);
}

TEST_F(CatalogCommandsTest, RemoveRejectsZeroQuantity)
{
    EXPECT_EQ(run("remove SKU-100 0"),
              "Error: Use remove <SKU> <quantity>");

    EXPECT_EQ(stock.quantity("SKU-100"), 10);
}