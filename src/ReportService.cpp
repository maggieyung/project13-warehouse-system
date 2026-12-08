#include "ReportService.h"

// Display one order and its products.
void displayReportOrder(
    const Order& order,
    std::ostream& output)
{
    output << "Order ID: " << order.id() << "\n";
    output << "Customer: "
           << order.customerId() << "\n";

    output << "Status: ";

    if (order.status() == OrderStatus::Pending) {
        output << "Pending\n";
    }
    else if (order.status() == OrderStatus::Fulfilled) {
        output << "Fulfilled\n";
    }
    else if (order.status() == OrderStatus::Backordered) {
        output << "Backordered\n";
    }
    else {
        output << "Other\n";
    }

    output << "Products:\n";

    for (const OrderLine& line : order.lines()) {
        output << line.sku
               << " x" << line.quantity << "\n";
    }

    output << "\n";
}

// Display all stored orders.
void ReportService::showOrders(
    const OrderBook& book,
    std::ostream& output) const
{
    std::vector<const Order*> orders =
        book.getAllOrders();

    output << "Order Report\n";

    if (orders.empty()) {
        output << "No orders found.\n";
        return;
    }

    for (const Order* order : orders) {
        displayReportOrder(*order, output);
    }
}

// Count orders by status.
void ReportService::showOrderSummary(
    const OrderBook& book,
    std::ostream& output) const
{
    int pending = 0;
    int fulfilled = 0;
    int backordered = 0;
    int other = 0;

    std::vector<const Order*> orders =
        book.getAllOrders();

    for (const Order* order : orders) {
        if (order->status() == OrderStatus::Pending) {
            pending++;
        }
        else if (order->status() ==
                 OrderStatus::Fulfilled) {
            fulfilled++;
        }
        else if (order->status() ==
                 OrderStatus::Backordered) {
            backordered++;
        }
        else {
            other++;
        }
    }

    output << "Order Summary\n";
    output << "Total orders: " << orders.size() << "\n";
    output << "Pending orders: " << pending << "\n";
    output << "Fulfilled orders: " << fulfilled << "\n";
    output << "Backordered orders: " << backordered << "\n";
    output << "Other orders: " << other << "\n";
}

// Display orders awaiting fulfillment.
void ReportService::showPendingOrders(
    const OrderBook& book,
    std::ostream& output) const
{
    std::vector<const Order*> orders =
        book.getAllOrders();

    bool found = false;

    output << "Pending Order Report\n";

    for (const Order* order : orders) {
        if (order->status() == OrderStatus::Pending) {
            displayReportOrder(*order, output);
            found = true;
        }
    }

    if (!found) {
        output << "No pending orders found.\n";
    }
}

// Display on-hand, reserved, and available stock for each product.
void ReportService::showInventory(
    const ProductCatalog& catalog,
    const OrderBook::StockMap& stock,
    std::ostream& output) const
{
    std::vector<Product> products =
        catalog.getAllProducts();

    output << "Inventory Report\n";

    if (products.empty()) {
        output << "No products found.\n";
        return;
    }

    for (const Product& product : products) {

        const std::string& sku = product.getSku();

        output << sku
               << " | " << product.getName()
               << " | On hand: " << stock.onHand(sku)
               << " | Reserved: " << stock.reserved(sku)
               << " | Available: " << stock.quantity(sku);

        if (product.isActive()) {
            output << " | Active\n";
        } else {
            output << " | Inactive\n";
        }
    }
}

// Display active products at or below
// their reorder thresholds.
void ReportService::showLowStock(
    const ProductCatalog& catalog,
    const OrderBook::StockMap& stock,
    std::ostream& output) const
{
    std::vector<Product> products =
        catalog.getAllProducts();

    bool found = false;

    output << "Low Stock Report\n";

    for (const Product& product : products) {

        if (!product.isActive()) {
            continue;
        }

        int quantity =
            stock.quantity(product.getSku());

        if (quantity <= product.getReorderThreshold()) {
            output << product.getSku()
                   << " | " << product.getName()
                   << " | Available: " << quantity
                   << " | Reorder threshold: "
                   << product.getReorderThreshold()
                   << "\n";

            found = true;
        }
    }

    if (!found) {
        output << "No low-stock products found.\n";
    }
}