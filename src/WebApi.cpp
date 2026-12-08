#include "WebApi.h"

#include <sstream>
#include <vector>
#include "Commands.h"

using nlohmann::json;

// Every change below is made by running one of the project's console commands through
// CommandRegistry. This file only turns a JSON request into a command line (plus the answers
// for commands that ask questions) and turns the command's reply into a JSON response.
// Whether a request worked, and the message shown, come from the command itself.

namespace {

ApiResponse reply(int status, bool ok, const std::string& message)
{
    ApiResponse response;
    response.status = status;
    response.body = {{"ok", ok}, {"message", message}};
    return response;
}

ApiResponse badRequest(const std::string& message)
{
    return reply(400, false, message);
}

// The HTTP status for a command reply, from the command's own wording.
int statusFor(bool ok, const std::string& message, int okStatus = 200)
{
    if (ok) {
        return okStatus;
    }
    if (message.find("not found") != std::string::npos) {
        return 404;
    }
    if (message.rfind("Error", 0) == 0) {
        return 400;
    }
    return 409;  // the command understood the request but its rules refused it
}

bool hasWhitespace(const std::string& text)
{
    return text.find_first_of(" \t\r\n\v\f") != std::string::npos;
}

bool hasLineBreak(const std::string& text)
{
    return text.find_first_of("\r\n") != std::string::npos;
}

// Reads a field as the text a person would type: a string as is, a number as written in the
// JSON (3, 4.5), missing or null as `fallback`. Anything else (true, [], {}) is an error.
bool readText(const json& body, const char* field, std::string& value, std::string& error,
              const std::string& fallback = "")
{
    auto it = body.find(field);
    if (it == body.end() || it->is_null()) {
        value = fallback;
        return true;
    }
    if (it->is_string()) {
        value = it->get<std::string>();
        // JSON allows "\u0000"; nothing a person types contains it, and the database would
        // cut the text short at that point.
        if (value.find('\0') != std::string::npos) {
            error = std::string("Error: '") + field + "' must not contain a NUL character.";
            return false;
        }
        return true;
    }
    if (it->is_number()) {
        value = it->dump();
        return true;
    }
    error = std::string("Error: '") + field + "' must be text or a number.";
    return false;
}

// A value placed in a command line as one word. Command lines are split on whitespace (as in
// the console), so a value with spaces would turn into several arguments, and a blank one
// would vanish and shift the next argument into its place. `allowBlank` is for parts of a
// larger word, such as the SKU in <SKU>:<qty>, where the command reports a blank itself.
bool readWord(const json& body, const char* field, std::string& value, std::string& error,
              bool allowBlank = false)
{
    if (!readText(body, field, value, error)) {
        return false;
    }
    if (value.empty() && !allowBlank) {
        error = std::string("Error: '") + field + "' is required.";
        return false;
    }
    if (hasWhitespace(value)) {
        error = std::string("Error: '") + field + "' must be one word with no spaces.";
        return false;
    }
    return true;
}

// Removes the questions `product add|edit` print before each answer ("Enter SKU: " ...),
// leaving only its result, such as "Product created successfully.".
std::string withoutPrompts(std::string text)
{
    static const char* const kPrompts[] = {"Enter SKU: ",        "Enter product name: ",
                                           "Enter description: ", "Enter unit price: ",
                                           "Enter location: ",    "Enter reorder threshold: "};
    for (const char* prompt : kPrompts) {
        const std::string needle = prompt;
        for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle)) {
            text.erase(at, needle.size());
        }
    }
    return text;
}

// The answers `product add` / `product edit` read, one line each, in the order they ask
// (src/ProductCommand.cpp). `product add` asks for the SKU first.
bool productAnswers(const json& body, bool withSku, std::string& answers, std::string& error)
{
    std::string sku, name, description, price, location, threshold;
    if (!readText(body, "sku", sku, error) || !readText(body, "name", name, error) ||
        !readText(body, "description", description, error) ||
        !readText(body, "unitPrice", price, error, "0") ||
        !readText(body, "location", location, error) ||
        !readText(body, "reorderThreshold", threshold, error, "0")) {
        return false;
    }
    for (const std::string* answer : {&sku, &name, &description, &price, &location, &threshold}) {
        if (hasLineBreak(*answer)) {
            // It would end this answer early and shift the rest to the wrong questions.
            error = "Error: product details must not contain line breaks.";
            return false;
        }
    }
    answers = (withSku ? sku + "\n" : std::string()) + name + "\n" + description + "\n" + price +
              "\n" + location + "\n" + threshold + "\n";
    return true;
}

