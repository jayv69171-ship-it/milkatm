#pragma once
#include "database.hpp"
#include "milk_service.hpp"
#include <nlohmann/json.hpp>
#include <string>

class OrderService {
public:
    OrderService(DatabasePool& pool, MilkService& milkService)
        : pool_(pool), milkService_(milkService) {}

    static bool isAllowedQuantity(double qty);

    nlohmann::json getCustomerDailySummary(int customerId);
    nlohmann::json previewOrder(int customerId, double quantityLiters);

    nlohmann::json processPurchase(int customerId,
                                   double quantityLiters,
                                   const std::string& paymentMethod,
                                   const std::string& simulateOutcome,
                                   double cashTendered,
                                   const std::string& upiVpa,
                                   const std::string& idempotencyKey);

    nlohmann::json completeDispense(int customerId, const std::string& transactionUid);

    nlohmann::json getCustomerDashboard(int customerId);
    nlohmann::json getCustomerTransactions(int customerId,
                                           const std::string& dateFilter,
                                           const std::string& statusFilter);
    nlohmann::json getCustomerReceipt(int customerId, const std::string& transactionUid);

private:
    nlohmann::json buildReceiptJson(const DbRow& row) const;
    double queryTodayPurchased(DbConnection& conn, int customerId) const;

    DatabasePool& pool_;
    MilkService& milkService_;
};
