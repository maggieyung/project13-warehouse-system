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
- **Inventory** with add, reserve, and release (`include/inventory.h`), used by orders.
- **Product creation** as a separate demo (`product_demo`).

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
| `quit` | Exit |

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

The product exists only during the current run. Whitespace-only
fields are currently accepted.

## Run the tests

```sh
ctest --test-dir build --output-on-failure
```

Tests use GoogleTest (v1.14.0, fetched by CMake) and live in `test/`. Product tests cover valid product creation, an empty SKU, and an empty name.

## CI

`.github/workflows/ci.yml` runs on every push and pull request: configure with CMake, build, and run all tests with CTest. It fails if the build fails, any test fails, or no tests are found. Results are in the repo's **Actions** tab and on each PR's checks.

## Current scope and known gaps

- In-memory only: orders and stock are lost when the app exits (no persistence yet).
- Stock is hard-coded sample data in `src/main.cpp` (SKU-100 x10, SKU-200 x5). There is no console command yet to view, receive, or remove stock (#5).
- Inventory only tracks the available quantity. Reserved stock is subtracted when an order is created and is not tracked separately.
- A Product class and separate product creation demo are implemented. Products are not yet connected to inventory or orders, so any SKU in stock can be ordered (#16).
- No Customer class: a customer id is any word (#15, not planned yet).
- No reports yet (#13). `OrderBook::allOrders()` is available for building them.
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
│   ├── CommandRegistry.h        command dispatcher: name → handler
│   ├── Commands.h               registerAllCommands and each feature's register function
│   └── inventory.h              Inventory: add, reserve, release stock
├── src/
│   ├── Order.cpp / OrderBook.cpp / OrderCommand.cpp / CommandRegistry.cpp
│   ├── commands/                one file of console commands per feature
│   ├── inventory.cpp            Inventory
│   └── main.cpp                 console loop
└── test/
    ├── order_book_test.cpp      domain rules
    ├── order_command_test.cpp   vertical slice (parse → create → message)
    ├── order_lifecycle_test.cpp statuses, cancel, ship, deliver, status
    ├── command_registry_test.cpp command dispatcher
    └── inventory_test.cpp       Inventory
```
