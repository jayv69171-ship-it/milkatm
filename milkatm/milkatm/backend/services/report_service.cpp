#include "report_service.hpp"
#include "auth_service.hpp"
#include "json_helpers.hpp"
#include "security.hpp"

nlohmann::json ReportService::getAdminDashboard() {
    auto conn = pool_.acquire();
    auto tank = milkService_.getStatusJson();

    auto custStats = conn->prepare(
        "SELECT COUNT(*) AS total_customers, "
        "COALESCE(SUM(CASE WHEN is_active = 1 THEN 1 ELSE 0 END), 0) AS active_customers "
        "FROM customers")
        .queryOne();

    auto todayStats = conn->prepare(
        "SELECT "
        "COALESCE(SUM(CASE WHEN purchase_date = CURDATE() AND payment_status = 'SUCCESS' THEN quantity_liters ELSE 0 END), 0.00) AS milk_sold_today, "
        "COALESCE(SUM(CASE WHEN purchase_date = CURDATE() AND payment_status = 'SUCCESS' THEN total_amount ELSE 0 END), 0.00) AS revenue_today, "
        "COUNT(*) AS total_transactions, "
        "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN 1 ELSE 0 END), 0) AS successful_transactions, "
        "COALESCE(SUM(CASE WHEN purchase_date = CURDATE() AND payment_status = 'SUCCESS' THEN 1 ELSE 0 END), 0) AS transactions_today "
        "FROM transactions")
        .queryOne();

    auto invalidRefills = conn->prepare(
        "SELECT sh.id, sh.quantity_change_liters, sh.notes, sh.created_at, a.username AS admin_username "
        "FROM stock_history sh "
        "LEFT JOIN admins a ON sh.admin_id = a.admin_id "
        "WHERE sh.event_type = 'INVALID_REFILL_ATTEMPT' "
        "ORDER BY sh.id DESC LIMIT 5")
        .query();

    nlohmann::json invalidArr = nlohmann::json::array();
    for (const auto& r : invalidRefills) {
        invalidArr.push_back({
            {"id", r.integer("id")},
            {"attempted_liters", json_helpers::round2(r.dbl("quantity_change_liters"))},
            {"notes", r.str("notes")},
            {"admin_username", r.str("admin_username")},
            {"created_at", r.str("created_at")}
        });
    }

    return {
        {"kpis", {
            {"total_registered_customers", custStats ? custStats->integer("total_customers") : 0},
            {"active_customers", custStats ? custStats->integer("active_customers") : 0},
            {"milk_sold_today", todayStats ? json_helpers::round2(todayStats->dbl("milk_sold_today")) : 0.0},
            {"remaining_milk_in_tank", tank["current_stock_liters"]},
            {"tank_capacity", tank["max_capacity_liters"]},
            {"total_revenue_today", todayStats ? json_helpers::round2(todayStats->dbl("revenue_today")) : 0.0},
            {"total_transactions", todayStats ? todayStats->integer("total_transactions") : 0},
            {"successful_transactions", todayStats ? todayStats->integer("successful_transactions") : 0},
            {"transactions_today", todayStats ? todayStats->integer("transactions_today") : 0},
            {"current_milk_price", tank["price_per_liter"]}
        }},
        {"tank", tank},
        {"alerts", {
            {"low_stock_alert", tank["low_stock_alert"]},
            {"tank_empty_alert", tank["tank_empty_alert"]},
            {"invalid_refill_attempts", invalidArr}
        }}
    };
}

