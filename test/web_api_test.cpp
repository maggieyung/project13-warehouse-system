// The web UI's JSON API (WebApi), run directly against an in-memory WarehouseState.

#include <gtest/gtest.h>

#include "Commands.h"
#include "WebApi.h"

using nlohmann::json;

namespace {

class WebApiTest : public ::testing::Test {
protected:
    void SetUp() override { addSampleData(state); }

    ApiResponse get(const std::string& path) { return api.handle(state, "GET", path, ""); }

    ApiResponse post(const std::string& path, const json& body)
    {
        return api.handle(state, "POST", path, body.dump());
    }

    ApiResponse put(const std::string& path, const json& body)
    {
        return api.handle(state, "PUT", path, body.dump());
    }

    ApiResponse order(const std::string& customer, const json& lines)
    {
        return post("/api/orders", {{"customerId", customer}, {"lines", lines}});
    }

    std::string message(const ApiResponse& response)
    {
        return response.body["message"].get<std::string>();
    }

    WebApi api;
    WarehouseState state;
};

json widget()
{
    return {{"sku", "WID-1"},          {"name", "Widget"},       {"description", "Blue"},
            {"unitPrice", 4.5},        {"location", "A-01"},     {"reorderThreshold", 3}};
}

} // namespace

TEST_F(WebApiTest, StateListsProductsStockAndSummary)
{
    ApiResponse response = get("/api/state");
    ASSERT_EQ(response.status, 200);
    EXPECT_FALSE(response.changed);

    const json& s = response.body["state"];
    ASSERT_EQ(s["products"].size(), 2u);
    EXPECT_EQ(s["products"][0]["sku"], "SKU-100");
    EXPECT_EQ(s["products"][0]["available"], 10);
    EXPECT_EQ(s["products"][0]["active"], true);
    EXPECT_EQ(s["summary"]["orders"], 0);
    EXPECT_EQ(s["summary"]["unitsAvailable"], 15);
}

TEST_F(WebApiTest, CreateOrderReservesStockWithConsoleMessage)
{
    ApiResponse response = order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 3}}}));

    EXPECT_EQ(response.status, 201);
    EXPECT_TRUE(response.body["ok"].get<bool>());
    EXPECT_TRUE(response.changed);
    EXPECT_EQ(message(response), "Order 1 created for C1. Reserved: SKU-100 x3");
    EXPECT_EQ(response.body["orderId"], 1);
    EXPECT_EQ(state.stock.quantity("SKU-100"), 7);
    EXPECT_EQ(response.body["state"]["orders"][0]["actions"], json({"fulfill", "cancel"}));
}

TEST_F(WebApiTest, ShortOrderIsBackorderedAndReservesNothing)
{
    ApiResponse response = order("C2", json::array({{{"sku", "SKU-200"}, {"quantity", 99}}}));

    EXPECT_EQ(response.status, 201);
    EXPECT_TRUE(response.body["ok"].get<bool>());
    EXPECT_TRUE(response.changed);
    EXPECT_EQ(response.body["orderStatus"], "backordered");
    EXPECT_EQ(message(response), "Order 1 created for C2 as backordered: SKU-200 short by 94 "
                                 "(need 99, available 5). No stock was reserved. Run confirm 1 "
                                 "once the stock is in.");
    EXPECT_EQ(state.stock.quantity("SKU-200"), 5);
    EXPECT_EQ(response.body["state"]["summary"]["byStatus"]["backordered"], 1);
    EXPECT_EQ(response.body["state"]["orders"][0]["actions"], json({"confirm", "cancel"}));
}

