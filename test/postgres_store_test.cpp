// PostgresStore against a real PostgreSQL server.
//
// These tests need WAREHOUSE_TEST_DB_URL, for example (with `docker compose up -d`):
//   WAREHOUSE_TEST_DB_URL=postgresql://warehouse:warehouse@localhost:5432/warehouse
// Without it they are skipped. Each test works in its own temporary schema and drops it
// afterwards, so the app's own tables are never touched.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <string>

#include <libpq-fe.h>

#include "PostgresStore.h"

namespace {

void runAdmin(const std::string& url, const std::string& sql)
{
    PGconn* connection = PQconnectdb(url.c_str());
    if (PQstatus(connection) != CONNECTION_OK) {
        std::string message = PQerrorMessage(connection);
        PQfinish(connection);
        throw std::runtime_error(message);
    }
    PGresult* result = PQexec(connection, sql.c_str());
    const bool ok = PQresultStatus(result) == PGRES_COMMAND_OK;
    std::string message = PQresultErrorMessage(result);
    PQclear(result);
    PQfinish(connection);
    if (!ok) {
        throw std::runtime_error(message);
    }
}

// Adds "search_path=<schema>" to a connection URL or key=value connection string.
std::string withSchema(const std::string& url, const std::string& schema)
{
    const bool isUrl = url.rfind("postgresql://", 0) == 0 || url.rfind("postgres://", 0) == 0;
    if (isUrl) {
        const char separator = url.find('?') == std::string::npos ? '?' : '&';
        return url + separator + "options=-csearch_path%3D" + schema;
    }
    return url + " options='-csearch_path=" + schema + "'";
}

class PostgresStoreTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        const char* url = std::getenv("WAREHOUSE_TEST_DB_URL");
        if (url == nullptr || *url == '\0') {
            GTEST_SKIP() << "Set WAREHOUSE_TEST_DB_URL to run the PostgreSQL tests.";
        }
        adminUrl = url;

        std::random_device random;
        schema = "warehouse_test_" + std::to_string(random()) + "_" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        runAdmin(adminUrl, "CREATE SCHEMA " + schema);
        storeUrl = withSchema(adminUrl, schema);
    }

    void TearDown() override
    {
        if (!schema.empty()) {
            runAdmin(adminUrl, "DROP SCHEMA " + schema + " CASCADE");
        }
    }

    std::string adminUrl;
    std::string schema;
    std::string storeUrl;
};

} // namespace

TEST_F(PostgresStoreTest, NewDatabaseGetsSampleData)
{
    PostgresStore store(storeUrl);
    store.initialize();

    WarehouseState state = store.snapshot();
    EXPECT_TRUE(state.catalog.isActiveProduct("SKU-100"));
    EXPECT_TRUE(state.catalog.isActiveProduct("SKU-200"));
    EXPECT_EQ(state.stock.quantity("SKU-100"), 10);
    EXPECT_EQ(state.stock.quantity("SKU-200"), 5);
    EXPECT_EQ(state.book.size(), 0u);
}

TEST_F(PostgresStoreTest, InitializeAgainKeepsExistingData)
{
    PostgresStore store(storeUrl);
    store.initialize();
    store.transact([](WarehouseState& state) {
        state.stock.removeStock("SKU-100", 10);
        return true;
    });

    PostgresStore restarted(storeUrl);
    restarted.initialize();
    EXPECT_EQ(restarted.snapshot().stock.quantity("SKU-100"), 0);
    EXPECT_EQ(restarted.snapshot().catalog.getAllProducts().size(), 2u);
}

