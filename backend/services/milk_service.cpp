#include "milk_service.hpp"
#include "auth_service.hpp"
#include "json_helpers.hpp"
#include "security.hpp"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

MilkInventory MilkService::readInventoryRow(const DbRow& row) const {
    MilkInventory inv;
    inv.id = static_cast<int>(row.integer("id", 1));
    inv.milkName = row.str("milk_name", "Fresh Pure Cow Milk");
    inv.currentStockLiters = json_helpers::round2(row.dbl("current_stock_liters"));
    inv.maxCapacityLiters = json_helpers::round2(row.dbl("max_capacity_liters", 200.0));
    inv.lowStockThreshold = json_helpers::round2(row.dbl("low_stock_threshold", 20.0));
    inv.pricePerLiter = json_helpers::round2(row.dbl("price_per_liter", 60.0));
    inv.dailyLimitLiters = json_helpers::round2(row.dbl("daily_limit_liters", 5.0));
    inv.updatedAt = row.str("updated_at");
    return inv;
}

MilkInventory MilkService::getInventory() {
    auto conn = pool_.acquire();
    auto row = conn->prepare(
        "SELECT id, milk_name, current_stock_liters, max_capacity_liters, "
        "low_stock_threshold, price_per_liter, daily_limit_liters, updated_at "
        "FROM milk_inventory WHERE id = 1")
        .queryOne();
    if (!row.has_value()) {
        throw ServiceError(500, "INVENTORY_MISSING", "Milk inventory configuration not initialized.");
    }
    return readInventoryRow(*row);
}

nlohmann::json MilkService::getStatusJson() {
    MilkInventory inv = getInventory();
    bool lowStock = inv.currentStockLiters <= inv.lowStockThreshold + 1e-6;
    bool tankEmpty = inv.currentStockLiters <= 0.0001;
    bool isAvailable = inv.currentStockLiters >= 0.50 - 1e-6;

    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &t);
#else
    localtime_r(&t, &tmBuf);
#endif
    std::ostringstream timeOss;
    timeOss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");

    return {
        {"milk_name", inv.milkName},
        {"current_stock_liters", inv.currentStockLiters},
        {"max_capacity_liters", inv.maxCapacityLiters},
        {"low_stock_threshold", inv.lowStockThreshold},
        {"price_per_liter", inv.pricePerLiter},
        {"daily_limit_liters", inv.dailyLimitLiters},
        {"low_stock_alert", lowStock},
        {"tank_empty_alert", tankEmpty},
        {"is_available", isAvailable},
        {"updated_at", inv.updatedAt},
        {"server_time", timeOss.str()}
    };
}

nlohmann::json MilkService::refillTank(int adminId, double refillLiters, const std::string& rawNotes) {
    double amount = json_helpers::round2(refillLiters);
    std::string notes = security::trim(rawNotes);

    auto conn = pool_.acquire();
    TransactionGuard tx(*conn);

    auto row = conn->prepare(
        "SELECT id, milk_name, current_stock_liters, max_capacity_liters, "
        "low_stock_threshold, price_per_liter, daily_limit_liters, updated_at "
        "FROM milk_inventory WHERE id = 1 FOR UPDATE")
        .queryOne();
    if (!row.has_value()) {
        throw ServiceError(500, "INVENTORY_MISSING", "Milk inventory row missing.");
    }

    MilkInventory inv = readInventoryRow(*row);

    if (amount <= 0.0 || amount > 1000.0) {
        std::string reason = "Rejected invalid refill (" + json_helpers::formatDecimal(amount) + " L): quantity must be positive.";
        conn->prepare(
            "INSERT INTO stock_history (event_type, quantity_change_liters, stock_before_liters, stock_after_liters, price_per_liter, admin_id, notes) "
            "VALUES ('INVALID_REFILL_ATTEMPT', ?, ?, ?, ?, ?, ?)")
            .bindDecimal(amount)
            .bindDecimal(inv.currentStockLiters)
            .bindDecimal(inv.currentStockLiters)
            .bindDecimal(inv.pricePerLiter)
            .bindInt(adminId)
            .bindString(reason.substr(0, 255))
            .execute();
        tx.commit();
        throw ServiceError(400, "INVALID_REFILL", "Refill quantity must be greater than 0 liters.");
    }

    double newStock = json_helpers::round2(inv.currentStockLiters + amount);
    if (newStock > inv.maxCapacityLiters + 1e-6) {
        double maxAllowed = json_helpers::round2(inv.maxCapacityLiters - inv.currentStockLiters);
        std::string reason = "Rejected refill of " + json_helpers::formatDecimal(amount) +
                             " L: exceeds 200.00 L tank capacity (max addable: " +
                             json_helpers::formatDecimal(maxAllowed) + " L).";
        conn->prepare(
            "INSERT INTO stock_history (event_type, quantity_change_liters, stock_before_liters, stock_after_liters, price_per_liter, admin_id, notes) "
            "VALUES ('INVALID_REFILL_ATTEMPT', ?, ?, ?, ?, ?, ?)")
            .bindDecimal(amount)
            .bindDecimal(inv.currentStockLiters)
            .bindDecimal(inv.currentStockLiters)
            .bindDecimal(inv.pricePerLiter)
            .bindInt(adminId)
            .bindString(reason.substr(0, 255))
            .execute();
        tx.commit();
        throw ServiceError(400, "TANK_CAPACITY_EXCEEDED", reason);
    }

    conn->prepare("UPDATE milk_inventory SET current_stock_liters = ? WHERE id = 1")
        .bindDecimal(newStock)
        .execute();

    std::string logNote = notes.empty()
        ? ("Admin refilled " + json_helpers::formatDecimal(amount) + " L")
        : notes.substr(0, 255);

    conn->prepare(
        "INSERT INTO stock_history (event_type, quantity_change_liters, stock_before_liters, stock_after_liters, price_per_liter, admin_id, notes) "
        "VALUES ('REFILL', ?, ?, ?, ?, ?, ?)")
        .bindDecimal(amount)
        .bindDecimal(inv.currentStockLiters)
        .bindDecimal(newStock)
        .bindDecimal(inv.pricePerLiter)
        .bindInt(adminId)
        .bindString(logNote)
        .execute();

    tx.commit();
    return getStatusJson();
}

