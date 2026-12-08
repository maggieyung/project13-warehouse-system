#include "WebAuth.h"

#include <cctype>

namespace {

int base64Value(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// True when a and b are equal. Reads every character of the longer one, so the time taken
// does not show how much of a guess was right.
bool sameText(const std::string& a, const std::string& b)
{
    const std::size_t length = a.size() > b.size() ? a.size() : b.size();
    unsigned int difference = a.size() == b.size() ? 0U : 1U;
    for (std::size_t i = 0; i < length; ++i) {
        const unsigned char x = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
        const unsigned char y = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
        difference |= static_cast<unsigned int>(x ^ y);
    }
    return difference == 0;
}

} // namespace

bool decodeBase64(const std::string& text, std::string& out)
{
    out.clear();
    std::string body = text;
    while (!body.empty() && body.back() == '=') {
        body.pop_back();
    }
    if (text.size() - body.size() > 2 || body.size() % 4 == 1) {
        return false;
    }
    unsigned int buffer = 0;
    int bits = 0;
    for (char c : body) {
        const int value = base64Value(c);
        if (value < 0) {
            return false;
        }
        buffer = ((buffer << 6) | static_cast<unsigned int>(value)) & 0xFFFFFFU;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xFFU));
        }
    }
    return true;
}

bool basicAuthAllows(const std::string& authorizationHeader, const std::string& user,
                     const std::string& password)
{
    const std::string scheme = "basic ";
    if (password.empty() || authorizationHeader.size() <= scheme.size()) {
        return false;
    }
    // The scheme name is case-insensitive ("Basic", "basic").
    for (std::size_t i = 0; i < scheme.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(authorizationHeader[i])) != scheme[i]) {
            return false;
        }
    }
    std::string credentials;
    if (!decodeBase64(authorizationHeader.substr(scheme.size()), credentials)) {
        return false;
    }
    return sameText(credentials, user + ":" + password);
}