// Splits "/api/orders/12/ship" into {"api", "orders", "12", "ship"}.
std::vector<std::string> splitPath(const std::string& path)
{
    std::vector<std::string> parts;
    std::string part;
    std::istringstream stream(path);
    while (std::getline(stream, part, '/')) {
        if (!part.empty()) {
            parts.push_back(part);
        }
    }
    return parts;
}

json productJson(const Product& product, const Inventory& stock)
{
    const int available = stock.quantity(product.getSku());
    return {{"sku", product.getSku()},
            {"onHand", stock.onHand(product.getSku())},
            {"reserved", stock.reserved(product.getSku())},
            {"name", product.getName()},
            {"description", product.getDescription()},
            {"unitPrice", product.getUnitPrice()},
            {"location", product.getLocation()},
            {"reorderThreshold", product.getReorderThreshold()},
            {"active", product.isActive()},
            {"available", available},
            {"stocked", stock.contains(product.getSku())},
            {"lowStock", product.isActive() && available <= product.getReorderThreshold()}};
}

json orderJson(const Order& order)
{
    json lines = json::array();
    for (const OrderLine& line : order.lines()) {
        lines.push_back({{"sku", line.sku}, {"quantity", line.quantity}});
    }

    // Which status commands the order's current status allows (Order.h's transition table).
    struct Action {
        const char* name;
        OrderStatus target;
    };
    static const Action kActions[] = {{"confirm", OrderStatus::Pending},
                                      {"fulfill", OrderStatus::Fulfilled},
                                      {"ship", OrderStatus::Shipped},
                                      {"deliver", OrderStatus::Delivered},
                                      {"cancel", OrderStatus::Cancelled}};
    json actions = json::array();
    for (const Action& action : kActions) {
        if (canTransition(order.status(), action.target)) {
            actions.push_back(action.name);
        }
    }

    return {{"id", order.id()},
            {"customerId", order.customerId()},
            {"status", toString(order.status())},
            {"lines", lines},
            {"actions", actions}};
}

} // namespace

WebApi::WebApi()
{
    registerAllCommands(commands_);
}

bool WebApi::isReadOnly(const std::string& method)
{
    return method == "GET" || method == "HEAD";
}

json WebApi::stateJson(const WarehouseState& state)
{
    json products = json::array();
    int lowStock = 0;
    long long unitsAvailable = 0;
    for (const Product& product : state.catalog.getAllProducts()) {
        json item = productJson(product, state.stock);
        if (item["lowStock"].get<bool>()) {
            ++lowStock;
        }
        products.push_back(item);
    }

    json inventory = json::array();
    long long unitsOnHand = 0;
    long long unitsReserved = 0;
    for (const StockLevel& level : state.stock.levels()) {
        inventory.push_back({{"sku", level.sku},
                             {"onHand", level.onHand},
                             {"reserved", level.reserved},
                             {"available", level.available()},
                             {"inCatalog", state.catalog.findProduct(level.sku) != nullptr}});
        unitsAvailable += level.available();
        unitsOnHand += level.onHand;
        unitsReserved += level.reserved;
    }

    json orders = json::array();
    json counts = {{"backordered", 0}, {"pending", 0},   {"fulfilled", 0},
                   {"shipped", 0},     {"delivered", 0}, {"cancelled", 0}};
    for (const Order* order : state.book.allOrders()) {
        orders.push_back(orderJson(*order));
        const std::string status = toString(order->status());
        counts[status] = counts[status].get<int>() + 1;
    }

    return {{"products", products},
            {"inventory", inventory},
            {"orders", orders},
            {"summary",
             {{"orders", state.book.size()},
              {"byStatus", counts},
              {"products", state.catalog.getAllProducts().size()},
              {"lowStock", lowStock},
              {"unitsAvailable", unitsAvailable},
              {"unitsOnHand", unitsOnHand},
              {"unitsReserved", unitsReserved},
              {"fillableBackorders", state.book.fillableBackorders(state.stock)}}}};
}

