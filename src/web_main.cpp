// Web server for the warehouse: serves the page in web/ and the JSON API in WebApi.h.
//
//   ./build/warehouse_web                 http://localhost:8080, PostgreSQL from WAREHOUSE_DB_URL
//   ./build/warehouse_web --port 9000
//   ./build/warehouse_web --memory        no database; sample data, nothing saved
//
// Listening on anything but this computer (--host 0.0.0.0, as on Render) needs a shared
// password: set WAREHOUSE_WEB_PASSWORD (and optionally WAREHOUSE_WEB_USER, default
// "warehouse"). The browser asks for it once. GET /healthz answers without it.

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>

#include <httplib.h>

#include "PostgresStore.h"
#include "WarehouseState.h"
#include "WebApi.h"
#include "WebAuth.h"

#ifndef WAREHOUSE_WEB_DIR
#define WAREHOUSE_WEB_DIR "web"
#endif

namespace {

// How long a web request waits for another process (such as the console app sitting at a
// `product add` prompt) to finish its command before answering "busy".
const int kLockTimeoutMs = 5000;

void printUsage()
{
    std::cout << "Usage: warehouse_web [--port <n>] [--host <address>] [--db <url>] [--memory]\n"
              << "                     [--web-dir <folder>]\n"
              << "  --port     port to listen on (default $PORT, or 8080)\n"
              << "  --host     address to listen on (default 127.0.0.1, this computer only)\n"
              << "  --db       PostgreSQL URL (default: $WAREHOUSE_DB_URL, or the\n"
              << "             docker-compose database on localhost:5432)\n"
              << "  --memory   keep everything in memory with the sample data; nothing is saved\n"
              << "  --web-dir  folder holding index.html (default: the repo's web/ folder)\n"
              << "Environment:\n"
              << "  WAREHOUSE_WEB_PASSWORD  shared password; required unless --host is this computer\n"
              << "  WAREHOUSE_WEB_USER      user name for that password (default warehouse)\n";
}

std::string jsonError(const std::string& message)
{
    return nlohmann::json{{"ok", false}, {"message", message}}.dump();
}

std::string environment(const char* name, const std::string& fallback = "")
{
    const char* value = std::getenv(name);
    return value != nullptr && *value != '\0' ? value : fallback;
}

bool isLoopback(const std::string& host)
{
    return host == "127.0.0.1" || host == "localhost" || host == "::1";
}

// The host name in a Host header, without the port ("localhost:8080" -> "localhost").
std::string hostName(const std::string& header)
{
    if (!header.empty() && header.front() == '[') {
        return header.substr(1, header.find(']') - 1);
    }
    return header.substr(0, header.find(':'));
}

} // namespace

