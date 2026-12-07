#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "CommandRegistry.h"
#include "Commands.h"
#include "OrderBook.h"

namespace {

std::string echoArgs(AppContext&, const std::vector<std::string>& args)
{
    std::string joined;
    for (const std::string& arg : args) {
        joined += "[" + arg + "]";
    }
    return joined;
}

} // namespace

TEST(CommandRegistryTest, RunsHandlerWithArgumentsAfterTheName)
{
    OrderBook book;
    Inventory stock;
    AppContext ctx{book, stock};
    CommandRegistry registry;
    ASSERT_TRUE(registry.add("echo", "echo <words>", echoArgs));

    EXPECT_EQ(registry.run(ctx, "  echo  a   b "), "[a][b]");
    EXPECT_EQ(registry.run(ctx, "echo"), "");
}

TEST(CommandRegistryTest, RejectsDuplicateAndEmptyNames)
{
    CommandRegistry registry;
    EXPECT_TRUE(registry.add("echo", "echo", echoArgs));
    EXPECT_FALSE(registry.add("echo", "echo again", echoArgs));
    EXPECT_FALSE(registry.add("", "nameless", echoArgs));
    EXPECT_FALSE(registry.add("nohandler", "nohandler", CommandHandler()));
    EXPECT_TRUE(registry.has("echo"));
    EXPECT_FALSE(registry.has("nohandler"));
    EXPECT_EQ(registry.usage(), "echo");
}

TEST(CommandRegistryTest, UnknownOrBlankInputListsEveryCommand)
{
    OrderBook book;
    Inventory stock;
    AppContext ctx{book, stock};
    CommandRegistry registry;
    registry.add("echo", "echo <words>", echoArgs);
    registry.add("ping", "ping", echoArgs);

    EXPECT_EQ(registry.run(ctx, "teleport"), "Unknown command. Use: echo <words> | ping");
    EXPECT_EQ(registry.run(ctx, ""), "Unknown command. Use: echo <words> | ping");
    // Command names are matched exactly.
    EXPECT_EQ(registry.run(ctx, "ECHO hi"), "Unknown command. Use: echo <words> | ping");
}

TEST(CommandRegistryTest, AllOrderCommandsAreRegistered)
{
    CommandRegistry registry;
    registerAllCommands(registry);

    for (const std::string name : {"order", "fulfill", "ship", "deliver", "cancel", "status"}) {
        EXPECT_TRUE(registry.has(name)) << name;
    }
}

TEST(CommandRegistryTest, ParsePositiveInt)
{
    int value = 0;
    EXPECT_TRUE(parsePositiveInt("1", value));
    EXPECT_EQ(value, 1);
    EXPECT_TRUE(parsePositiveInt("999999999", value));
    EXPECT_EQ(value, 999999999);

    value = 5;
    for (const std::string bad : {"", "0", "-1", "+1", "1.5", "abc", "3abc", "1000000000"}) {
        EXPECT_FALSE(parsePositiveInt(bad, value)) << bad;
    }
    EXPECT_EQ(value, 5);  // unchanged on failure
}