TEST_F(WebApiTest, BackorderIsConfirmedOnceStockArrives)
{
    order("C2", json::array({{{"sku", "SKU-200"}, {"quantity", 8}}}));

    ApiResponse early = post("/api/orders/1/confirm", json::object());
    EXPECT_EQ(early.status, 409);
    EXPECT_FALSE(early.changed);
    EXPECT_EQ(message(early), "Order 1 is still backordered: SKU-200 short by 3 (need 8, "
                              "available 5). No stock was reserved.");

    ApiResponse received =
        post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 3}, {"mode", "add"}});
    EXPECT_EQ(message(received),
              "Stock added successfully.\nAvailable quantity: 8\nOn hand: 8, reserved: 0\n"
              "Backordered orders that can now be filled (oldest first): #1. Run confirm "
              "<orderId> to reserve their stock.");
    EXPECT_EQ(received.body["state"]["summary"]["fillableBackorders"], json({1}));

    ApiResponse confirmed = post("/api/orders/1/confirm", json::object());
    EXPECT_EQ(confirmed.status, 200);
    EXPECT_EQ(message(confirmed), "Order 1 confirmed and pending. Reserved: SKU-200 x8");
    EXPECT_EQ(state.stock.reserved("SKU-200"), 8);
    EXPECT_EQ(state.stock.quantity("SKU-200"), 0);
    EXPECT_EQ(confirmed.body["state"]["inventory"][1],
              json({{"sku", "SKU-200"}, {"onHand", 8}, {"reserved", 8}, {"available", 0},
                    {"inCatalog", true}}));
}

TEST_F(WebApiTest, OrderForMissingOrInactiveProductIsRejected)
{
    EXPECT_EQ(message(order("C1", json::array({{{"sku", "NOPE"}, {"quantity", 1}}}))),
              "Error: Product NOPE does not exist.");

    state.catalog.deactivateProduct("SKU-200");
    EXPECT_EQ(message(order("C1", json::array({{{"sku", "SKU-200"}, {"quantity", 1}}}))),
              "Error: Product SKU-200 is inactive.");
}

TEST_F(WebApiTest, OrderInputMustBeWellFormed)
{
    EXPECT_EQ(order("C 1", json::array({{{"sku", "SKU-100"}, {"quantity", 1}}})).status, 400);
    EXPECT_EQ(order("C1", json::array()).status, 400);
    EXPECT_EQ(order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 0}}})).status, 400);
    EXPECT_EQ(order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 1.5}}})).status, 400);
    EXPECT_EQ(order("C1", json::array({{{"sku", "SKU 100"}, {"quantity", 1}}})).status, 400);
    EXPECT_EQ(order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", "two"}}})).status, 400);
    EXPECT_EQ(state.book.size(), 0u);
}

TEST_F(WebApiTest, DuplicateLinesAreCombinedBeforeTheStockCheck)
{
    ApiResponse response = order("C4", json::array({{{"sku", "SKU-100"}, {"quantity", 6}},
                                                    {{"sku", "SKU-100"}, {"quantity", 6}}}));
    EXPECT_EQ(response.status, 201);
    EXPECT_EQ(response.body["orderStatus"], "backordered");  // 12 needed, 10 available
    EXPECT_EQ(state.stock.quantity("SKU-100"), 10);
}

TEST_F(WebApiTest, OrderMovesThroughEveryStatus)
{
    order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 2}}}));

    EXPECT_EQ(message(post("/api/orders/1/fulfill", json::object())), "Order 1 marked fulfilled.");
    EXPECT_EQ(message(post("/api/orders/1/ship", json::object())), "Order 1 marked shipped.");
    ApiResponse delivered = post("/api/orders/1/deliver", json::object());
    EXPECT_EQ(message(delivered), "Order 1 marked delivered.");
    EXPECT_EQ(delivered.body["state"]["orders"][0]["status"], "delivered");
    EXPECT_TRUE(delivered.body["state"]["orders"][0]["actions"].empty());
}

TEST_F(WebApiTest, StatusStepsCannotBeSkipped)
{
    order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 2}}}));

    ApiResponse response = post("/api/orders/1/ship", json::object());
    EXPECT_EQ(response.status, 409);
    EXPECT_FALSE(response.changed);
    EXPECT_EQ(message(response), "Order 1 cannot be shipped: it is pending.");
}

TEST_F(WebApiTest, CancelGivesStockBack)
{
    order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 4}}}));
    ASSERT_EQ(state.stock.quantity("SKU-100"), 6);

    ApiResponse response = post("/api/orders/1/cancel", json::object());
    EXPECT_EQ(response.status, 200);
    EXPECT_EQ(message(response), "Order 1 cancelled. Released: SKU-100 x4");
    EXPECT_EQ(state.stock.quantity("SKU-100"), 10);
}

TEST_F(WebApiTest, UnknownOrderAndActionAreNotFound)
{
    EXPECT_EQ(post("/api/orders/42/fulfill", json::object()).status, 404);
    EXPECT_EQ(message(post("/api/orders/42/fulfill", json::object())), "Order 42 was not found.");

    order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 1}}}));
    EXPECT_EQ(post("/api/orders/1/teleport", json::object()).status, 404);
    EXPECT_EQ(post("/api/orders/abc/fulfill", json::object()).status, 400);
}