TEST_F(PostgresStoreTest, EverythingSurvivesAReconnect)
{
    {
        PostgresStore store(storeUrl);
        store.initialize();
        store.transact([](WarehouseState& state) {
            state.catalog.addProduct(
                Product("WID-1", "Widget", "Blue, 'quoted'; DROP TABLE x", 4.25, "A-01", 3));
            state.catalog.addProduct(Product("OLD-1", "Retired"));
            state.catalog.deactivateProduct("OLD-1");
            state.stock.setQuantity("WID-1", 0);

            int id = 0;
            EXPECT_EQ(state.book.createOrder("C1", {{"SKU-100", 3}, {"SKU-200", 1}}, state.stock,
                                             id),
                      OrderResult::Ok);
            EXPECT_EQ(state.book.createOrder("C2", {{"SKU-100", 1}}, state.stock, id),
                      OrderResult::Ok);
            state.book.fulfillOrder(1);
            state.book.shipOrder(1);
            state.book.cancelOrder(2, state.stock);
            return true;
        });
    }

    PostgresStore store(storeUrl);
    WarehouseState state = store.snapshot();

    const Product* widget = state.catalog.findProduct("WID-1");
    ASSERT_NE(widget, nullptr);
    EXPECT_EQ(widget->getDescription(), "Blue, 'quoted'; DROP TABLE x");
    EXPECT_DOUBLE_EQ(widget->getUnitPrice(), 4.25);
    EXPECT_EQ(widget->getLocation(), "A-01");
    EXPECT_EQ(widget->getReorderThreshold(), 3);
    EXPECT_TRUE(widget->isActive());
    EXPECT_FALSE(state.catalog.isActiveProduct("OLD-1"));
    ASSERT_EQ(state.catalog.getAllProducts().size(), 4u);
    EXPECT_EQ(state.catalog.getAllProducts()[2].getSku(), "WID-1");  // catalog order kept

    EXPECT_TRUE(state.stock.contains("WID-1"));
    EXPECT_EQ(state.stock.quantity("WID-1"), 0);
    EXPECT_EQ(state.stock.quantity("SKU-100"), 7);  // 3 reserved, 1 reserved then released
    EXPECT_EQ(state.stock.quantity("SKU-200"), 4);

    ASSERT_EQ(state.book.size(), 2u);
    const Order* first = state.book.findOrder(1);
    EXPECT_EQ(first->status(), OrderStatus::Shipped);
    EXPECT_EQ(first->customerId(), "C1");
    ASSERT_EQ(first->lines().size(), 2u);
    EXPECT_EQ(first->lines()[0].sku, "SKU-100");
    EXPECT_EQ(first->lines()[1].quantity, 1);
    EXPECT_EQ(state.book.findOrder(2)->status(), OrderStatus::Cancelled);

    // Ids carry on from the saved orders.
    store.transact([](WarehouseState& s) {
        int id = 0;
        EXPECT_EQ(s.book.createOrder("C3", {{"SKU-100", 1}}, s.stock, id), OrderResult::Ok);
        EXPECT_EQ(id, 3);
        return true;
    });
}

TEST_F(PostgresStoreTest, NothingIsSavedWhenWorkReturnsFalse)
{
    PostgresStore store(storeUrl);
    store.initialize();
    store.transact([](WarehouseState& state) {
        state.stock.addStock("SKU-100", 100);
        return false;
    });
    EXPECT_EQ(store.snapshot().stock.quantity("SKU-100"), 10);
}

TEST_F(PostgresStoreTest, NothingIsSavedWhenWorkThrows)
{
    PostgresStore store(storeUrl);
    store.initialize();
    EXPECT_THROW(store.transact([](WarehouseState& state) -> bool {
        state.stock.addStock("SKU-100", 100);
        throw std::runtime_error("boom");
    }),
                 std::runtime_error);

    EXPECT_EQ(store.snapshot().stock.quantity("SKU-100"), 10);
    // The connection is still usable afterwards.
    store.transact([](WarehouseState& state) { return state.stock.addStock("SKU-100", 1); });
    EXPECT_EQ(store.snapshot().stock.quantity("SKU-100"), 11);
}

TEST_F(PostgresStoreTest, TwoConnectionsSeeEachOthersChanges)
{
    PostgresStore console(storeUrl);
    PostgresStore web(storeUrl);
    console.initialize();
    web.initialize();

    console.transact([](WarehouseState& state) {
        int id = 0;
        return state.book.createOrder("C1", {{"SKU-200", 2}}, state.stock, id) == OrderResult::Ok;
    });
    web.transact([](WarehouseState& state) {
        EXPECT_EQ(state.book.size(), 1u);
        int id = 0;
        EXPECT_EQ(state.book.createOrder("C2", {{"SKU-200", 2}}, state.stock, id),
                  OrderResult::Ok);
        EXPECT_EQ(id, 2);
        return true;
    });

    WarehouseState state = console.snapshot();
    EXPECT_EQ(state.book.size(), 2u);
    EXPECT_EQ(state.stock.quantity("SKU-200"), 1);
}

TEST_F(PostgresStoreTest, WaitingForABusyDatabaseTimesOut)
{
    PostgresStore holder(storeUrl);
    PostgresStore waiter(storeUrl);
    holder.initialize();

    holder.transact([&](WarehouseState&) {
        try {
            waiter.transact([](WarehouseState&) { return false; }, 200);
            ADD_FAILURE() << "expected the lock wait to time out";
        } catch (const DatabaseError& error) {
            EXPECT_EQ(error.sqlState(), "55P03");
        }
        return false;
    });

    // Once the holder is done, the waiter works normally.
    EXPECT_NO_THROW(waiter.transact([](WarehouseState&) { return false; }, 200));
}

TEST(PostgresStoreConnect, BadAddressThrowsDatabaseError)
{
    EXPECT_THROW(PostgresStore("postgresql://nobody@127.0.0.1:1/none?connect_timeout=2"),
                 DatabaseError);
}
