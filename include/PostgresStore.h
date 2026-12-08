#ifndef POSTGRESSTORE_H
#define POSTGRESSTORE_H

#include <functional>
#include <stdexcept>
#include <string>
#include "WarehouseState.h"

// libpq's connection type, so this header does not need libpq-fe.h.
struct pg_conn;

// Any database failure. `sqlState` is the five-character PostgreSQL error code when the
// server sent one (for example "55P03" when a lock wait timed out), otherwise empty.
class DatabaseError : public std::runtime_error {
public:
    DatabaseError(const std::string& message, std::string sqlState = "");
    const std::string& sqlState() const;

private:
    std::string sqlState_;
};

// Keeps the warehouse in PostgreSQL.
//
// Every operation runs in one transaction that first takes a database-wide advisory lock,
// loads the current state, runs the caller's code against it, and saves it if the caller says
// it changed. So the console app and the web server can run at the same time against the
// same database, and each command sees the other's changes.
//
// Not thread-safe: use one PostgresStore per thread, or guard it with a mutex.
class PostgresStore {
public:
    // Connects using a libpq connection string or URL, such as
    // "postgresql://warehouse:warehouse@localhost:5432/warehouse". Throws DatabaseError.
    explicit PostgresStore(const std::string& connectionString);
    ~PostgresStore();

    PostgresStore(const PostgresStore&) = delete;
    PostgresStore& operator=(const PostgresStore&) = delete;

    // Creates the tables if they do not exist, and adds the sample products and stock when
    // the database has no products and no orders yet. Safe to call on every start.
    void initialize();

    // Loads the state, calls `work`, and saves the state if `work` returns true, all in one
    // transaction. If `work` throws, nothing is saved and the exception is rethrown.
    // `lockTimeoutMs` > 0 gives up waiting for another process after that long
    // (DatabaseError with sqlState "55P03"); 0 waits as long as it takes.
    void transact(const std::function<bool(WarehouseState&)>& work, int lockTimeoutMs = 0);

    // Loads a copy of the current state without locking or saving. For read-only views.
    WarehouseState snapshot();

private:
    // What the database held when a transaction loaded it, so save() writes only changes.
    struct Baseline;

    void execute(const std::string& sql);
    void ensureConnected();
    void load(WarehouseState& state, Baseline* baseline);
    void save(const WarehouseState& state, const Baseline& baseline);

    pg_conn* connection_ = nullptr;
};

// The connection string from the WAREHOUSE_DB_URL environment variable, or the
// docker-compose default when it is not set.
std::string defaultConnectionString();

#endif