nlohmann::json MilkService::updatePrice(int adminId, double newPricePerLiter, const std::string& rawNotes) {
    double newPrice = json_helpers::round2(newPricePerLiter);
    std::string notes = security::trim(rawNotes);

    if (newPrice <= 0.0 || newPrice > 10000.0) {
        throw ServiceError(400, "INVALID_PRICE", "Milk price per liter must be greater than 0 and at most 10000.");
    }

    auto conn = pool_.acquire();
    TransactionGuard tx(*conn);

    auto row = conn->prepare(
        "SELECT id, milk_name, current_stock_liters, max_capacity_liters, "
        "low_stock_threshold, price_per_liter, daily_limit_liters, updated_at "
        "FROM milk_inventory WHERE id = 1 FOR UPDATE")
        .queryOne();
    if (!row.has_value()) {
        throw ServiceError(500, "INVENTORY_MISSING", "Milk inventory row missing.");
    }

    MilkInventory inv = readInventoryRow(*row);
    conn->prepare("UPDATE milk_inventory SET price_per_liter = ? WHERE id = 1")
        .bindDecimal(newPrice)
        .execute();

    std::string logNote = notes.empty()
        ? ("Price updated from " + json_helpers::formatDecimal(inv.pricePerLiter) +
           " to " + json_helpers::formatDecimal(newPrice) + " per liter")
        : notes.substr(0, 255);

    conn->prepare(
        "INSERT INTO stock_history (event_type, quantity_change_liters, stock_before_liters, stock_after_liters, price_per_liter, admin_id, notes) "
        "VALUES ('PRICE_UPDATE', 0.00, ?, ?, ?, ?, ?)")
        .bindDecimal(inv.currentStockLiters)
        .bindDecimal(inv.currentStockLiters)
        .bindDecimal(newPrice)
        .bindInt(adminId)
        .bindString(logNote)
        .execute();

    tx.commit();
    return getStatusJson();
}

nlohmann::json MilkService::getStockHistory(int limit) {
    if (limit <= 0 || limit > 200) limit = 50;
    auto conn = pool_.acquire();
    auto rows = conn->prepare(
        "SELECT sh.id, sh.event_type, sh.quantity_change_liters, sh.stock_before_liters, "
        "sh.stock_after_liters, sh.price_per_liter, sh.notes, sh.created_at, "
        "a.username AS admin_username, t.transaction_uid "
        "FROM stock_history sh "
        "LEFT JOIN admins a ON sh.admin_id = a.admin_id "
        "LEFT JOIN transactions t ON sh.transaction_id = t.id "
        "ORDER BY sh.id DESC LIMIT ?")
        .bindInt(limit)
        .query();

    nlohmann::json list = nlohmann::json::array();
    for (const auto& r : rows) {
        list.push_back({
            {"id", r.integer("id")},
            {"event_type", r.str("event_type")},
            {"quantity_change_liters", r.dbl("quantity_change_liters")},
            {"stock_before_liters", r.dbl("stock_before_liters")},
            {"stock_after_liters", r.dbl("stock_after_liters")},
            {"price_per_liter", r.dbl("price_per_liter")},
            {"notes", r.str("notes")},
            {"admin_username", r.str("admin_username")},
            {"transaction_uid", r.str("transaction_uid")},
            {"created_at", r.str("created_at")}
        });
    }
    return list;
}
