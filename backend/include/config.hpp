#pragma once
#include <string>

struct AppConfig {
    std::string dbHost = "127.0.0.1";
    unsigned int dbPort = 3306;
    std::string dbUser = "root";
    std::string dbPass = "";
    std::string dbName = "smart_milk_atm";

    std::string serverHost = "127.0.0.1";
    int serverPort = 8080;
    std::string staticDir = "frontend";

    static AppConfig load(const std::string& explicitEnvPath = "");
};
