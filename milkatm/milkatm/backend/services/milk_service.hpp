#pragma once
#include "database.hpp"
#include "models.hpp"
#include <nlohmann/json.hpp>
#include <string>

class MilkService {
public:
    explicit MilkService(DatabasePool& pool) : pool_(pool) {}

    MilkInventory getInventory();
    nlohmann::json getStatusJson();

    nlohmann::json refillTank(int adminId, double refillLiters, const std::string& notes);
    nlohmann::json updatePrice(int adminId, double newPricePerLiter, const std::string& notes);
    nlohmann::json getStockHistory(int limit = 50);

private:
    MilkInventory readInventoryRow(const DbRow& row) const;
    DatabasePool& pool_;
};
