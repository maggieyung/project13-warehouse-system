# Project 13: Warehouse Order Fulfillment System

Capstone project for CS410 Introduction to Software Engineering.


Contributors: Maggie Y. ([@maggieyung](https://github.com/maggieyung)), Kenzo M. ([@Yoken0](https://github.com/Yoken0)), Anni Z. ([@Platurnip](https://github.com/Platurnip)), Vincent L. ([@Wingcent](https://github.com/Wingcent)), Allan M. ([@AllanM328](https://github.com/AllanM328))

## Goal 
Develop a system that manages products, available inventory, customer orders, and order fulfillment.

## Current scope

A C++17 console app for warehouse staff. Working features:

- **Create orders** (Milestone 3 vertical slice): the system checks stock, reserves it, and prints the result. If any line is short or a SKU is unknown, the whole order is rejected and no stock changes. See [docs/milestone3/vertical-slice.md](docs/milestone3/vertical-slice.md).
- **Track order status** (#1): every order moves through `pending → fulfilled → shipped → delivered`, and `status <orderId>` shows where it is. Steps cannot be skipped or undone.
- **Cancel orders** (#9): a pending order can be cancelled, which gives its reserved stock back. Fulfilled, shipped, and delivered orders cannot be cancelled.
- **Inventory** with add, reserve, release, and remove (`include/inventory.h`), used by orders.
- **Product management** (#16) and **operational reports** (#13); see the sections below.
- **Product creation** as a separate demo (`product_demo`).

The application also supports product management, adding inventory, order fulfillment, and operational reports.

## Prerequisites

- A C++17 compiler (g++ or clang++)
- CMake 3.16 or newer
- Internet access the first time you configure (CMake downloads GoogleTest)

## Build

```sh
cmake -S . -B build && cmake --build build
```

## Run the app

```sh
./build/warehouse
```

Commands:

| Command | What it does |
| --- | --- |
| `order <customerId> <SKU>:<qty> [<SKU>:<qty> ...]` | Create an order and reserve its stock |
| `fulfill <orderId>` | Pending → fulfilled |
| `ship <orderId>` | Fulfilled → shipped |
| `deliver <orderId>` | Shipped → delivered |
| `cancel <orderId>` | Pending → cancelled, and give the reserved stock back |
| `status <orderId>` | Show the order's customer, status, and lines |
| `stock <SKU> <quantity>` | Add inventory to an active product |
| `remove <SKU> <quantity>` | Remove damaged or discarded inventory from an active product |
| `product ...` | Product management (see below) |
| `report ...` | Operational reports (see below) |
| `quit` | Exit |

In the console app, orders may only use SKUs that exist in the product catalog and are active.

Example session (sample stock is `SKU-100` x10 and `SKU-200` x5):

```
> order C1 SKU-100:3
Order 1 created for C1. Reserved: SKU-100 x3
> order C2 SKU-200:99
Rejected: insufficient stock for SKU-200. No stock was reserved.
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

`.github/workflows/ci.yml` runs on every push and pull request: configure with CMake, build, and run all tests with CTest. It fails if the build fails, any test fails, or no tests are found. Results are in the repo's **Actions** tab and on each PR's checks.

## Current scope and known gaps

- In-memory only: orders and stock are lost when the app exits (no persistence yet).
- Sample products and stock are hard-coded in `src/main.cpp` (SKU-100 x10, SKU-200 x5). The `stock` and `remove` commands allow employees to manually increase and decrease available inventory (#5).
- Inventory only tracks the available quantity. Reserved stock is subtracted when an order is created and is not tracked separately.
- No Customer class: a customer id is any word (#15, not planned yet).
- Reports only label `pending` and `fulfilled`; shipped, delivered, and cancelled orders show as "Other".
- Orders cannot be edited after they are created (#12).
- Fulfilling, shipping, and delivering do not change stock; stock leaves inventory when the order is created.
- The browser demo (`demo/index.html`) only knows `order` and `fulfill`; it does not have `ship`, `deliver`, `cancel`, or `status` yet.

## Project layout

```
Warehouse-system/
├── CMakeLists.txt               build for the app, core library, and tests
├── .github/workflows/ci.yml     CI: configure, build, test
├── docs/milestone3/             vertical slice description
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
│   └── ReportService.h          operational reports
├── src/
│   ├── Order.cpp / OrderBook.cpp / OrderCommand.cpp / CommandRegistry.cpp
│   ├── commands/                one file of console commands per feature
│   │                            (orders, stock, product, report)
│   ├── inventory.cpp
│   ├── product.cpp / ProductCatalog.cpp / ProductCommand.cpp
│   ├── ReportService.cpp
│   └── main.cpp                 console loop
└── test/
    ├── order_book_test.cpp      domain rules
    ├── order_command_test.cpp   vertical slice (parse → create → message)
    ├── order_lifecycle_test.cpp statuses, cancel, ship, deliver, status
    ├── command_registry_test.cpp command dispatcher
    ├── inventory_test.cpp       Inventory
    ├── product_test.cpp
    ├── product_catalog_test.cpp
    ├── product_command_test.cpp
    └── report_service_test.cpp
```
