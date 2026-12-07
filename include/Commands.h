#ifndef COMMANDS_H
#define COMMANDS_H

#include "CommandRegistry.h"

// Each feature registers its own console commands. Add one line per feature
// to registerAllCommands (src/commands/registerCommands.cpp).

// order, fulfill, ship, deliver, cancel, status (src/commands/OrderCommands.cpp)
void registerOrderCommands(CommandRegistry& registry);

// stock (src/commands/InventoryCommands.cpp)
void registerInventoryCommands(CommandRegistry& registry);

// product (src/commands/ProductCommands.cpp)
void registerProductCommands(CommandRegistry& registry);

// report (src/commands/ReportCommands.cpp)
void registerReportCommands(CommandRegistry& registry);

// Registers every command the console app supports.
void registerAllCommands(CommandRegistry& registry);

#endif