TEST_F(WebApiTest, StockAddAndRemove)
{
    ApiResponse added = post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 5}, {"mode", "add"}});
    EXPECT_EQ(added.status, 200);
    EXPECT_EQ(message(added), "Stock added successfully.\nAvailable quantity: 10\nOn hand: 10, reserved: 0");

    ApiResponse removed =
        post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 3}, {"mode", "remove"}});
    EXPECT_EQ(message(removed), "Stock removed successfully.\nAvailable quantity: 7\nOn hand: 7, reserved: 0");
    EXPECT_EQ(state.stock.quantity("SKU-200"), 7);
}

TEST_F(WebApiTest, StockRulesMatchTheConsole)
{
    ApiResponse tooMuch =
        post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 50}, {"mode", "remove"}});
    EXPECT_EQ(tooMuch.status, 400);
    EXPECT_FALSE(tooMuch.changed);
    EXPECT_EQ(message(tooMuch), "Error: Unable to remove stock. Check available quantity.");

    EXPECT_EQ(message(post("/api/stock", {{"sku", "NOPE"}, {"quantity", 1}, {"mode", "add"}})),
              "Error: Product does not exist or is inactive.");
    EXPECT_EQ(post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 0}, {"mode", "add"}}).status,
              400);
    EXPECT_EQ(post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 1}, {"mode", "set"}}).status,
              400);
    EXPECT_EQ(state.stock.quantity("SKU-200"), 5);
}

TEST_F(WebApiTest, CreateProductThenStockAndOrderIt)
{
    ApiResponse created = post("/api/products", widget());
    ASSERT_EQ(created.status, 201);
    EXPECT_EQ(message(created), "Product created successfully.");

    const Product* product = state.catalog.findProduct("WID-1");
    ASSERT_NE(product, nullptr);
    EXPECT_EQ(product->getLocation(), "A-01");
    EXPECT_DOUBLE_EQ(product->getUnitPrice(), 4.5);

    // A new product has no stock yet, so an order for it is backordered (not rejected).
    ApiResponse early = order("C1", json::array({{{"sku", "WID-1"}, {"quantity", 1}}}));
    EXPECT_EQ(early.status, 201);
    EXPECT_EQ(message(early), "Order 1 created for C1 as backordered: WID-1 short by 1 (need 1, "
                              "available 0). No stock was reserved. Run confirm 1 once the "
                              "stock is in.");

    post("/api/stock", {{"sku", "WID-1"}, {"quantity", 2}, {"mode", "add"}});
    EXPECT_EQ(post("/api/orders/1/confirm", json::object()).status, 200);
    EXPECT_EQ(order("C2", json::array({{{"sku", "WID-1"}, {"quantity", 1}}})).status, 201);
    EXPECT_EQ(state.stock.reserved("WID-1"), 2);
}

TEST_F(WebApiTest, CreateProductRejectsBadInput)
{
    json duplicate = widget();
    duplicate["sku"] = "SKU-100";
    EXPECT_EQ(post("/api/products", duplicate).status, 409);
    EXPECT_EQ(message(post("/api/products", duplicate)), "Error: SKU already exists.");

    json spaced = widget();
    spaced["sku"] = "WID 1";
    EXPECT_EQ(message(post("/api/products", spaced)), "Error: Invalid SKU.");

    json colon = widget();
    colon["sku"] = "WID:1";
    EXPECT_EQ(message(post("/api/products", colon)), "Error: Invalid SKU.");

    json noName = widget();
    noName["name"] = "   ";
    EXPECT_EQ(message(post("/api/products", noName)), "Error: Invalid product information.");

    json negative = widget();
    negative["unitPrice"] = -1;
    EXPECT_EQ(message(post("/api/products", negative)), "Error: Invalid price.");

    json fraction = widget();
    fraction["reorderThreshold"] = 2.5;
    EXPECT_EQ(message(post("/api/products", fraction)), "Error: Invalid threshold.");

    EXPECT_EQ(state.catalog.getAllProducts().size(), 2u);
}