nlohmann::json ReportService::listCustomers(const std::string& rawSearch, const std::string& statusFilter) {
    std::string search = security::trim(rawSearch);
    auto conn = pool_.acquire();

    std::string sql =
        "SELECT c.id, c.customer_code, c.full_name, c.mobile_number, c.email, c.address, "
        "c.is_active, c.created_at, "
        "COALESCE(SUM(CASE WHEN t.purchase_date = CURDATE() AND t.payment_status = 'SUCCESS' THEN t.quantity_liters ELSE 0 END), 0.00) AS today_liters, "
        "COALESCE(SUM(CASE WHEN t.payment_status = 'SUCCESS' THEN t.quantity_liters ELSE 0 END), 0.00) AS total_liters, "
        "COALESCE(SUM(CASE WHEN t.payment_status = 'SUCCESS' THEN t.total_amount ELSE 0 END), 0.00) AS total_spent, "
        "COALESCE(SUM(CASE WHEN t.payment_status = 'SUCCESS' THEN 1 ELSE 0 END), 0) AS success_orders "
        "FROM customers c "
        "LEFT JOIN transactions t ON t.customer_id = c.id "
        "WHERE 1=1 ";

    std::vector<std::string> params;
    if (!search.empty()) {
        sql += "AND (c.full_name LIKE ? OR c.mobile_number LIKE ? OR c.customer_code LIKE ?) ";
        std::string pat = "%" + search + "%";
        params.push_back(pat);
        params.push_back(pat);
        params.push_back(pat);
    }
    if (statusFilter == "ACTIVE") {
        sql += "AND c.is_active = 1 ";
    } else if (statusFilter == "INACTIVE") {
        sql += "AND c.is_active = 0 ";
    }

    sql += "GROUP BY c.id ORDER BY c.id DESC LIMIT 300";

    auto stmt = conn->prepare(sql);
    for (const auto& p : params) stmt.bindString(p);
    auto rows = stmt.query();

    nlohmann::json arr = nlohmann::json::array();
    for (const auto& r : rows) {
        double todayL = json_helpers::round2(r.dbl("today_liters"));
        arr.push_back({
            {"id", r.integer("id")},
            {"customer_code", r.str("customer_code")},
            {"full_name", r.str("full_name")},
            {"mobile_number", r.str("mobile_number")},
            {"email", r.str("email")},
            {"address", r.str("address")},
            {"is_active", r.boolean("is_active")},
            {"created_at", r.str("created_at")},
            {"today_purchased_liters", todayL},
            {"remaining_daily_limit", json_helpers::round2(std::max(0.0, 5.0 - todayL))},
            {"total_liters", json_helpers::round2(r.dbl("total_liters"))},
            {"total_spent", json_helpers::round2(r.dbl("total_spent"))},
            {"successful_orders", r.integer("success_orders")}
        });
    }
    return arr;
}

nlohmann::json ReportService::getCustomerDetail(int customerId) {
    auto conn = pool_.acquire();
    auto cust = conn->prepare(
        "SELECT id, customer_code, full_name, mobile_number, email, address, is_active, created_at "
        "FROM customers WHERE id = ?")
        .bindInt(customerId)
        .queryOne();
    if (!cust.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Customer not found.");
    }

    auto txns = conn->prepare(
        "SELECT t.transaction_uid, t.quantity_liters, t.price_per_liter, t.total_amount, "
        "t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference "
        "FROM transactions t "
        "LEFT JOIN payments p ON p.transaction_id = t.id "
        "WHERE t.customer_id = ? ORDER BY t.id DESC LIMIT 100")
        .bindInt(customerId)
        .query();

    nlohmann::json history = nlohmann::json::array();
    double todayL = 0.0, totalL = 0.0, totalSpent = 0.0;
    for (const auto& r : txns) {
        history.push_back({
            {"transaction_uid", r.str("transaction_uid")},
            {"quantity_liters", json_helpers::round2(r.dbl("quantity_liters"))},
            {"price_per_liter", json_helpers::round2(r.dbl("price_per_liter"))},
            {"total_amount", json_helpers::round2(r.dbl("total_amount"))},
            {"payment_method", r.str("payment_method")},
            {"payment_status", r.str("payment_status")},
            {"dispense_status", r.str("dispense_status")},
            {"payment_reference", r.str("payment_reference")},
            {"purchase_date", r.str("purchase_date")},
            {"created_at", r.str("created_at")}
        });
    }

    auto agg = conn->prepare(
        "SELECT "
        "COALESCE(SUM(CASE WHEN purchase_date = CURDATE() AND payment_status = 'SUCCESS' THEN quantity_liters ELSE 0 END), 0.00) AS today_l, "
        "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN quantity_liters ELSE 0 END), 0.00) AS total_l, "
        "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN total_amount ELSE 0 END), 0.00) AS total_spent "
        "FROM transactions WHERE customer_id = ?")
        .bindInt(customerId)
        .queryOne();
    if (agg.has_value()) {
        todayL = json_helpers::round2(agg->dbl("today_l"));
        totalL = json_helpers::round2(agg->dbl("total_l"));
        totalSpent = json_helpers::round2(agg->dbl("total_spent"));
    }

    return {
        {"customer", {
            {"id", cust->integer("id")},
            {"customer_code", cust->str("customer_code")},
            {"full_name", cust->str("full_name")},
            {"mobile_number", cust->str("mobile_number")},
            {"email", cust->str("email")},
            {"address", cust->str("address")},
            {"is_active", cust->boolean("is_active")},
            {"created_at", cust->str("created_at")},
            {"today_purchased_liters", todayL},
            {"remaining_daily_limit", json_helpers::round2(std::max(0.0, 5.0 - todayL))},
            {"total_liters", totalL},
            {"total_spent", totalSpent}
        }},
        {"transactions", history}
    };
}