int main(int argc, char* argv[])
{
    std::string url = defaultConnectionString();
    std::string host = "127.0.0.1";
    std::string webDir = WAREHOUSE_WEB_DIR;
    int port = 8080;
    bool inMemory = false;
    const std::string webUser = environment("WAREHOUSE_WEB_USER", "warehouse");
    const std::string webPassword = environment("WAREHOUSE_WEB_PASSWORD");

    // Hosts like Render say which port to use in $PORT.
    if (!environment("PORT").empty()) {
        try {
            port = std::stoi(environment("PORT"));
        } catch (const std::exception&) {
            port = 0;
        }
        if (port <= 0 || port > 65535) {
            std::cerr << "Error: $PORT needs a number from 1 to 65535.\n";
            return 2;
        }
    }

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--memory") {
            inMemory = true;
        } else if (arg == "--db" && hasValue) {
            url = argv[++i];
        } else if (arg == "--host" && hasValue) {
            host = argv[++i];
        } else if (arg == "--web-dir" && hasValue) {
            webDir = argv[++i];
        } else if (arg == "--port" && hasValue) {
            try {
                port = std::stoi(argv[++i]);
            } catch (const std::exception&) {
                port = 0;
            }
            if (port <= 0 || port > 65535) {
                std::cerr << "Error: --port needs a number from 1 to 65535.\n";
                return 2;
            }
        } else {
            printUsage();
            return arg == "--help" || arg == "-h" ? 0 : 2;
        }
    }

    // Reachable by other computers: never without a password, since anyone could change data.
    const bool needsPassword = !isLoopback(host) || !webPassword.empty();
    if (!isLoopback(host) && webPassword.empty()) {
        std::cerr << "Error: --host " << host << " lets other computers in, so set a shared\n"
                  << "password in WAREHOUSE_WEB_PASSWORD first (see README.md).\n";
        return 2;
    }

    if (!std::filesystem::exists(std::filesystem::path(webDir) / "index.html")) {
        std::cerr << "Error: no index.html in '" << webDir << "'. Pass --web-dir <folder>.\n";
        return 1;
    }

    std::unique_ptr<PostgresStore> store;
    WarehouseState memoryState;
    if (inMemory) {
        addSampleData(memoryState);
    } else {
        try {
            store = std::make_unique<PostgresStore>(url);
            store->initialize();
        } catch (const DatabaseError& error) {
            std::cerr << error.what() << "\n\n"
                      << "Start the database with `docker compose up -d` (see README.md),\n"
                      << "set WAREHOUSE_DB_URL, or run `warehouse_web --memory`.\n";
            return 1;
        }
    }

    const WebApi api;
    // One database connection, used by one request at a time.
    std::mutex mutex;

    httplib::Server server;
    if (!server.set_mount_point("/", webDir)) {
        std::cerr << "Error: cannot serve files from '" << webDir << "'.\n";
        return 1;
    }

    // Health check for the host (Render calls it); says nothing about the data.
    server.Get("/healthz", [](const httplib::Request&, httplib::Response& response) {
        response.set_content("ok", "text/plain");
    });

    // The shared password, before any page, file or API request.
    server.set_pre_routing_handler(
        [&](const httplib::Request& request, httplib::Response& response) {
            if (!needsPassword || request.path == "/healthz" ||
                basicAuthAllows(request.get_header_value("Authorization"), webUser,
                                webPassword)) {
                return httplib::Server::HandlerResponse::Unhandled;
            }
            response.status = 401;
            response.set_header("WWW-Authenticate", "Basic realm=\"Warehouse\", charset=\"UTF-8\"");
            response.set_header("Cache-Control", "no-store");
            response.set_content(jsonError("Sign in with the warehouse password."),
                                 "application/json");
            return httplib::Server::HandlerResponse::Handled;
        });

    auto handleApi = [&](const httplib::Request& request, httplib::Response& response) {
        // Only answer pages served from this machine when listening on it: blocks other
        // websites from reaching the API through DNS rebinding.
        if (isLoopback(host) && !isLoopback(hostName(request.get_header_value("Host")))) {
            response.status = 403;
            response.set_content(jsonError("Forbidden."), "application/json");
            return;
        }
        // Changes must be sent as JSON. Browsers will not send that cross-site without
        // permission this server never gives, so other websites cannot change anything.
        if (!WebApi::isReadOnly(request.method) &&
            request.get_header_value("Content-Type").rfind("application/json", 0) != 0) {
            response.status = 415;
            response.set_content(jsonError("Send the request body as application/json."),
                                 "application/json");
            return;
        }

        ApiResponse result;
        std::lock_guard<std::mutex> guard(mutex);
        try {
            if (!store) {
                result = api.handle(memoryState, request.method, request.path, request.body);
            } else if (WebApi::isReadOnly(request.method)) {
                WarehouseState state = store->snapshot();
                result = api.handle(state, request.method, request.path, request.body);
            } else {
                store->transact(
                    [&](WarehouseState& state) {
                        result = api.handle(state, request.method, request.path, request.body);
                        return result.changed;
                    },
                    kLockTimeoutMs);
            }
        } catch (const DatabaseError& error) {
            result.status = 503;
            result.body = {{"ok", false},
                           {"message", error.sqlState() == "55P03"
                                           ? "The database is busy with another command (maybe "
                                             "the console is waiting at a prompt). Try again."
                                           : std::string(error.what())}};
        }

        if (result.body.contains("state")) {
            result.body["storage"] = store ? "postgresql" : "memory";
        }
        response.status = result.status;
        response.set_header("Cache-Control", "no-store");
        response.set_content(result.body.dump(), "application/json");
    };

    server.Get(R"(/api/.*)", handleApi);
    server.Post(R"(/api/.*)", handleApi);
    server.Put(R"(/api/.*)", handleApi);

    server.set_exception_handler(
        [](const httplib::Request&, httplib::Response& response, std::exception_ptr error) {
            std::string message = "Unexpected server error.";
            try {
                std::rethrow_exception(error);
            } catch (const std::exception& e) {
                message += std::string(" ") + e.what();
            } catch (...) {
            }
            response.status = 500;
            response.set_content(jsonError(message), "application/json");
        });

    const std::string shownHost = host == "127.0.0.1" ? "localhost" : host;
    std::cout << "Warehouse web UI: http://" << shownHost << ":" << port << "\n"
              << (inMemory ? "In-memory session: nothing is saved.\n"
                           : "Using PostgreSQL. Changes are saved as you go.\n")
              << (needsPassword ? "Password required (user '" + webUser + "').\n" : "")
              << "Press Ctrl+C to stop." << std::endl;

    if (!server.listen(host, port)) {
        std::cerr << "Error: could not listen on " << host << ":" << port
                  << " (is something else using that port?)\n";
        return 1;
    }
    return 0;
}
