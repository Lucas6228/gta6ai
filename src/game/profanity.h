#pragma once

#include <string>

namespace g6 {

bool isProfaneText(const std::string& raw);
std::string sanitizeName(const std::string& raw, const std::string& fallback = "PLAYER");
std::string sanitizeChat(const std::string& raw);
std::string maskName(const std::string& s);

}  // namespace g6