nlohmann::json ReportService::setCustomerStatus(int customerId, bool isActive) {
    auto conn = pool_.acquire();
    TransactionGuard tx(*conn);

    auto cust = conn->prepare("SELECT id FROM customers WHERE id = ?")
                    .bindInt(customerId)
                    .queryOne();
    if (!cust.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Customer not found.");
    }

    conn->prepare("UPDATE customers SET is_active = ? WHERE id = ?")
        .bindInt(isActive ? 1 : 0)
        .bindInt(customerId)
        .execute();

    if (!isActive) {
        // Immediately revoke active sessions for deactivated customer
        conn->prepare("DELETE FROM sessions WHERE user_role = 'CUSTOMER' AND user_id = ?")
            .bindInt(customerId)
            .execute();
    }

    tx.commit();
    return {
        {"customer_id", customerId},
        {"is_active", isActive}
    };
}

nlohmann::json ReportService::listTransactions(const std::string& rawSearch,
                                               const std::string& dateFilter,
                                               int customerIdFilter,
                                               const std::string& statusFilter) {
    std::string search = security::trim(rawSearch);
    auto conn = pool_.acquire();

    std::string sql =
        "SELECT t.transaction_uid, t.customer_id, c.customer_code, c.full_name AS customer_name, "
        "c.mobile_number, t.quantity_liters, t.price_per_liter, t.total_amount, "
        "t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference, p.is_demo, p.failure_reason "
        "FROM transactions t "
        "JOIN customers c ON t.customer_id = c.id "
        "LEFT JOIN payments p ON p.transaction_id = t.id "
        "WHERE 1=1 ";

    enum BindType { STR, INT };
    struct BindVal { BindType type; std::string s; long long i; };
    std::vector<BindVal> binds;

    if (!search.empty()) {
        sql += "AND (t.transaction_uid LIKE ? OR c.full_name LIKE ? OR c.customer_code LIKE ? OR c.mobile_number LIKE ? OR p.payment_reference LIKE ?) ";
        std::string pat = "%" + search + "%";
        for (int k = 0; k < 5; ++k) binds.push_back({STR, pat, 0});
    }
    if (!dateFilter.empty()) {
        sql += "AND t.purchase_date = ? ";
        binds.push_back({STR, dateFilter, 0});
    }
    if (customerIdFilter > 0) {
        sql += "AND t.customer_id = ? ";
        binds.push_back({INT, "", customerIdFilter});
    }
    if (!statusFilter.empty() && statusFilter != "ALL") {
        sql += "AND t.payment_status = ? ";
        binds.push_back({STR, statusFilter, 0});
    }

    sql += "ORDER BY t.id DESC LIMIT 300";

    auto stmt = conn->prepare(sql);
    for (const auto& b : binds) {
        if (b.type == STR) stmt.bindString(b.s);
        else stmt.bindInt(b.i);
    }

    auto rows = stmt.query();
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& r : rows) {
        arr.push_back({
            {"transaction_uid", r.str("transaction_uid")},
            {"customer_id", r.integer("customer_id")},
            {"customer_code", r.str("customer_code")},
            {"customer_name", r.str("customer_name")},
            {"mobile_number", r.str("mobile_number")},
            {"quantity_liters", json_helpers::round2(r.dbl("quantity_liters"))},
            {"price_per_liter", json_helpers::round2(r.dbl("price_per_liter"))},
            {"total_amount", json_helpers::round2(r.dbl("total_amount"))},
            {"payment_method", r.str("payment_method")},
            {"payment_status", r.str("payment_status")},
            {"dispense_status", r.str("dispense_status")},
            {"payment_reference", r.str("payment_reference")},
            {"is_demo_payment", r.boolean("is_demo", true)},
            {"failure_reason", r.str("failure_reason")},
            {"purchase_date", r.str("purchase_date")},
            {"created_at", r.str("created_at")}
        });
    }
    return arr;
}

