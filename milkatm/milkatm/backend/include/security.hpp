#pragma once
#include <string>

namespace security {

std::string hashPassword(const std::string& password);
bool verifyPassword(const std::string& password, const std::string& storedHash);

std::string generateRandomToken(size_t numBytes = 32);
std::string sha256Hex(const std::string& input);
std::string generateUid(const std::string& prefix);

std::string trim(const std::string& s);
bool isValidMobile(const std::string& mobile);
bool isValidEmail(const std::string& email);
bool isValidPassword(const std::string& password);
bool isValidFullName(const std::string& name);

} // namespace security
