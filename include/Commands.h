#ifndef COMMANDS_H
#define COMMANDS_H

#include "CommandRegistry.h"

// Each feature registers its own console commands. Add one line per feature
// to registerAllCommands (src/commands/registerCommands.cpp).

// order, fulfill, ship, deliver, cancel, status (src/commands/OrderCommands.cpp)
void registerOrderCommands(CommandRegistry& registry);

// Registers every command the console app supports.
void registerAllCommands(CommandRegistry& registry);

#endif