nlohmann::json ReportService::getTransactionDetail(const std::string& transactionUid) {
    auto conn = pool_.acquire();
    auto r = conn->prepare(
        "SELECT t.transaction_uid, t.customer_id, c.customer_code, c.full_name AS customer_name, "
        "c.mobile_number, 'Fresh Pure Cow Milk' AS milk_name, t.quantity_liters, t.price_per_liter, "
        "t.total_amount, t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference, p.cash_tendered, p.change_returned, p.upi_vpa, p.is_demo, p.failure_reason, p.paid_at "
        "FROM transactions t "
        "JOIN customers c ON t.customer_id = c.id "
        "LEFT JOIN payments p ON p.transaction_id = t.id "
        "WHERE t.transaction_uid = ?")
        .bindString(transactionUid)
        .queryOne();

    if (!r.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Transaction not found.");
    }

    return {
        {"application_name", "Smart Milk ATM Management System"},
        {"transaction_uid", r->str("transaction_uid")},
        {"customer_id", r->integer("customer_id")},
        {"customer_code", r->str("customer_code")},
        {"customer_name", r->str("customer_name")},
        {"mobile_number", r->str("mobile_number")},
        {"milk_name", r->str("milk_name")},
        {"quantity_liters", json_helpers::round2(r->dbl("quantity_liters"))},
        {"price_per_liter", json_helpers::round2(r->dbl("price_per_liter"))},
        {"total_amount", json_helpers::round2(r->dbl("total_amount"))},
        {"payment_method", r->str("payment_method")},
        {"payment_status", r->str("payment_status")},
        {"dispense_status", r->str("dispense_status")},
        {"payment_reference", r->str("payment_reference")},
        {"cash_tendered", r->isNull("cash_tendered") ? nlohmann::json(nullptr) : nlohmann::json(json_helpers::round2(r->dbl("cash_tendered")))},
        {"change_returned", r->isNull("change_returned") ? nlohmann::json(nullptr) : nlohmann::json(json_helpers::round2(r->dbl("change_returned")))},
        {"upi_vpa", r->str("upi_vpa")},
        {"is_demo_payment", r->boolean("is_demo", true)},
        {"failure_reason", r->str("failure_reason")},
        {"paid_at", r->str("paid_at")},
        {"purchase_date", r->str("purchase_date")},
        {"created_at", r->str("created_at")}
    };
}