TEST_F(WebApiTest, EditAndDeactivateProduct)
{
    json edit = widget();
    edit["sku"] = "SKU-100";
    edit["name"] = "Renamed";
    ApiResponse edited = put("/api/products", edit);
    EXPECT_EQ(edited.status, 200);
    EXPECT_EQ(state.catalog.findProduct("SKU-100")->getName(), "Renamed");

    json missing = widget();
    missing["sku"] = "NOPE";
    EXPECT_EQ(put("/api/products", missing).status, 404);

    ApiResponse deactivated = post("/api/products/deactivate", {{"sku", "SKU-100"}});
    EXPECT_EQ(message(deactivated), "Product deactivated successfully.");
    EXPECT_FALSE(state.catalog.isActiveProduct("SKU-100"));
    EXPECT_EQ(post("/api/products/deactivate", {{"sku", "NOPE"}}).status, 404);
}

TEST_F(WebApiTest, LowStockFlagFollowsTheThreshold)
{
    json edit = widget();
    edit["sku"] = "SKU-200";
    edit["reorderThreshold"] = 5;  // stock is 5: at the threshold counts as low
    ApiResponse response = put("/api/products", edit);

    const json& products = response.body["state"]["products"];
    EXPECT_EQ(products[1]["lowStock"], true);
    EXPECT_EQ(products[0]["lowStock"], false);
    EXPECT_EQ(response.body["state"]["summary"]["lowStock"], 1);
}

TEST_F(WebApiTest, ReportsReturnTheConsoleText)
{
    order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 3}}}));

    ApiResponse summary = get("/api/reports/summary");
    EXPECT_EQ(summary.status, 200);
    EXPECT_EQ(summary.body["text"],
              "Order Summary\nTotal orders: 1\nPending orders: 1\nFulfilled orders: 0\n"
              "Backordered orders: 0\nOther orders: 0");
    // An unknown type gets the report command's own list of reports.
    EXPECT_EQ(get("/api/reports/nope").body["text"].get<std::string>().rfind("Available reports:", 0), 0u);
}

// "/api/orders/1%20/cancel" arrives as the id "1 ". It must not reach the command, which
// would split off the space and cancel order 1.
TEST_F(WebApiTest, MalformedOrderIdsChangeNothing)
{
    order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 3}}}));
    for (const std::string id : {"1 ", " 1", "1 2", "1x", "0", "-1"}) {
        ApiResponse response = post("/api/orders/" + id + "/cancel", json::object());
        EXPECT_EQ(response.status, 400) << "'" << id << "'";
        EXPECT_FALSE(response.changed) << "'" << id << "'";
    }
    EXPECT_EQ(state.book.findOrder(1)->status(), OrderStatus::Pending);
    EXPECT_EQ(state.stock.reserved("SKU-100"), 3);
}

// A NUL character in JSON text would be cut off by the database, so "SKU-100\0x" could
// overwrite SKU-100. It is refused before any command runs.
TEST_F(WebApiTest, TextWithANulCharacterIsRefused)
{
    json product = {{"sku", std::string("SKU-100\0alias", 13)}, {"name", "Fake"},
                    {"unitPrice", 1}, {"reorderThreshold", 0}};
    ApiResponse response = post("/api/products", product);
    EXPECT_EQ(response.status, 400);
    EXPECT_FALSE(response.changed);
    EXPECT_EQ(message(response), "Error: 'sku' must not contain a NUL character.");
    EXPECT_EQ(state.catalog.getAllProducts().size(), 2u);

    EXPECT_EQ(post("/api/command", {{"line", std::string("stock SKU-100\0 1", 17)}}).status,
              400);
}

TEST_F(WebApiTest, ConsoleRunsCommandsButNotInteractiveOnes)
{
    ApiResponse status = post("/api/command", {{"line", "order C9 SKU-200:2"}});
    EXPECT_EQ(message(status), "Order 1 created for C9. Reserved: SKU-200 x2");
    EXPECT_TRUE(status.changed);

    ApiResponse listed = post("/api/command", {{"line", "product find SKU-200"}});
    EXPECT_NE(message(listed).find("Name: Sample Product 2"), std::string::npos);

    ApiResponse add = post("/api/command", {{"line", "product add"}});
    EXPECT_FALSE(add.body["ok"].get<bool>());
    EXPECT_NE(message(add).find("Products page"), std::string::npos);
    EXPECT_EQ(state.catalog.getAllProducts().size(), 2u);
}

