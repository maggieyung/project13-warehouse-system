#ifndef WEBAUTH_H
#define WEBAUTH_H

#include <string>

// Shared-password check for the web server when it is reachable by others (for example on
// Render). The browser asks for a username and password once and sends them with every
// request in an "Authorization: Basic <base64 of user:password>" header.
//
// True when `authorizationHeader` carries exactly `user` and `password`. An empty password
// never matches. The comparison takes the same time wherever the first wrong character is.
bool basicAuthAllows(const std::string& authorizationHeader, const std::string& user,
                     const std::string& password);

// Decodes standard base64 (with or without '=' padding). False on any other character.
bool decodeBase64(const std::string& text, std::string& out);

#endif
