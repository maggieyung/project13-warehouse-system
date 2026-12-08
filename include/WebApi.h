#ifndef WEBAPI_H
#define WEBAPI_H

#include <string>
#include <nlohmann/json.hpp>
#include "CommandRegistry.h"
#include "WarehouseState.h"

// One reply from the JSON API.
struct ApiResponse {
    int status = 200;
    nlohmann::json body;
    // True when the request may have changed the state, so it must be saved.
    bool changed = false;
};

// The web UI's JSON API, without any HTTP or database code, so it can be tested directly.
// The server (src/web_main.cpp) loads the state, calls handle(), and saves when `changed`.
//
// Every change runs through the project's console commands (CommandRegistry, src/commands/):
// orders and status changes through order/confirm/fulfill/ship/deliver/cancel, stock through
// stock/remove, products through `product add|edit|deactivate` with the form's values typed
// into its prompts, and reports through `report`. Rules and messages match ./warehouse.
//
//   GET  /api/state                         products, stock, orders, and summary counts
//   GET  /api/reports/<type>                orders|summary|pending|inventory|lowstock as text
//   POST /api/products                      {sku, name, description, unitPrice, location,
//                                            reorderThreshold}
//   PUT  /api/products                      same body; edits the product with that sku
//   POST /api/products/deactivate           {sku}
//   POST /api/stock                         {sku, quantity, mode: "add" | "remove"}
//   POST /api/orders                        {customerId, lines: [{sku, quantity}, ...]}
//   POST /api/orders/<id>/<action>          action: confirm|fulfill|ship|deliver|cancel
//   POST /api/command                       {line}: any console command, as typed
//
// Every reply is a JSON object with "ok" and "message"; changing requests also return the
// new "state" so the page can redraw without a second request.
class WebApi {
public:
    WebApi();

    // True for requests that only read, which need no lock and no save.
    static bool isReadOnly(const std::string& method);

    ApiResponse handle(WarehouseState& state, const std::string& method,
                       const std::string& path, const std::string& body) const;

    // The whole state as the page needs it.
    static nlohmann::json stateJson(const WarehouseState& state);

private:
    // Runs one console command line against `state` with the project's CommandRegistry and
    // returns what it printed and replied. `answers` feed interactive prompts (product add/edit).
    std::string run(WarehouseState& state, const std::string& line,
                    const std::string& answers = "") const;

    ApiResponse createProduct(WarehouseState& state, const nlohmann::json& body) const;
    ApiResponse editProduct(WarehouseState& state, const nlohmann::json& body) const;
    ApiResponse deactivateProduct(WarehouseState& state, const nlohmann::json& body) const;
    ApiResponse changeStock(WarehouseState& state, const nlohmann::json& body) const;
    ApiResponse createOrder(WarehouseState& state, const nlohmann::json& body) const;
    ApiResponse changeOrder(WarehouseState& state, const std::string& id,
                            const std::string& action) const;
    ApiResponse runCommand(WarehouseState& state, const nlohmann::json& body) const;
    ApiResponse report(WarehouseState& state, const std::string& type) const;

    CommandRegistry commands_;
};

#endif
