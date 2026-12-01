#include "CommandRegistry.h"

#include <cctype>
#include <sstream>
#include <utility>

bool CommandRegistry::add(const std::string& name, const std::string& usage,
                          CommandHandler handler)
{
    if (name.empty() || !handler || has(name)) {
        return false;
    }
    entries_.push_back({name, usage, std::move(handler)});
    return true;
}

bool CommandRegistry::has(const std::string& name) const
{
    for (const Entry& entry : entries_) {
        if (entry.name == name) {
            return true;
        }
    }
    return false;
}

std::string CommandRegistry::run(AppContext& ctx, const std::string& line) const
{
    std::vector<std::string> tokens = splitWhitespace(line);
    if (!tokens.empty()) {
        for (const Entry& entry : entries_) {
            if (entry.name == tokens[0]) {
                std::vector<std::string> args(tokens.begin() + 1, tokens.end());
                return entry.handler(ctx, args);
            }
        }
    }
    return "Unknown command. Use: " + usage();
}

std::string CommandRegistry::usage() const
{
    std::string joined;
    for (const Entry& entry : entries_) {
        if (!joined.empty()) {
            joined += " | ";
        }
        joined += entry.usage;
    }
    return joined;
}

std::vector<std::string> splitWhitespace(const std::string& input)
{
    std::istringstream stream(input);
    std::vector<std::string> tokens;
    std::string token;
    while (stream >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

bool parsePositiveInt(const std::string& text, int& value)
{
    // Nine digits always fit in an int, so std::stoi cannot overflow below.
    if (text.empty() || text.size() > 9) {
        return false;
    }
    for (char c : text) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    int parsed = std::stoi(text);
    if (parsed <= 0) {
        return false;
    }
    value = parsed;
    return true;
}
