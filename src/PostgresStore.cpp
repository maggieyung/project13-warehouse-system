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

-- Available stock = on_hand - reserved. Pending and fulfilled orders hold reservations.
CREATE TABLE IF NOT EXISTS inventory (
    sku        TEXT PRIMARY KEY,
    on_hand    INTEGER NOT NULL CHECK (on_hand >= 0),
    reserved   INTEGER NOT NULL DEFAULT 0,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT inventory_reserved_check CHECK (reserved >= 0 AND reserved <= on_hand)
);

CREATE TABLE IF NOT EXISTS orders (
    id          INTEGER PRIMARY KEY CHECK (id > 0),
    customer_id TEXT NOT NULL,
    status      TEXT NOT NULL,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT orders_status_check CHECK (status IN ('pending', 'fulfilled', 'shipped',
                                                     'delivered', 'cancelled', 'backordered'))
);

CREATE TABLE IF NOT EXISTS order_lines (
    order_id INTEGER NOT NULL REFERENCES orders (id) ON DELETE CASCADE,
    line_no  INTEGER NOT NULL,
    sku      TEXT NOT NULL,
    quantity INTEGER NOT NULL CHECK (quantity > 0),
    PRIMARY KEY (order_id, line_no)
);
)SQL";

// Brings a database made by an earlier version up to date. Each step checks whether it is
// needed, so this is safe to run on every start.
const char* const kMigrationSql = R"SQL(
DO $$
DECLARE
    too_big RECORD;
BEGIN
    -- Earlier versions kept one `quantity` per SKU: the available stock, with open orders'
    -- units already taken off. Now on hand and reserved are separate, so put each open
    -- (pending or fulfilled) order's units back on hand as reserved. Available is unchanged.
    IF EXISTS (SELECT 1 FROM information_schema.columns
               WHERE table_schema = current_schema() AND table_name = 'inventory'
                 AND column_name = 'quantity') THEN
        -- Stock is a 32-bit int here and in the app. Old data could hold more than that once
        -- reservations are counted on hand; stop with a clear message rather than overflow.
        SELECT i.sku, i.quantity::BIGINT + SUM(l.quantity)::BIGINT AS units
          INTO too_big
          FROM inventory i
          JOIN order_lines l ON l.sku = i.sku
          JOIN orders o ON o.id = l.order_id AND o.status IN ('pending', 'fulfilled')
         GROUP BY i.sku, i.quantity
        HAVING i.quantity::BIGINT + SUM(l.quantity)::BIGINT > 2147483647
         ORDER BY i.sku
         LIMIT 1;
        IF FOUND THEN
            RAISE EXCEPTION 'Cannot upgrade stock for SKU %: on hand plus reserved would be % '
                            'units, more than the 2147483647 this version supports.',
                            too_big.sku, too_big.units;
        END IF;

        ALTER TABLE inventory RENAME COLUMN quantity TO on_hand;
        ALTER TABLE inventory ADD COLUMN reserved INTEGER NOT NULL DEFAULT 0;
        UPDATE inventory i
           SET reserved = r.total, on_hand = i.on_hand + r.total
          FROM (SELECT l.sku, SUM(l.quantity::BIGINT)::INTEGER AS total
                  FROM order_lines l JOIN orders o ON o.id = l.order_id
                 WHERE o.status IN ('pending', 'fulfilled')
                 GROUP BY l.sku) r
         WHERE r.sku = i.sku;
        ALTER TABLE inventory ADD CONSTRAINT inventory_reserved_check
            CHECK (reserved >= 0 AND reserved <= on_hand);
    END IF;

    -- Earlier versions did not allow the 'backordered' status.
    IF NOT EXISTS (SELECT 1 FROM pg_constraint
                   WHERE conrelid = 'orders'::regclass AND conname = 'orders_status_check'
                     AND pg_get_constraintdef(oid) LIKE '%backordered%') THEN
        ALTER TABLE orders DROP CONSTRAINT IF EXISTS orders_status_check;
        ALTER TABLE orders ADD CONSTRAINT orders_status_check
            CHECK (status IN ('pending', 'fulfilled', 'shipped', 'delivered', 'cancelled',
                              'backordered'));
    END IF;
END
$$;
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
// SQL text, so values such as product names cannot inject SQL. A parameter containing a NUL
// character is refused: libpq would send only the part before it, so "SKU-100\0x" would be
// saved as (and overwrite) "SKU-100".
std::unique_ptr<Result> query(PGconn* connection, const std::string& sql,
                              const std::vector<std::string>& params = {})
{
    std::vector<const char*> values;
    values.reserve(params.size());
    for (const std::string& param : params) {
        if (param.find('\0') != std::string::npos) {
            throw DatabaseError("Text containing a NUL character cannot be saved.");
        }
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
    std::map<std::string, std::pair<int, int>> stock;  // sku -> {on hand, reserved}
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
        execute(kMigrationSql);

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

    auto stock = query(connection_, "SELECT sku, on_hand, reserved FROM inventory");
    for (int row = 0; row < stock->rows(); ++row) {
        const std::string sku = stock->text(row, 0);
        const int onHand = stock->integer(row, 1);
        const int reserved = stock->integer(row, 2);
        if (!state.stock.setLevels(sku, onHand, reserved)) {
            throw DatabaseError("Saved stock for " + sku + " is invalid.");
        }
        if (baseline != nullptr) {
            baseline->stock.emplace(sku, std::make_pair(onHand, reserved));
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

    for (const StockLevel& level : state.stock.levels()) {
        auto saved = baseline.stock.find(level.sku);
        if (saved != baseline.stock.end() &&
            saved->second == std::make_pair(level.onHand, level.reserved)) {
            continue;
        }
        query(connection_,
              "INSERT INTO inventory (sku, on_hand, reserved) VALUES ($1, $2, $3) "
              "ON CONFLICT (sku) DO UPDATE SET on_hand = EXCLUDED.on_hand, "
              "reserved = EXCLUDED.reserved, updated_at = now()",
              {level.sku, std::to_string(level.onHand), std::to_string(level.reserved)});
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
