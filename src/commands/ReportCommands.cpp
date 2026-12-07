#include "Commands.h"
#include "ReportService.h"

#include <sstream>
#include <string>
#include <vector>

namespace {

const char* const kReportList =
    "Available reports:\n"
    "report orders\n"
    "report summary\n"
    "report pending\n"
    "report inventory\n"
    "report lowstock";

std::string runReport(AppContext& ctx, const std::vector<std::string>& args)
{
    if (args.size() != 1) {
        return kReportList;
    }

    const std::string& type = args[0];
    const bool needsCatalog = (type == "inventory" || type == "lowstock");
    if (needsCatalog && ctx.catalog == nullptr) {
        return "Error: product catalog is not available.";
    }

    ReportService reports;
    std::ostringstream output;
    if (type == "orders") {
        reports.showOrders(ctx.book, output);
    } else if (type == "summary") {
        reports.showOrderSummary(ctx.book, output);
    } else if (type == "pending") {
        reports.showPendingOrders(ctx.book, output);
    } else if (type == "inventory") {
        reports.showInventory(*ctx.catalog, ctx.stock, output);
    } else if (type == "lowstock") {
        reports.showLowStock(*ctx.catalog, ctx.stock, output);
    } else {
        return kReportList;
    }

    // The caller adds the final newline.
    std::string text = output.str();
    while (!text.empty() && text.back() == '\n') {
        text.pop_back();
    }
    return text;
}

} // namespace

void registerReportCommands(CommandRegistry& registry)
{
    registry.add("report", "report orders|summary|pending|inventory|lowstock", runReport);
}