TEST_F(WebApiTest, RejectsBadRequests)
{
    EXPECT_EQ(api.handle(state, "POST", "/api/orders", "{not json").status, 400);
    EXPECT_EQ(api.handle(state, "POST", "/api/orders", "[1,2]").status, 400);
    EXPECT_EQ(api.handle(state, "DELETE", "/api/orders", "").status, 405);
    EXPECT_EQ(get("/api/nothing").status, 404);
    EXPECT_EQ(get("/elsewhere").status, 404);
}

TEST_F(WebApiTest, ProductFormRunsTheProductCommand)
{
    // The reply is what `product add` prints, without its "Enter ...:" prompts.
    ApiResponse created = post("/api/products", widget());
    EXPECT_EQ(message(created), "Product created successfully.");

    // A line break would shift every later answer to the wrong prompt, so it is refused.
    json broken = widget();
    broken["sku"] = "WID-2";
    broken["description"] = "line one\nline two";
    ApiResponse refused = post("/api/products", broken);
    EXPECT_EQ(refused.status, 400);
    EXPECT_EQ(state.catalog.findProduct("WID-2"), nullptr);

    json edit = widget();
    edit["location"] = "B-07\r";
    EXPECT_EQ(put("/api/products", edit).status, 400);
    EXPECT_EQ(state.catalog.findProduct("WID-1")->getLocation(), "A-01");
}

TEST_F(WebApiTest, StateIncludesTheCommandList)
{
    const std::string usage = get("/api/state").body["usage"].get<std::string>();
    EXPECT_NE(usage.find("order <customerId>"), std::string::npos);
    EXPECT_NE(usage.find("report orders|summary|pending|inventory|lowstock"), std::string::npos);
}

TEST_F(WebApiTest, ChangesMatchTheConsoleAppLineForLine)
{
    // The same steps through the API and through the console's CommandRegistry end the same.
    WarehouseState console;
    addSampleData(console);
    CommandRegistry registry;
    registerAllCommands(registry);
    AppContext ctx{console.book, console.stock, &console.catalog};
    std::vector<std::string> replies;
    for (const char* line : {"order C1 SKU-100:3 SKU-200:1", "fulfill 1", "ship 1",
                             "order C2 SKU-100:2", "cancel 2", "stock SKU-200 7", "remove SKU-100 1"}) {
        replies.push_back(registry.run(ctx, line));
    }

    std::vector<std::string> viaApi;
    viaApi.push_back(message(order("C1", json::array({{{"sku", "SKU-100"}, {"quantity", 3}},
                                                       {{"sku", "SKU-200"}, {"quantity", 1}}}))));
    viaApi.push_back(message(post("/api/orders/1/fulfill", json::object())));
    viaApi.push_back(message(post("/api/orders/1/ship", json::object())));
    viaApi.push_back(message(order("C2", json::array({{{"sku", "SKU-100"}, {"quantity", 2}}}))));
    viaApi.push_back(message(post("/api/orders/2/cancel", json::object())));
    viaApi.push_back(message(post("/api/stock", {{"sku", "SKU-200"}, {"quantity", 7}, {"mode", "add"}})));
    viaApi.push_back(message(post("/api/stock", {{"sku", "SKU-100"}, {"quantity", 1}, {"mode", "remove"}})));

    EXPECT_EQ(viaApi, replies);
    EXPECT_EQ(WebApi::stateJson(state), WebApi::stateJson(console));
}

TEST_F(WebApiTest, BlankCommandWordsAreRefusedBeforeTheyShiftArguments)
{
    // "order  :1" would read ":1" as the customer; ask for the customer instead.
    ApiResponse blank = order("", json::array({{{"sku", ""}, {"quantity", 1}}}));
    EXPECT_EQ(blank.status, 400);
    EXPECT_EQ(message(blank), "Error: 'customerId' is required.");

    // Inside <SKU>:<qty> a blank part stays put, so the order command reports it itself.
    EXPECT_EQ(message(order("C1", json::array({{{"sku", ""}, {"quantity", 1}}}))),
              "Error: ':1' is missing a SKU");
    EXPECT_EQ(message(post("/api/stock", {{"sku", "SKU-100"}, {"quantity", ""}, {"mode", "add"}})),
              "Error: 'quantity' is required.");
    EXPECT_EQ(state.book.size(), 0u);
}
