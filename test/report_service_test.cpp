#include <gtest/gtest.h>
#include <sstream>
#include "ReportService.h"

TEST(ReportServiceTest, EmptyOrderReport) {
    OrderBook book;
    ReportService reports;

    std::ostringstream output;

    reports.showOrders(book, output);

    EXPECT_NE(
        output.str().find("No orders found."),
        std::string::npos
    );
}

TEST(ReportServiceTest, DisplaysOrders) {
    OrderBook book;
    OrderBook::StockMap stock;
    ReportService reports;

    stock.addStock("KB001", 10);

    std::vector<OrderLine> lines = {
        {"KB001", 3}
    };

    int orderId = 0;

    ASSERT_EQ(
        book.createOrder(
            "C1", lines, stock, orderId
        ),
        OrderResult::Ok
    );

    std::ostringstream output;

    reports.showOrders(book, output);

    EXPECT_NE(
        output.str().find("Customer: C1"),
        std::string::npos
    );

    EXPECT_NE(
        output.str().find("KB001 x3"),
        std::string::npos
    );
}

TEST(ReportServiceTest, CountsPendingOrders) {
    OrderBook book;
    OrderBook::StockMap stock;
    ReportService reports;

    stock.addStock("KB001", 10);

    std::vector<OrderLine> lines = {
        {"KB001", 2}
    };

    int orderId = 0;

    ASSERT_EQ(
        book.createOrder(
            "C1", lines, stock, orderId
        ),
        OrderResult::Ok
    );

    ASSERT_EQ(
        book.createOrder(
            "C2", lines, stock, orderId
        ),
        OrderResult::Ok
    );

    std::ostringstream output;

    reports.showOrderSummary(book, output);

    EXPECT_NE(
        output.str().find("Total orders: 2"),
        std::string::npos
    );

    EXPECT_NE(
        output.str().find("Pending orders: 2"),
        std::string::npos
    );
}

TEST(ReportServiceTest, CountsFulfilledOrders) {
    OrderBook book;
    OrderBook::StockMap stock;
    ReportService reports;

    stock.addStock("KB001", 10);

    std::vector<OrderLine> lines = {
        {"KB001", 3}
    };

    int orderId = 0;

    ASSERT_EQ(
        book.createOrder(
            "C1", lines, stock, orderId
        ),
        OrderResult::Ok
    );

    ASSERT_EQ(
        book.fulfillOrder(orderId),
        FulfillmentResult::Fulfilled
    );

    std::ostringstream output;

    reports.showOrderSummary(book, output);

    EXPECT_NE(
        output.str().find("Pending orders: 0"),
        std::string::npos
    );

    EXPECT_NE(
        output.str().find("Fulfilled orders: 1"),
        std::string::npos
    );
}

TEST(ReportServiceTest, ExcludesFulfilledOrdersFromPending) {
    OrderBook book;
    OrderBook::StockMap stock;
    ReportService reports;

    stock.addStock("KB001", 10);

    std::vector<OrderLine> lines = {
        {"KB001", 2}
    };

    int firstId = 0;
    int secondId = 0;

    ASSERT_EQ(
        book.createOrder(
            "C1", lines, stock, firstId
        ),
        OrderResult::Ok
    );

    ASSERT_EQ(
        book.createOrder(
            "C2", lines, stock, secondId
        ),
        OrderResult::Ok
    );

    ASSERT_EQ(
        book.fulfillOrder(firstId),
        FulfillmentResult::Fulfilled
    );

    std::ostringstream output;

    reports.showPendingOrders(book, output);

    EXPECT_EQ(
        output.str().find("Customer: C1"),
        std::string::npos
    );

    EXPECT_NE(
        output.str().find("Customer: C2"),
        std::string::npos
    );
}

TEST(ReportServiceTest, DisplaysAvailableInventory) {
    ProductCatalog catalog;
    OrderBook::StockMap stock;
    ReportService reports;

    catalog.addProduct(
        Product("KB001", "Keyboard")
    );

    stock.addStock("KB001", 20);

    std::ostringstream output;

    reports.showInventory(
        catalog, stock, output
    );

    EXPECT_NE(
        output.str().find("Available: 20"),
        std::string::npos
    );
}

TEST(ReportServiceTest, IdentifiesLowStock) {
    ProductCatalog catalog;
    OrderBook::StockMap stock;
    ReportService reports;

    catalog.addProduct(
        Product(
            "KB001", "Keyboard",
            "", 49.99, "A12", 10
        )
    );

    stock.addStock("KB001", 5);

    std::ostringstream output;

    reports.showLowStock(
        catalog, stock, output
    );

    EXPECT_NE(
        output.str().find("KB001"),
        std::string::npos
    );
}

TEST(ReportServiceTest, IncludesThresholdBoundary) {
    ProductCatalog catalog;
    OrderBook::StockMap stock;
    ReportService reports;

    catalog.addProduct(
        Product(
            "KB001", "Keyboard",
            "", 49.99, "A12", 10
        )
    );

    stock.addStock("KB001", 10);

    std::ostringstream output;

    reports.showLowStock(
        catalog, stock, output
    );

    EXPECT_NE(
        output.str().find("KB001"),
        std::string::npos
    );
}

TEST(ReportServiceTest, ExcludesSufficientStock) {
    ProductCatalog catalog;
    OrderBook::StockMap stock;
    ReportService reports;

    catalog.addProduct(
        Product(
            "KB001", "Keyboard",
            "", 49.99, "A12", 10
        )
    );

    stock.addStock("KB001", 25);

    std::ostringstream output;

    reports.showLowStock(
        catalog, stock, output
    );

    EXPECT_NE(
        output.str().find("No low-stock products found."),
        std::string::npos
    );
}

TEST(ReportServiceTest, ExcludesInactiveProducts) {
    ProductCatalog catalog;
    OrderBook::StockMap stock;
    ReportService reports;

    catalog.addProduct(
        Product(
            "KB001", "Keyboard",
            "", 49.99, "A12", 10
        )
    );

    stock.addStock("KB001", 2);

    catalog.deactivateProduct("KB001");

    std::ostringstream output;

    reports.showLowStock(
        catalog, stock, output
    );

    EXPECT_EQ(
        output.str().find("KB001"),
        std::string::npos
    );
}