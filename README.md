# Project 13: Warehouse Order Fulfillment System

Capstone project for CS410 Introduction to Software Engineering.


Contributors: Maggie Y. ([@maggieyung](https://github.com/maggieyung)), Kenzo M. ([@Yoken0](https://github.com/Yoken0)), Anni Z. ([@Platurnip](https://github.com/Platurnip)), Vincent L. ([@Wingcent](https://github.com/Wingcent)), Allan M. ([@AllanM328](https://github.com/AllanM328))

## Goal 
Develop a system that manages products, available inventory, customer orders, and order fulfillment.

## Current scope

A C++17 warehouse system with a **web UI** and a **console app**, both saving to **PostgreSQL**. Working features:

- **Create orders** (Milestone 3 vertical slice): the system checks stock for every line and reserves all of it. If any line is short, the whole order is saved as **backordered**: the reply shows which SKUs are short and by how much, and nothing is reserved. An unknown SKU or a bad quantity rejects the order.
- **Backorders** (#6): when stock comes in, `stock` lists the backorders that can now be filled, oldest first, and `confirm <orderId>` reserves one's stock and makes it pending.
- **Track order status** (#1): every order moves through `pending → fulfilled → shipped → delivered`, and `status <orderId>` shows where it is. Steps cannot be skipped or undone.
- **Cancel orders** (#9): a pending order can be cancelled, which gives its reserved stock back; a backordered one can be cancelled too. Fulfilled, shipped, and delivered orders cannot be cancelled.
- **Inventory** tracks on hand and reserved per SKU (`include/inventory.h`); available = on hand − reserved. Shipping takes an order's units off on hand.
- **Product management** (#16) and **operational reports** (#13); see the sections below.
- **Product creation** as a separate demo (`product_demo`).
- **PostgreSQL storage**: products, stock, and orders are saved as you go and are still there next time. The console app and the web UI can run at the same time on the same data.
- **Web UI** (`warehouse_web`): overview dashboard, orders (create, fulfill, ship, deliver, cancel), inventory adjustments, product management, reports, and a browser console.

The application also supports product management, adding inventory, order fulfillment, and operational reports.

## Setup

You need four things: a C++17 compiler, CMake 3.20+, **libpq** (the PostgreSQL client library the app links against), and a **PostgreSQL server** to save into. The server runs in Docker, so nobody has to install PostgreSQL itself. CMake downloads GoogleTest, nlohmann/json, and cpp-httplib the first time you configure, so that needs internet access.

### macOS

```sh
xcode-select --install            # compiler, if you don't have it
brew install cmake libpq          # libpq is "keg-only"; CMake finds it anyway
```

Install [Docker Desktop for Mac](https://www.docker.com/products/docker-desktop/) and start it.

### Windows

1. Install [Visual Studio 2022](https://visualstudio.microsoft.com/) (Community is fine) with the **Desktop development with C++** workload. It includes CMake.
2. Install libpq, either way works:
   - **PostgreSQL installer** (simplest): download it from [postgresql.org/download/windows](https://www.postgresql.org/download/windows/). In the component list you only need **Command Line Tools** (that is libpq); untick *PostgreSQL Server* if you'll use Docker. CMake looks in `C:\Program Files\PostgreSQL\<version>` on its own, and the build copies the needed DLLs next to the programs, so there's nothing to add to PATH.
   - **vcpkg**: `vcpkg install libpq:x64-windows`, then add `-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake` to the configure command.
3. Install [Docker Desktop for Windows](https://www.docker.com/products/docker-desktop/) and start it.

Run the commands below in a **Developer PowerShell for VS 2022**. On Windows, programs land in `build\Debug\` (for example `build\Debug\warehouse_web.exe`), and `ctest` needs `-C Debug`.

### Linux

```sh
sudo apt install build-essential cmake libpq-dev docker.io docker-compose-v2
```

If CMake can't find libpq anywhere, point it at the folder holding `include/` and `lib/`: `cmake -S . -B build -DPostgreSQL_ROOT=<folder>`.

## Start the database

```sh
docker compose up -d        # PostgreSQL 16 on localhost:5432 (see docker-compose.yml)
```

Data lives in a Docker volume and survives restarts. `docker compose down` stops the server; `docker compose down -v` also **deletes all data**, which is how to start over from the sample stock.

The apps connect to `postgresql://warehouse:warehouse@localhost:5432/warehouse` unless you set `WAREHOUSE_DB_URL` or pass `--db <url>`. The first start creates the tables and adds the sample products (SKU-100 x10, SKU-200 x5).

No Docker? Any PostgreSQL 12+ server works: create a database and user, and set `WAREHOUSE_DB_URL`. Or run either app with `--memory` to try it with no database at all (nothing is saved).

## Build

```sh
cmake -S . -B build && cmake --build build
```

## Run the web UI

```sh
./build/warehouse_web       # then open http://localhost:8080
```

| Page | What it does |
| --- | --- |
| **Overview** | Orders waiting, ready to ship, units in stock, low-stock count; orders by status; what to do next (backorders whose stock has come in, then pending orders) and what to reorder. |
| **Orders** | Create an order with one or more lines (shows what's available as you pick); a short order is saved as backordered. Filter and search orders, and move each one to its next step: confirm, fulfill, ship, deliver, or cancel (which returns reserved stock). |
| **Inventory** | On hand, reserved, and available stock per product against its reorder point. Add received stock or remove damaged units. |
| **Products** | Create, edit, and deactivate products. |
| **Reports** | The five operational reports, as the console prints them. |
| **Console** | Type any console command, as in `./build/warehouse`. |

Options: `--port <n>` (default `$PORT`, or 8080), `--db <url>`, `--memory`, `--host <address>`. The server only listens on this computer (127.0.0.1) unless you pass `--host`. Listening anywhere else needs a shared password in `WAREHOUSE_WEB_PASSWORD` (user name `WAREHOUSE_WEB_USER`, default `warehouse`); the server won't start without it.

Every change goes through the project's console commands (`CommandRegistry`, `src/commands/`): orders and status changes through `order`/`fulfill`/`ship`/`deliver`/`cancel`, stock through `stock`/`remove`, products through `product add`/`edit`/`deactivate` (the form's values are typed into its prompts), and reports through `report`. So the rules and messages are the same as in the console app. The JSON API is listed in `include/WebApi.h`.


## Deploy to Render

The repository has what Render needs: a `Dockerfile` for the web server and a `render.yaml` Blueprint that also creates a PostgreSQL database.

1. In the [Render dashboard](https://dashboard.render.com), choose **New > Blueprint** and connect this GitHub repository. Pick the branch to deploy.
2. Render reads `render.yaml` and lists two resources: `warehouse-web` (web service) and `warehouse-db` (PostgreSQL). It asks for `WAREHOUSE_WEB_PASSWORD`: enter the shared password your team will use.
3. Click **Apply**. The first build takes a few minutes. When it's live, open the `onrender.com` URL and sign in with user `warehouse` and that password.

The database URL is passed in by Render (`WAREHOUSE_DB_URL`); no secret is stored in the repository. To change the password later, edit `WAREHOUSE_WEB_PASSWORD` under the service's **Environment** tab.

On the free plan, the web service sleeps after 15 minutes without visits (the next visit takes about a minute to wake it), and the free database expires after 30 days unless upgraded.

To try the same image locally:

```sh
docker build -t warehouse-web .
docker run -p 8080:8080 -e WAREHOUSE_WEB_PASSWORD=pick-one \
  -e WAREHOUSE_DB_URL=postgresql://warehouse:warehouse@host.docker.internal:5432/warehouse warehouse-web
```

## Run the console app

```sh
./build/warehouse           # or: ./build/warehouse --memory
```

Commands:

| Command | What it does |
| --- | --- |
| `order <customerId> <SKU>:<qty> [<SKU>:<qty> ...]` | Create an order and reserve its stock. If any line is short, the order is saved as **backordered**, the reply shows what's short and by how much, and nothing is reserved |
| `confirm <orderId>` | Backordered → pending, reserving its stock, once all of it is available |
| `fulfill <orderId>` | Pending → fulfilled |
| `ship <orderId>` | Fulfilled → shipped: its units leave on-hand stock and their reservation ends |
| `deliver <orderId>` | Shipped → delivered |
| `cancel <orderId>` | Pending → cancelled (gives the reserved stock back), or backordered → cancelled |
| `status <orderId>` | Show the order's customer, status, and lines |
| `stock <SKU> <quantity>` | Receive inventory for an active product. Lists backordered orders that can now be filled, oldest first |
| `remove <SKU> <quantity>` | Remove damaged or discarded inventory from an active product (unreserved units only) |

Stock is tracked per SKU as **on hand** and **reserved**; **available** = on hand − reserved, and never goes below 0. An order reserves stock when it's created (or confirmed, for a backorder), and shipping takes it off on hand.
| `product ...` | Product management (see below) |
| `report ...` | Operational reports (see below) |
| `quit` | Exit |

In the console app, orders may only use SKUs that exist in the product catalog and are active.

Example session on a new database (sample stock is `SKU-100` x10 and `SKU-200` x5):

```
> order C1 SKU-100:3
Order 1 created for C1. Reserved: SKU-100 x3
> order C2 SKU-200:8
Order 2 created for C2 as backordered: SKU-200 short by 3 (need 8, available 5). No stock was reserved. Run confirm 2 once the stock is in.
> stock SKU-200 3
Stock added successfully.
Available quantity: 8
On hand: 8, reserved: 0
Backordered orders that can now be filled (oldest first): #2. Run confirm <orderId> to reserve their stock.
> confirm 2
Order 2 confirmed and pending. Reserved: SKU-200 x8
> order C3 SKU-100:x
Error: 'SKU-100:x' needs a whole-number quantity greater than 0
> quit
```
## Product management

Users can create, view, search, edit, and deactivate products. Each product contains a unique SKU, name, description, unit price, storage location, reorder threshold, and active status.

Commands:

- `product add` — Create a new product.
- `product list` — Display all products.
- `product find <SKU>` — Find a product by SKU.
- `product search <name>` — Search for products by name.
- `product edit <SKU>` — Edit product information.
- `product deactivate <SKU>` — Deactivate a product.
- `stock <SKU> <quantity>` — Add inventory to an active product.

Duplicate SKUs and invalid product information are rejected. Deactivated products remain in the catalog but cannot be included in new orders through the console. Product name searches are case-sensitive.

## Operational reports

Users can view reports to monitor orders, fulfillment status, and available inventory.

Commands:

- `report orders` — Display all orders and their statuses.
- `report summary` — Display the total number of orders and counts by status.
- `report pending` — Display orders awaiting fulfillment.
- `report inventory` — Display available inventory for each product.
- `report lowstock` — Display active products at or below their reorder thresholds.

Reports retrieve information from existing product, inventory, and order records without modifying them.

## Run the warehouse demo

```sh
./build/warehouse_demo
```

## Run the product creation demo

This small feature accepts a SKU and product name, rejects empty
fields, creates one Product object, and displays its details.

After building the project, run:

```bash
./build/product_demo
```

Example:

```text
Enter SKU: KB001
Enter product name: Keyboard

Product created:
SKU: KB001
Name: Keyboard
```

If either field is empty, the demo displays:

```text
Error: SKU and name are required.
```

The product exists only during the current run.

## Run the tests

```sh
ctest --test-dir build --output-on-failure
```

Tests use GoogleTest (v1.14.0, fetched by CMake) and live in `test/`.

The PostgreSQL tests (`PostgresStoreTest`) are skipped unless `WAREHOUSE_TEST_DB_URL` is set. Each test creates its own temporary schema and drops it afterwards, so pointing them at the Docker database does not touch the app's data:

```sh
WAREHOUSE_TEST_DB_URL=postgresql://warehouse:warehouse@localhost:5432/warehouse \
  ctest --test-dir build --output-on-failure
```

On Windows PowerShell: `$env:WAREHOUSE_TEST_DB_URL="postgresql://warehouse:warehouse@localhost:5432/warehouse"; ctest --test-dir build -C Debug --output-on-failure`.

The web API tests (`WebApiTest`) need no database or server.

Product tests cover product creation, validation, editing, deactivation, duplicate SKU prevention, searching, and console commands.

Report tests cover order reports, order status counts, pending orders, available inventory, and low-stock detection.

To run only the product tests:

```sh
ctest --test-dir build -R Product --output-on-failure
```

To run only the report tests:

```sh
ctest --test-dir build -R ReportService --output-on-failure
```

## CI

`.github/workflows/ci.yml` runs on every push and pull request, on three systems: **Linux** (with a PostgreSQL service, so the database tests run), **Windows** (MSVC with the PostgreSQL installer's libpq, plus the runner's PostgreSQL server), and **macOS** (Homebrew libpq; database tests skip). Each configures with CMake, builds, and runs all tests with CTest. It fails if the build fails, any test fails, or no tests are found. Results are in the repo's **Actions** tab and on each PR's checks.

## Current scope and known gaps

- Sample products and stock (SKU-100 x10, SKU-200 x5) are added only to a brand-new database (`addSampleData` in `src/WarehouseState.cpp`). The `stock` and `remove` commands allow employees to manually increase and decrease available inventory (#5).
- While the console app is waiting at a `product add` or `product edit` prompt, it holds the database lock, so the web UI answers "busy" after 5 seconds until the prompt is finished.
- Each command loads the whole warehouse from the database and writes back only what changed. That is fast for a class-sized warehouse (thousands of orders), not for millions.
- The web UI has one shared password for everyone (needed whenever it listens beyond this computer, as on Render), not individual accounts.
- The older standalone browser demo (`demo/index.html`) is separate from the web UI: it has its own JavaScript copy of the order logic and only knows `order` and `fulfill`. The web UI (`web/`) replaces it for real use.
- When stock comes in, backorders that can now be filled are listed (oldest first), but someone still runs `confirm` for each; nothing is reserved automatically. Partial shipments are not supported: an order is reserved and shipped whole (#17).
- A database made by an earlier version is migrated on start: its stock column becomes on hand, and open orders' units are added back as reserved, so available stock stays the same.
- No Customer class: a customer id is any word (#15, not planned yet).
- Reports only label `pending` and `fulfilled`; shipped, delivered, and cancelled orders show as "Other".
- Orders cannot be edited after they are created (#12).

## Project layout

```
Warehouse-system/
├── CMakeLists.txt               build for the apps, libraries, and tests
├── docker-compose.yml           local PostgreSQL server
├── Dockerfile                   container for the web UI (used by Render)
├── render.yaml                  Render Blueprint: web service + PostgreSQL
├── .github/workflows/ci.yml     CI: configure, build, test (Linux, Windows, macOS)
├── include/
│   ├── Order.h                  OrderLine, Order, OrderStatus and its transition table
│   ├── OrderBook.h              create, fulfill, ship, deliver, cancel, allOrders
│   ├── OrderCommand.h           order parsing; runOrderCommand helper
│   ├── CommandRegistry.h        command dispatcher: name → handler, AppContext
│   ├── Commands.h               registerAllCommands and each feature's register function
│   ├── inventory.h              Inventory: add, reserve, release, remove stock
│   ├── product.h                Product class and validation
│   ├── ProductCatalog.h         product catalog management
│   ├── ProductCommand.h         product console commands
│   ├── ReportService.h          operational reports
│   ├── WarehouseState.h         products + stock + orders together; sample data
│   ├── PostgresStore.h          load and save the warehouse in PostgreSQL
│   ├── WebApi.h                 the web UI's JSON API (no HTTP code, unit-tested)
│   └── WebAuth.h                shared-password check for the web server
├── src/
│   ├── Order.cpp / OrderBook.cpp / OrderCommand.cpp / CommandRegistry.cpp
│   ├── commands/                one file of console commands per feature
│   │                            (orders, stock, product, report)
│   ├── inventory.cpp
│   ├── product.cpp / ProductCatalog.cpp / ProductCommand.cpp
│   ├── ReportService.cpp
│   ├── WarehouseState.cpp / PostgresStore.cpp / WebApi.cpp / WebAuth.cpp
│   ├── main.cpp                 console loop
│   └── web_main.cpp             web server (warehouse_web)
├── web/                         the web UI: index.html, app.js, styles.css (no build step)
└── test/
    ├── order_book_test.cpp      domain rules
    ├── order_command_test.cpp   vertical slice (parse → create → message)
    ├── order_lifecycle_test.cpp statuses, cancel, ship, deliver, status
    ├── command_registry_test.cpp command dispatcher
    ├── inventory_test.cpp       Inventory
    ├── product_test.cpp
    ├── product_catalog_test.cpp
    ├── product_command_test.cpp
    ├── report_service_test.cpp
    ├── persistence_hooks_test.cpp restoring saved orders and stock
    ├── web_api_test.cpp         the web UI's JSON API
    ├── web_auth_test.cpp        the shared-password check
    └── postgres_store_test.cpp  saving and loading (needs WAREHOUSE_TEST_DB_URL)
```