nlohmann::json ReportService::getSalesReport(const std::string& rawPeriod) {
    std::string period = rawPeriod.empty() ? "daily" : rawPeriod;
    auto conn = pool_.acquire();

    auto summaryFor = [&](const std::string& dateCond) -> nlohmann::json {
        auto row = conn->prepare(
            "SELECT "
            "COUNT(*) AS total_attempts, "
            "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN 1 ELSE 0 END), 0) AS success_count, "
            "COALESCE(SUM(CASE WHEN payment_status = 'FAILED' THEN 1 ELSE 0 END), 0) AS failed_count, "
            "COALESCE(SUM(CASE WHEN payment_status = 'CANCELLED' THEN 1 ELSE 0 END), 0) AS cancelled_count, "
            "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN quantity_liters ELSE 0 END), 0.00) AS total_liters, "
            "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN total_amount ELSE 0 END), 0.00) AS total_revenue, "
            "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' AND payment_method = 'CASH' THEN total_amount ELSE 0 END), 0.00) AS cash_revenue, "
            "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' AND payment_method = 'UPI' THEN total_amount ELSE 0 END), 0.00) AS upi_revenue "
            "FROM transactions WHERE " + dateCond)
            .queryOne();

        return {
            {"total_attempts", row ? row->integer("total_attempts") : 0},
            {"success_count", row ? row->integer("success_count") : 0},
            {"failed_count", row ? row->integer("failed_count") : 0},
            {"cancelled_count", row ? row->integer("cancelled_count") : 0},
            {"total_liters", row ? json_helpers::round2(row->dbl("total_liters")) : 0.0},
            {"total_revenue", row ? json_helpers::round2(row->dbl("total_revenue")) : 0.0},
            {"cash_revenue", row ? json_helpers::round2(row->dbl("cash_revenue")) : 0.0},
            {"upi_revenue", row ? json_helpers::round2(row->dbl("upi_revenue")) : 0.0}
        };
    };

    nlohmann::json dailySummary = summaryFor("purchase_date = CURDATE()");
    nlohmann::json weeklySummary = summaryFor("purchase_date >= DATE_SUB(CURDATE(), INTERVAL 6 DAY)");
    nlohmann::json monthlySummary = summaryFor("YEAR(purchase_date) = YEAR(CURDATE()) AND MONTH(purchase_date) = MONTH(CURDATE())");
    nlohmann::json allTimeSummary = summaryFor("1=1");

    std::string seriesSql;
    if (period == "weekly") {
        seriesSql =
            "SELECT DATE_FORMAT(DATE_SUB(purchase_date, INTERVAL WEEKDAY(purchase_date) DAY), '%Y-%m-%d') AS label, "
            "COUNT(*) AS orders, "
            "COALESCE(SUM(quantity_liters), 0.00) AS liters, "
            "COALESCE(SUM(total_amount), 0.00) AS revenue "
            "FROM transactions "
            "WHERE payment_status = 'SUCCESS' AND purchase_date >= DATE_SUB(CURDATE(), INTERVAL 12 WEEK) "
            "GROUP BY label ORDER BY label ASC";
    } else if (period == "monthly") {
        seriesSql =
            "SELECT DATE_FORMAT(purchase_date, '%Y-%m') AS label, "
            "COUNT(*) AS orders, "
            "COALESCE(SUM(quantity_liters), 0.00) AS liters, "
            "COALESCE(SUM(total_amount), 0.00) AS revenue "
            "FROM transactions "
            "WHERE payment_status = 'SUCCESS' AND purchase_date >= DATE_SUB(CURDATE(), INTERVAL 12 MONTH) "
            "GROUP BY label ORDER BY label ASC";
    } else {
        period = "daily";
        seriesSql =
            "SELECT DATE_FORMAT(purchase_date, '%Y-%m-%d') AS label, "
            "COUNT(*) AS orders, "
            "COALESCE(SUM(quantity_liters), 0.00) AS liters, "
            "COALESCE(SUM(total_amount), 0.00) AS revenue "
            "FROM transactions "
            "WHERE payment_status = 'SUCCESS' AND purchase_date >= DATE_SUB(CURDATE(), INTERVAL 14 DAY) "
            "GROUP BY label ORDER BY label ASC";
    }

    auto seriesRows = conn->prepare(seriesSql).query();
    nlohmann::json series = nlohmann::json::array();
    for (const auto& r : seriesRows) {
        series.push_back({
            {"label", r.str("label")},
            {"orders", r.integer("orders")},
            {"liters", json_helpers::round2(r.dbl("liters"))},
            {"revenue", json_helpers::round2(r.dbl("revenue"))}
        });
    }

    return {
        {"period", period},
        {"daily", dailySummary},
        {"weekly", weeklySummary},
        {"monthly", monthlySummary},
        {"all_time", allTimeSummary},
        {"series", series}
    };
}
