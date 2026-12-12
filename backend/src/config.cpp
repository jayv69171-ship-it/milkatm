#include "config.hpp"
#include "security.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

void applyKeyValue(AppConfig& cfg, const std::string& key, const std::string& val) {
    if (key == "DB_HOST") cfg.dbHost = val;
    else if (key == "DB_PORT") {
        try { cfg.dbPort = static_cast<unsigned int>(std::stoul(val)); } catch (...) {}
    }
    else if (key == "DB_USER") cfg.dbUser = val;
    else if (key == "DB_PASS") cfg.dbPass = val;
    else if (key == "DB_NAME") cfg.dbName = val;
    else if (key == "SERVER_HOST") cfg.serverHost = val;
    else if (key == "SERVER_PORT") {
        try { cfg.serverPort = std::stoi(val); } catch (...) {}
    }
    else if (key == "STATIC_DIR") cfg.staticDir = val;
}

void loadEnvFile(AppConfig& cfg, const fs::path& path) {
    std::ifstream in(path);
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        line = security::trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = security::trim(line.substr(0, eq));
        std::string val = security::trim(line.substr(eq + 1));
        if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') ||
                                (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
        }
        applyKeyValue(cfg, key, val);
    }
}

} // namespace

AppConfig AppConfig::load(const std::string& explicitEnvPath) {
    AppConfig cfg;

    if (!explicitEnvPath.empty() && fs::exists(explicitEnvPath)) {
        loadEnvFile(cfg, explicitEnvPath);
    } else {
        const fs::path candidates[] = {
            "config/db.env",
            "backend/config/db.env",
            "../config/db.env",
            "../../config/db.env"
        };
        for (const auto& p : candidates) {
            if (fs::exists(p)) {
                loadEnvFile(cfg, p);
                break;
            }
        }
    }

    const char* envKeys[] = {
        "DB_HOST", "DB_PORT", "DB_USER", "DB_PASS", "DB_NAME",
        "SERVER_HOST", "SERVER_PORT", "STATIC_DIR"
    };
    for (const char* k : envKeys) {
        if (const char* v = std::getenv(k)) {
            applyKeyValue(cfg, k, v);
        }
    }

    if (!fs::exists(cfg.staticDir)) {
        const fs::path staticCandidates[] = {
            "frontend",
            "../frontend",
            "../../frontend"
        };
        for (const auto& p : staticCandidates) {
            if (fs::exists(p) && fs::is_directory(p)) {
                cfg.staticDir = fs::weakly_canonical(p).string();
                break;
            }
        }
    } else {
        cfg.staticDir = fs::weakly_canonical(cfg.staticDir).string();
    }

    return cfg;
}
