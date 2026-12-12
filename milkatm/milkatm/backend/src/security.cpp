#include "security.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <vector>

namespace security {

namespace {

constexpr int kPbkdf2Iterations = 100000;
constexpr size_t kSaltLen = 16;
constexpr size_t kKeyLen = 32;

std::string toHex(const unsigned char* data, size_t len) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i) {
        oss << std::setw(2) << static_cast<unsigned int>(data[i]);
    }
    return oss.str();
}

bool fromHex(const std::string& hex, std::vector<unsigned char>& out) {
    if (hex.size() % 2 != 0) return false;
    out.resize(hex.size() / 2);
    for (size_t i = 0; i < out.size(); ++i) {
        unsigned int byteVal = 0;
        std::istringstream iss(hex.substr(i * 2, 2));
        iss >> std::hex >> byteVal;
        if (iss.fail()) return false;
        out[i] = static_cast<unsigned char>(byteVal);
    }
    return true;
}

} // namespace

std::string hashPassword(const std::string& password) {
    unsigned char salt[kSaltLen];
    if (RAND_bytes(salt, sizeof(salt)) != 1) {
        throw std::runtime_error("CSPRNG failure while generating password salt");
    }
    unsigned char dk[kKeyLen];
    if (PKCS5_PBKDF2_HMAC(password.c_str(), static_cast<int>(password.size()),
                          salt, sizeof(salt), kPbkdf2Iterations,
                          EVP_sha256(), sizeof(dk), dk) != 1) {
        throw std::runtime_error("PBKDF2 hashing failed");
    }
    std::ostringstream oss;
    oss << "pbkdf2_sha256$" << kPbkdf2Iterations << "$"
        << toHex(salt, sizeof(salt)) << "$"
        << toHex(dk, sizeof(dk));
    return oss.str();
}

bool verifyPassword(const std::string& password, const std::string& storedHash) {
    // Format: pbkdf2_sha256$<iterations>$<salt_hex>$<hash_hex>
    std::vector<std::string> parts;
    std::stringstream ss(storedHash);
    std::string item;
    while (std::getline(ss, item, '$')) {
        parts.push_back(item);
    }
    if (parts.size() != 4 || parts[0] != "pbkdf2_sha256") {
        return false;
    }

    int iterations = 0;
    try {
        iterations = std::stoi(parts[1]);
    } catch (...) {
        return false;
    }
    if (iterations < 10000 || iterations > 2000000) return false;

    std::vector<unsigned char> salt, expectedDk;
    if (!fromHex(parts[2], salt) || !fromHex(parts[3], expectedDk)) {
        return false;
    }
    if (salt.empty() || expectedDk.empty() || expectedDk.size() > 64) {
        return false;
    }

    std::vector<unsigned char> computedDk(expectedDk.size());
    if (PKCS5_PBKDF2_HMAC(password.c_str(), static_cast<int>(password.size()),
                          salt.data(), static_cast<int>(salt.size()),
                          iterations, EVP_sha256(),
                          static_cast<int>(computedDk.size()), computedDk.data()) != 1) {
        return false;
    }

    return CRYPTO_memcmp(computedDk.data(), expectedDk.data(), expectedDk.size()) == 0;
}

std::string generateRandomToken(size_t numBytes) {
    std::vector<unsigned char> buf(numBytes);
    if (RAND_bytes(buf.data(), static_cast<int>(buf.size())) != 1) {
        throw std::runtime_error("CSPRNG failure generating token");
    }
    return toHex(buf.data(), buf.size());
}

std::string sha256Hex(const std::string& input) {
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hashLen = 0;
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) throw std::runtime_error("EVP_MD_CTX_new failed");

    bool ok = (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1) &&
              (EVP_DigestUpdate(ctx, input.data(), input.size()) == 1) &&
              (EVP_DigestFinal_ex(ctx, hash, &hashLen) == 1);
    EVP_MD_CTX_free(ctx);
    if (!ok) throw std::runtime_error("SHA-256 digest failed");
    return toHex(hash, hashLen);
}

std::string generateUid(const std::string& prefix) {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &t);
#else
    localtime_r(&t, &tmBuf);
#endif
    unsigned char rnd[4];
    RAND_bytes(rnd, sizeof(rnd));
    std::string hexRnd = toHex(rnd, sizeof(rnd));
    std::transform(hexRnd.begin(), hexRnd.end(), hexRnd.begin(), ::toupper);

    std::ostringstream oss;
    oss << prefix << "-"
        << std::put_time(&tmBuf, "%Y%m%d")
        << "-" << hexRnd;
    return oss.str();
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool isValidMobile(const std::string& mobile) {
    if (mobile.size() != 10) return false;
    return std::all_of(mobile.begin(), mobile.end(), [](unsigned char c) {
        return std::isdigit(c) != 0;
    });
}

bool isValidEmail(const std::string& email) {
    if (email.empty()) return true; // optional field
    if (email.size() > 120) return false;
    auto at = email.find('@');
    if (at == std::string::npos || at == 0 || at + 3 >= email.size()) return false;
    auto dot = email.find('.', at + 2);
    if (dot == std::string::npos || dot + 1 >= email.size()) return false;
    for (unsigned char c : email) {
        if (std::isspace(c) || c < 32) return false;
    }
    return true;
}

bool isValidPassword(const std::string& password) {
    return password.size() >= 6 && password.size() <= 100;
}

bool isValidFullName(const std::string& name) {
    if (name.size() < 2 || name.size() > 100) return false;
    for (unsigned char c : name) {
        if (c < 32) return false;
    }
    return true;
}

} // namespace security
