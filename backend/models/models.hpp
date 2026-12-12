#pragma once
#include <string>

struct AuthPrincipal {
    int userId = 0;
    std::string role; // "ADMIN" or "CUSTOMER"
    std::string usernameOrCode;
    std::string fullName;
};

struct MilkInventory {
    int id = 1;
    std::string milkName;
    double currentStockLiters = 0.0;
    double maxCapacityLiters = 200.0;
    double lowStockThreshold = 20.0;
    double pricePerLiter = 60.0;
    double dailyLimitLiters = 5.0;
    std::string updatedAt;
};
