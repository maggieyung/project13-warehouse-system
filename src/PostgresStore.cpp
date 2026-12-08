#include "PostgresStore.h"

#include <cstdlib>
#include <locale>
#include <map>
#include <memory>
#include <sstream>
#include <utility>
#include <vector>

#include <libpq-fe.h>

namespace {

// Every process that changes the warehouse takes this transaction-level advisory lock first,
// so two commands never interleave. The number itself only has to be unique to this app.
const char* const kLockSql = "SELECT pg_advisory_xact_lock(4137001)";

const char* const kSchemaSql = R"SQL(
CREATE TABLE IF NOT EXISTS products (
    sku               TEXT PRIMARY KEY,
    name              TEXT NOT NULL,
    description       TEXT NOT NULL DEFAULT '',
    unit_price        DOUBLE PRECISION NOT NULL CHECK (unit_price >= 0),
    location          TEXT NOT NULL DEFAULT '',
    reorder_threshold INTEGER NOT NULL CHECK (reorder_threshold >= 0),
    active            BOOLEAN NOT NULL DEFAULT TRUE,
    position          INTEGER NOT NULL,
    created_at        TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at        TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS inventory (
    sku        TEXT PRIMARY KEY,
    quantity   INTEGER NOT NULL CHECK (quantity >= 0),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS orders (
    id          INTEGER PRIMARY KEY CHECK (id > 0),
    customer_id TEXT NOT NULL,
    status      TEXT NOT NULL
                CHECK (status IN ('pending', 'fulfilled', 'shipped', 'delivered', 'cancelled')),
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS order_lines (
    order_id INTEGER NOT NULL REFERENCES orders (id) ON DELETE CASCADE,
    line_no  INTEGER NOT NULL,
    sku      TEXT NOT NULL,
    quantity INTEGER NOT NULL CHECK (quantity > 0),
    PRIMARY KEY (order_id, line_no)
);
)SQL";

// Owns a PGresult and frees it.
class Result {
public:
    explicit Result(PGresult* result) : result_(result) {}
    ~Result() { PQclear(result_); }
    Result(const Result&) = delete;
    Result& operator=(const Result&) = delete;

    int rows() const { return PQntuples(result_); }
    std::string text(int row, int column) const { return PQgetvalue(result_, row, column); }
    int integer(int row, int column) const { return std::stoi(text(row, column)); }
    bool boolean(int row, int column) const { return text(row, column) == "t"; }
    bool isNull(int row, int column) const { return PQgetisnull(result_, row, column) != 0; }

private:
    PGresult* result_;
};

// Checks a result and throws DatabaseError on failure. Frees the result when throwing.
PGresult* check(PGconn* connection, PGresult* result)
{
    ExecStatusType status = result == nullptr ? PGRES_FATAL_ERROR : PQresultStatus(result);
    if (status == PGRES_COMMAND_OK || status == PGRES_TUPLES_OK) {
        return result;
    }

    std::string message = result != nullptr ? PQresultErrorMessage(result) : "";
    if (message.empty()) {
        message = PQerrorMessage(connection);
    }
    const char* state = result != nullptr ? PQresultErrorField(result, PG_DIAG_SQLSTATE) : nullptr;
    std::string sqlState = state != nullptr ? state : "";
    PQclear(result);

    while (!message.empty() && (message.back() == '\n' || message.back() == ' ')) {
        message.pop_back();
    }
    throw DatabaseError("Database error: " + message, sqlState);
}

// Runs a statement with text parameters ($1, $2, ...). Parameters never become part of the
// SQL text, so values such as product names cannot inject SQL.
std::unique_ptr<Result> query(PGconn* connection, const std::string& sql,
                              const std::vector<std::string>& params = {})
{
    std::vector<const char*> values;
    values.reserve(params.size());
    for (const std::string& param : params) {
        values.push_back(param.c_str());
    }
    PGresult* result = PQexecParams(connection, sql.c_str(), static_cast<int>(values.size()),
                                    nullptr, values.data(), nullptr, nullptr, 0);
    return std::make_unique<Result>(check(connection, result));
}

// Formats a price so it reads back exactly, independent of the user's locale.
std::string formatDouble(double value)
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(17);
    out << value;
    return out.str();
}

double parseDouble(const std::string& text)
{
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    double value = 0.0;
    in >> value;
    return value;
}

void ignoreNotice(void*, const char*) {}

// A product's stored columns, to tell whether it changed since it was loaded.
struct ProductRow {
    std::string name;
    std::string description;
    double unitPrice;
    std::string location;
    int reorderThreshold;
    bool active;
    int position;

    bool operator==(const ProductRow& other) const
    {
        return name == other.name && description == other.description &&
               unitPrice == other.unitPrice && location == other.location &&
               reorderThreshold == other.reorderThreshold && active == other.active &&
               position == other.position;
    }
};

ProductRow toRow(const Product& product, int position)
{
    return {product.getName(),     product.getDescription(),       product.getUnitPrice(),
            product.getLocation(), product.getReorderThreshold(), product.isActive(),
            position};
}

} // namespace

struct PostgresStore::Baseline {
    std::map<std::string, ProductRow> products;
    std::map<std::string, int> stock;
    std::map<int, OrderStatus> orders;
};

DatabaseError::DatabaseError(const std::string& message, std::string sqlState)
    : std::runtime_error(message), sqlState_(std::move(sqlState))
{
}

const std::string& DatabaseError::sqlState() const
{
    return sqlState_;
}

PostgresStore::PostgresStore(const std::string& connectionString)
{
    connection_ = PQconnectdb(connectionString.c_str());
    if (connection_ == nullptr) {
        throw DatabaseError("Could not allocate a database connection.");
    }
    if (PQstatus(connection_) != CONNECTION_OK) {
        std::string message = PQerrorMessage(connection_);
        PQfinish(connection_);
        connection_ = nullptr;
        while (!message.empty() && (message.back() == '\n' || message.back() == ' ')) {
            message.pop_back();
        }
        throw DatabaseError("Could not connect to the database: " + message);
    }
    // CREATE TABLE IF NOT EXISTS reports "already exists" as a notice; keep the console clean.
    PQsetNoticeProcessor(connection_, ignoreNotice, nullptr);
}

PostgresStore::~PostgresStore()
{
    if (connection_ != nullptr) {
        PQfinish(connection_);
    }
}

void PostgresStore::execute(const std::string& sql)
{
    PQclear(check(connection_, PQexec(connection_, sql.c_str())));
}

void PostgresStore::ensureConnected()
{
    if (PQstatus(connection_) != CONNECTION_OK) {
        PQreset(connection_);
        if (PQstatus(connection_) != CONNECTION_OK) {
            throw DatabaseError("Lost the database connection and could not reconnect.");
        }
    }
}

void PostgresStore::initialize()
{
    ensureConnected();
    execute("BEGIN");
    try {
        // The lock also keeps two processes that start together from seeding twice.
        execute(kLockSql);
        execute(kSchemaSql);

        auto existing = query(connection_, "SELECT EXISTS (SELECT 1 FROM products) "
                                           "OR EXISTS (SELECT 1 FROM orders)");
        if (!existing->boolean(0, 0)) {
            WarehouseState sample;
            addSampleData(sample);
            save(sample, Baseline{});
        }
        execute("COMMIT");
    } catch (...) {
        PQclear(PQexec(connection_, "ROLLBACK"));
        throw;
    }
}

void PostgresStore::transact(const std::function<bool(WarehouseState&)>& work, int lockTimeoutMs)
{
    ensureConnected();
    execute("BEGIN");
    try {
        if (lockTimeoutMs > 0) {
            execute("SET LOCAL lock_timeout = '" + std::to_string(lockTimeoutMs) + "ms'");
        }
        execute(kLockSql);

        WarehouseState state;
        Baseline baseline;
        load(state, &baseline);
        if (work(state)) {
            save(state, baseline);
        }
        execute("COMMIT");
    } catch (...) {
        PQclear(PQexec(connection_, "ROLLBACK"));
        throw;
    }
}

WarehouseState PostgresStore::snapshot()
{
    ensureConnected();
    execute("BEGIN ISOLATION LEVEL REPEATABLE READ READ ONLY");
    WarehouseState state;
    try {
        load(state, nullptr);
        execute("COMMIT");
    } catch (...) {
        PQclear(PQexec(connection_, "ROLLBACK"));
        throw;
    }
    return state;
}

void PostgresStore::load(WarehouseState& state, Baseline* baseline)
{
    auto products = query(connection_,
                          "SELECT sku, name, description, unit_price, location, "
                          "reorder_threshold, active, position "
                          "FROM products ORDER BY position, sku");
    for (int row = 0; row < products->rows(); ++row) {
        const std::string sku = products->text(row, 0);
        try {
            Product product(sku, products->text(row, 1), products->text(row, 2),
                            parseDouble(products->text(row, 3)), products->text(row, 4),
                            products->integer(row, 5));
            if (!products->boolean(row, 6)) {
                product.deactivate();
            }
            state.catalog.addProduct(product);
            if (baseline != nullptr) {
                baseline->products.emplace(sku, toRow(product, products->integer(row, 7)));
            }
        } catch (const std::invalid_argument&) {
            throw DatabaseError("Saved product " + sku + " has invalid information.");
        }
    }

    auto stock = query(connection_, "SELECT sku, quantity FROM inventory");
    for (int row = 0; row < stock->rows(); ++row) {
        state.stock.setQuantity(stock->text(row, 0), stock->integer(row, 1));
        if (baseline != nullptr) {
            baseline->stock.emplace(stock->text(row, 0), stock->integer(row, 1));
        }
    }

    auto orders = query(connection_,
                        "SELECT o.id, o.customer_id, o.status, l.sku, l.quantity "
                        "FROM orders o LEFT JOIN order_lines l ON l.order_id = o.id "
                        "ORDER BY o.id, l.line_no");
    int row = 0;
    while (row < orders->rows()) {
        const int id = orders->integer(row, 0);
        const std::string customerId = orders->text(row, 1);
        OrderStatus status = OrderStatus::Pending;
        if (!parseOrderStatus(orders->text(row, 2), status)) {
            throw DatabaseError("Saved order " + std::to_string(id) + " has an unknown status.");
        }

        std::vector<OrderLine> lines;
        for (; row < orders->rows() && orders->integer(row, 0) == id; ++row) {
            if (!orders->isNull(row, 3)) {
                lines.push_back({orders->text(row, 3), orders->integer(row, 4)});
            }
        }
        state.book.restoreOrder(id, customerId, lines, status);
        if (baseline != nullptr) {
            baseline->orders.emplace(id, status);
        }
    }
}

void PostgresStore::save(const WarehouseState& state, const Baseline& baseline)
{
    // Only rows that are new or changed since load() are written.
    const std::vector<Product> products = state.catalog.getAllProducts();
    for (std::size_t i = 0; i < products.size(); ++i) {
        const Product& product = products[i];
        const ProductRow row = toRow(product, static_cast<int>(i));
        auto saved = baseline.products.find(product.getSku());
        if (saved != baseline.products.end() && saved->second == row) {
            continue;
        }
        query(connection_,
              "INSERT INTO products (sku, name, description, unit_price, location, "
              "reorder_threshold, active, position) VALUES ($1, $2, $3, $4, $5, $6, $7, $8) "
              "ON CONFLICT (sku) DO UPDATE SET name = EXCLUDED.name, "
              "description = EXCLUDED.description, unit_price = EXCLUDED.unit_price, "
              "location = EXCLUDED.location, reorder_threshold = EXCLUDED.reorder_threshold, "
              "active = EXCLUDED.active, position = EXCLUDED.position, updated_at = now()",
              {product.getSku(), row.name, row.description, formatDouble(row.unitPrice),
               row.location, std::to_string(row.reorderThreshold), row.active ? "true" : "false",
               std::to_string(row.position)});
    }

    for (const auto& entry : state.stock.entries()) {
        auto saved = baseline.stock.find(entry.first);
        if (saved != baseline.stock.end() && saved->second == entry.second) {
            continue;
        }
        query(connection_,
              "INSERT INTO inventory (sku, quantity) VALUES ($1, $2) "
              "ON CONFLICT (sku) DO UPDATE SET quantity = EXCLUDED.quantity, updated_at = now()",
              {entry.first, std::to_string(entry.second)});
    }

    for (const Order* order : state.book.allOrders()) {
        auto saved = baseline.orders.find(order->id());
        if (saved == baseline.orders.end()) {
            const std::string id = std::to_string(order->id());
            query(connection_, "INSERT INTO orders (id, customer_id, status) VALUES ($1, $2, $3)",
                  {id, order->customerId(), toString(order->status())});
            int lineNo = 1;
            for (const OrderLine& line : order->lines()) {
                query(connection_,
                      "INSERT INTO order_lines (order_id, line_no, sku, quantity) "
                      "VALUES ($1, $2, $3, $4)",
                      {id, std::to_string(lineNo++), line.sku, std::to_string(line.quantity)});
            }
        } else if (saved->second != order->status()) {
            query(connection_, "UPDATE orders SET status = $2, updated_at = now() WHERE id = $1",
                  {std::to_string(order->id()), toString(order->status())});
        }
    }
}

std::string defaultConnectionString()
{
    const char* fromEnvironment = std::getenv("WAREHOUSE_DB_URL");
    if (fromEnvironment != nullptr && *fromEnvironment != '\0') {
        return fromEnvironment;
    }
    return "postgresql://warehouse:warehouse@localhost:5432/warehouse";
}