std::string WebApi::run(WarehouseState& state, const std::string& line,
                        const std::string& answers) const
{
    // `answers` are what a person would type at the command's prompts, one per line.
    std::istringstream input(answers);
    std::ostringstream printed;
    AppContext ctx{state.book, state.stock, &state.catalog, input, printed};
    std::string reply = commands_.run(ctx, line);

    std::string text = withoutPrompts(printed.str());
    if (!reply.empty()) {
        text += reply;
    }
    while (!text.empty() && text.back() == '\n') {
        text.pop_back();
    }
    return text;
}

ApiResponse WebApi::handle(WarehouseState& state, const std::string& method,
                           const std::string& path, const std::string& body) const
{
    const std::vector<std::string> parts = splitPath(path);
    if (parts.size() < 2 || parts[0] != "api") {
        return reply(404, false, "Not found.");
    }
    const std::string& resource = parts[1];

    if (method == "GET") {
        if (resource == "state" && parts.size() == 2) {
            ApiResponse response = reply(200, true, "");
            response.body["state"] = stateJson(state);
            response.body["usage"] = commands_.usage();
            return response;
        }
        if (resource == "reports" && parts.size() == 3) {
            return report(state, parts[2]);
        }
        return reply(404, false, "Not found.");
    }

    if (method != "POST" && method != "PUT") {
        return reply(405, false, "Method not allowed.");
    }

    json payload = json::parse(body.empty() ? "{}" : body, nullptr, false);
    if (payload.is_discarded() || !payload.is_object()) {
        return badRequest("Error: the request body must be a JSON object.");
    }

    ApiResponse response;
    if (resource == "products" && parts.size() == 2 && method == "POST") {
        response = createProduct(state, payload);
    } else if (resource == "products" && parts.size() == 2 && method == "PUT") {
        response = editProduct(state, payload);
    } else if (resource == "products" && parts.size() == 3 && parts[2] == "deactivate" &&
               method == "POST") {
        response = deactivateProduct(state, payload);
    } else if (resource == "stock" && parts.size() == 2 && method == "POST") {
        response = changeStock(state, payload);
    } else if (resource == "orders" && parts.size() == 2 && method == "POST") {
        response = createOrder(state, payload);
    } else if (resource == "orders" && parts.size() == 4 && method == "POST") {
        response = changeOrder(state, parts[2], parts[3]);
    } else if (resource == "command" && parts.size() == 2 && method == "POST") {
        response = runCommand(state, payload);
    } else {
        return reply(404, false, "Not found.");
    }

    if (response.changed) {
        response.body["state"] = stateJson(state);
    }
    return response;
}

// product add, answering its questions with the form's values.
ApiResponse WebApi::createProduct(WarehouseState& state, const json& body) const
{
    std::string answers, error;
    if (!productAnswers(body, true, answers, error)) {
        return badRequest(error);
    }
    const std::string message = run(state, "product add", answers);
    const bool ok = message.find("successfully") != std::string::npos;

    ApiResponse response =
        reply(message.find("already exists") != std::string::npos ? 409 : statusFor(ok, message, 201),
              ok, message);
    response.changed = ok;
    return response;
}

// product edit <SKU>, answering its questions with the form's values.
ApiResponse WebApi::editProduct(WarehouseState& state, const json& body) const
{
    std::string sku, answers, error;
    if (!readWord(body, "sku", sku, error) || !productAnswers(body, false, answers, error)) {
        return badRequest(error);
    }
    const std::string message = run(state, "product edit " + sku, answers);
    const bool ok = message.find("successfully") != std::string::npos;

    ApiResponse response = reply(statusFor(ok, message), ok, message);
    response.changed = ok;
    return response;
}

// product deactivate <SKU>
ApiResponse WebApi::deactivateProduct(WarehouseState& state, const json& body) const
{
    std::string sku, error;
    if (!readWord(body, "sku", sku, error)) {
        return badRequest(error);
    }
    const std::string message = run(state, "product deactivate " + sku);
    const bool ok = message.find("successfully") != std::string::npos;

    ApiResponse response = reply(statusFor(ok, message), ok, message);
    response.changed = ok;
    return response;
}

