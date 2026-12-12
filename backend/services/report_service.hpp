#pragma once
#include "database.hpp"
#include "milk_service.hpp"
#include <nlohmann/json.hpp>
#include <string>

class ReportService {
public:
    ReportService(DatabasePool& pool, MilkService& milkService)
        : pool_(pool), milkService_(milkService) {}

    nlohmann::json getAdminDashboard();
    nlohmann::json listCustomers(const std::string& search, const std::string& statusFilter);
    nlohmann::json getCustomerDetail(int customerId);
    nlohmann::json setCustomerStatus(int customerId, bool isActive);

    nlohmann::json listTransactions(const std::string& search,
                                    const std::string& dateFilter,
                                    int customerIdFilter,
                                    const std::string& statusFilter);
    nlohmann::json getTransactionDetail(const std::string& transactionUid);
    nlohmann::json getSalesReport(const std::string& period);

private:
    DatabasePool& pool_;
    MilkService& milkService_;
};
