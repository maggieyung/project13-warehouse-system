#include "Commands.h"

void registerAllCommands(CommandRegistry& registry)
{
    registerProductCommands(registry);
    registerInventoryCommands(registry);
    registerOrderCommands(registry);
    registerReportCommands(registry);
    // Add new features below, one line each.
}