// stock <SKU> <quantity>  or  remove <SKU> <quantity>
ApiResponse WebApi::changeStock(WarehouseState& state, const json& body) const
{
    std::string sku, quantity, mode, error;
    if (!readWord(body, "sku", sku, error) || !readWord(body, "quantity", quantity, error) ||
        !readWord(body, "mode", mode, error)) {
        return badRequest(error);
    }
    if (mode != "add" && mode != "remove") {
        return badRequest("Error: 'mode' must be \"add\" (stock) or \"remove\" (remove).");
    }

    const std::string message =
        run(state, (mode == "add" ? "stock " : "remove ") + sku + " " + quantity);
    const bool ok = message.find("successfully") != std::string::npos;

    ApiResponse response = reply(statusFor(ok, message), ok, message);
    response.changed = ok;
    return response;
}

// order <customerId> <SKU>:<qty> [<SKU>:<qty> ...]
ApiResponse WebApi::createOrder(WarehouseState& state, const json& body) const
{
    std::string customerId, error;
    if (!readWord(body, "customerId", customerId, error)) {
        return badRequest(error);
    }

    std::string command = "order " + customerId;
    auto lines = body.find("lines");
    if (lines != body.end() && !lines->is_array()) {
        return badRequest("Error: 'lines' must be a list of {sku, quantity}.");
    }
    if (lines != body.end()) {
        for (const json& line : *lines) {
            std::string sku, quantity;
            if (!line.is_object()) {
                return badRequest("Error: 'lines' must be a list of {sku, quantity}.");
            }
            if (!readWord(line, "sku", sku, error, true) ||
                !readWord(line, "quantity", quantity, error, true)) {
                return badRequest(error);
            }
            command += " " + sku + ":" + quantity;
        }
    }

    const std::size_t before = state.book.size();
    const std::string message = run(state, command);
    const bool ok = state.book.size() > before;

    ApiResponse response = reply(statusFor(ok, message, 201), ok, message);
    response.changed = ok;
    if (ok) {
        // Short stock still creates the order, as backordered.
        const Order* created = state.book.allOrders().back();
        response.body["orderId"] = created->id();
        response.body["orderStatus"] = toString(created->status());
    }
    return response;
}

// confirm | fulfill | ship | deliver | cancel <orderId>
ApiResponse WebApi::changeOrder(WarehouseState& state, const std::string& id,
                                const std::string& action) const
{
    if (action != "confirm" && action != "fulfill" && action != "ship" && action != "deliver" &&
        action != "cancel") {
        return reply(404, false, "Not found.");
    }
    // The id must be a plain number: the command line is split on whitespace, so "1 " or
    // "1 2" would otherwise still reach the command as order 1.
    int number = 0;
    if (!parsePositiveInt(id, number)) {
        return badRequest("Error: order id must be a positive integer");
    }
    // Whether it worked is whether the order's status changed.
    const Order* order = state.book.findOrder(number);
    const OrderStatus before = order != nullptr ? order->status() : OrderStatus::Pending;

    const std::string message = run(state, action + " " + std::to_string(number));
    const bool ok = order != nullptr && order->status() != before;

    ApiResponse response = reply(statusFor(ok, message), ok, message);
    response.changed = ok;
    return response;
}

// Any console command line, as typed.
ApiResponse WebApi::runCommand(WarehouseState& state, const json& body) const
{
    std::string line, error;
    if (!readText(body, "line", line, error)) {
        return badRequest(error);
    }

    const std::vector<std::string> words = splitWhitespace(line);
    if (words.empty()) {
        return reply(200, true, "");
    }
    if (words[0] == "quit") {
        return reply(200, true, "The web console has nothing to quit. Close the tab when done.");
    }
    if (words[0] == "product" && words.size() >= 2 && (words[1] == "add" || words[1] == "edit")) {
        return reply(200, false,
                     "product " + words[1] +
                         " asks questions one at a time, so it only works in ./warehouse. "
                         "Use the Products page here instead; it runs the same command.");
    }

    ApiResponse response = reply(200, true, run(state, line));
    // Any command might change something; unchanged rows are not written, so this is cheap.
    response.changed = true;
    return response;
}

// report <type>
ApiResponse WebApi::report(WarehouseState& state, const std::string& type) const
{
    ApiResponse response = reply(200, true, "");
    response.body["report"] = type;
    response.body["text"] = run(state, "report " + type);
    return response;
}
