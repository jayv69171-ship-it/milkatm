#include "order_service.hpp"
#include "auth_service.hpp"
#include "json_helpers.hpp"
#include "security.hpp"
#include <cmath>
#include <vector>

bool OrderService::isAllowedQuantity(double qty) {
    static const double kAllowed[] = {0.5, 1.0, 1.5, 2.0, 3.0, 5.0};
    for (double a : kAllowed) {
        if (std::fabs(qty - a) < 1e-6) return true;
    }
    return false;
}

double OrderService::queryTodayPurchased(DbConnection& conn, int customerId) const {
    auto row = conn.prepare(
        "SELECT COALESCE(SUM(quantity_liters), 0.00) AS used_liters "
        "FROM transactions "
        "WHERE customer_id = ? AND purchase_date = CURDATE() AND payment_status = 'SUCCESS'")
        .bindInt(customerId)
        .queryOne();
    return row.has_value() ? json_helpers::round2(row->dbl("used_liters")) : 0.0;
}

nlohmann::json OrderService::getCustomerDailySummary(int customerId) {
    auto conn = pool_.acquire();
    auto cust = conn->prepare(
        "SELECT id, customer_code, full_name, mobile_number, is_active FROM customers WHERE id = ?")
        .bindInt(customerId)
        .queryOne();
    if (!cust.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Customer not found.");
    }
    double usedToday = queryTodayPurchased(*conn, customerId);
    double dailyLimit = 5.00;
    double remaining = json_helpers::round2(std::max(0.0, dailyLimit - usedToday));

    return {
        {"customer_id", cust->integer("id")},
        {"customer_code", cust->str("customer_code")},
        {"full_name", cust->str("full_name")},
        {"mobile_number", cust->str("mobile_number")},
        {"today_purchased_liters", usedToday},
        {"daily_limit_liters", dailyLimit},
        {"remaining_daily_limit", remaining}
    };
}

nlohmann::json OrderService::previewOrder(int customerId, double rawQty) {
    double qty = json_helpers::round2(rawQty);
    if (!isAllowedQuantity(qty)) {
        throw ServiceError(400, "INVALID_QUANTITY",
                           "Please select a valid ATM quantity: 0.5, 1, 1.5, 2, 3, or 5 liters.");
    }

    auto conn = pool_.acquire();
    auto cust = conn->prepare("SELECT is_active FROM customers WHERE id = ?")
                    .bindInt(customerId)
                    .queryOne();
    if (!cust.has_value() || !cust->boolean("is_active")) {
        throw ServiceError(403, "ACCOUNT_INACTIVE", "Customer account is inactive.");
    }

    auto invRow = conn->prepare(
        "SELECT milk_name, current_stock_liters, max_capacity_liters, price_per_liter, daily_limit_liters "
        "FROM milk_inventory WHERE id = 1")
        .queryOne();
    if (!invRow.has_value()) {
        throw ServiceError(500, "INVENTORY_MISSING", "Milk inventory missing.");
    }

    double stock = json_helpers::round2(invRow->dbl("current_stock_liters"));
    double price = json_helpers::round2(invRow->dbl("price_per_liter"));
    double dailyLimit = json_helpers::round2(invRow->dbl("daily_limit_liters", 5.0));
    double usedToday = queryTodayPurchased(*conn, customerId);
    double remainingLimit = json_helpers::round2(std::max(0.0, dailyLimit - usedToday));
    double totalAmount = json_helpers::round2(qty * price);

    bool allowed = true;
    std::string reason;
    if (stock + 1e-6 < qty) {
        allowed = false;
        reason = "Insufficient tank stock. Available: " + json_helpers::formatDecimal(stock) + " L.";
    } else if (usedToday + qty > dailyLimit + 1e-6) {
        allowed = false;
        reason = "Exceeds daily 5.00 L limit. Remaining today: " +
                 json_helpers::formatDecimal(remainingLimit) + " L.";
    }

    return {
        {"allowed", allowed},
        {"reason", reason},
        {"milk_name", invRow->str("milk_name")},
        {"quantity_liters", qty},
        {"price_per_liter", price},
        {"total_amount", totalAmount},
        {"current_stock_liters", stock},
        {"today_purchased_liters", usedToday},
        {"daily_limit_liters", dailyLimit},
        {"remaining_daily_limit", remainingLimit}
    };
}

nlohmann::json OrderService::buildReceiptJson(const DbRow& r) const {
    return {
        {"application_name", "Smart Milk ATM Management System"},
        {"transaction_uid", r.str("transaction_uid")},
        {"customer_id", r.integer("customer_id")},
        {"customer_code", r.str("customer_code")},
        {"customer_name", r.str("customer_name")},
        {"mobile_number", r.str("mobile_number")},
        {"milk_name", r.str("milk_name", "Fresh Pure Cow Milk")},
        {"quantity_liters", json_helpers::round2(r.dbl("quantity_liters"))},
        {"price_per_liter", json_helpers::round2(r.dbl("price_per_liter"))},
        {"total_amount", json_helpers::round2(r.dbl("total_amount"))},
        {"payment_method", r.str("payment_method")},
        {"payment_status", r.str("payment_status")},
        {"dispense_status", r.str("dispense_status")},
        {"payment_reference", r.str("payment_reference")},
        {"cash_tendered", r.isNull("cash_tendered") ? nlohmann::json(nullptr) : nlohmann::json(json_helpers::round2(r.dbl("cash_tendered")))},
        {"change_returned", r.isNull("change_returned") ? nlohmann::json(nullptr) : nlohmann::json(json_helpers::round2(r.dbl("change_returned")))},
        {"upi_vpa", r.str("upi_vpa")},
        {"is_demo_payment", r.boolean("is_demo", true)},
        {"failure_reason", r.str("failure_reason")},
        {"purchase_date", r.str("purchase_date")},
        {"created_at", r.str("created_at")}
    };
}

nlohmann::json OrderService::processPurchase(int customerId,
                                             double rawQty,
                                             const std::string& rawMethod,
                                             const std::string& rawOutcome,
                                             double rawCashTendered,
                                             const std::string& rawUpiVpa,
                                             const std::string& rawIdempKey) {
    double qty = json_helpers::round2(rawQty);
    std::string method = security::trim(rawMethod);
    std::string outcome = security::trim(rawOutcome);
    std::string idempKey = security::trim(rawIdempKey);
    std::string upiVpa = security::trim(rawUpiVpa);

    if (idempKey.empty() || idempKey.size() > 64) {
        throw ServiceError(400, "INVALID_IDEMPOTENCY_KEY", "A valid idempotency_key is required.");
    }
    if (!isAllowedQuantity(qty)) {
        throw ServiceError(400, "INVALID_QUANTITY",
                           "Quantity must be one of: 0.5, 1, 1.5, 2, 3, or 5 liters.");
    }
    if (method != "CASH" && method != "UPI") {
        throw ServiceError(400, "INVALID_PAYMENT_METHOD", "Payment method must be CASH or UPI.");
    }
    if (outcome != "SUCCESS" && outcome != "FAILED" && outcome != "CANCELLED") {
        throw ServiceError(400, "INVALID_PAYMENT_OUTCOME", "Simulated outcome must be SUCCESS, FAILED, or CANCELLED.");
    }
    if (upiVpa.size() > 100) {
        throw ServiceError(400, "INVALID_UPI_VPA", "UPI ID cannot exceed 100 characters.");
    }

    auto conn = pool_.acquire();
    TransactionGuard tx(*conn);

    // 1. Idempotency check (Rule 7: prevent duplicate transactions from repeated requests)
    auto existingTxn = conn->prepare(
        "SELECT t.id, t.transaction_uid, t.customer_id, c.customer_code, c.full_name AS customer_name, "
        "c.mobile_number, 'Fresh Pure Cow Milk' AS milk_name, t.quantity_liters, t.price_per_liter, "
        "t.total_amount, t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference, p.cash_tendered, p.change_returned, p.upi_vpa, p.is_demo, p.failure_reason "
        "FROM transactions t "
        "JOIN customers c ON t.customer_id = c.id "
        "LEFT JOIN payments p ON p.transaction_id = t.id "
        "WHERE t.idempotency_key = ? FOR UPDATE")
        .bindString(idempKey)
        .queryOne();

    if (existingTxn.has_value()) {
        if (existingTxn->integer("customer_id") != customerId) {
            throw ServiceError(409, "IDEMPOTENCY_CONFLICT", "Idempotency key belongs to a different customer.");
        }
        tx.commit();
        auto inv = milkService_.getStatusJson();
        auto daily = getCustomerDailySummary(customerId);
        return {
            {"idempotent_replay", true},
            {"receipt", buildReceiptJson(*existingTxn)},
            {"tank", inv},
            {"daily_summary", daily}
        };
    }

    // 2. Consistent lock ordering: milk_inventory first, then customer row
    auto invRow = conn->prepare(
        "SELECT milk_name, current_stock_liters, max_capacity_liters, price_per_liter, daily_limit_liters "
        "FROM milk_inventory WHERE id = 1 FOR UPDATE")
        .queryOne();
    if (!invRow.has_value()) {
        throw ServiceError(500, "INVENTORY_MISSING", "Milk inventory row not found.");
    }

    auto custRow = conn->prepare(
        "SELECT id, customer_code, full_name, mobile_number, is_active "
        "FROM customers WHERE id = ? FOR UPDATE")
        .bindInt(customerId)
        .queryOne();
    if (!custRow.has_value()) {
        throw ServiceError(404, "CUSTOMER_NOT_FOUND", "Customer not found.");
    }
    if (!custRow->boolean("is_active")) {
        throw ServiceError(403, "ACCOUNT_DEACTIVATED", "Your account has been deactivated.");
    }

    double stockBefore = json_helpers::round2(invRow->dbl("current_stock_liters"));
    double price = json_helpers::round2(invRow->dbl("price_per_liter"));
    double dailyLimit = json_helpers::round2(invRow->dbl("daily_limit_liters", 5.0));
    double usedToday = queryTodayPurchased(*conn, customerId);
    double remainingLimit = json_helpers::round2(std::max(0.0, dailyLimit - usedToday));

    // Rule 5: Never allow customers to purchase more milk than currently available
    if (stockBefore + 1e-6 < qty) {
        throw ServiceError(409, "INSUFFICIENT_STOCK",
                           "Insufficient milk in tank. Available stock: " +
                           json_helpers::formatDecimal(stockBefore) + " L.");
    }

    // Rule 1: Maximum 5 liters per calendar day
    if (usedToday + qty > dailyLimit + 1e-6) {
        throw ServiceError(409, "DAILY_LIMIT_EXCEEDED",
                           "Daily limit of 5.00 L exceeded. Remaining limit today: " +
                           json_helpers::formatDecimal(remainingLimit) + " L.");
    }

    // Rule 6: Calculate amount strictly on backend using current price_per_liter
    double totalAmount = json_helpers::round2(qty * price);

    double cashTendered = json_helpers::round2(rawCashTendered);
    double changeReturned = 0.0;
    if (method == "CASH" && outcome == "SUCCESS") {
        if (cashTendered <= 0.0) {
            cashTendered = totalAmount;
        }
        if (cashTendered + 1e-6 < totalAmount) {
            throw ServiceError(400, "INSUFFICIENT_CASH",
                               "Cash tendered must be at least " + json_helpers::formatDecimal(totalAmount));
        }
        changeReturned = json_helpers::round2(cashTendered - totalAmount);
    }

    std::string txnUid = security::generateUid("TXN");
    std::string payRef = security::generateUid(method == "UPI" ? "DEMO-UPI" : "DEMO-CASH");
    std::string dispenseStatus = (outcome == "SUCCESS") ? "DISPENSING" : "ABORTED";
    std::string failureReason;
    if (outcome == "FAILED") {
        failureReason = (method == "UPI") ? "Simulated UPI payment declined (DEMO)" : "Simulated cash validator failure (DEMO)";
    } else if (outcome == "CANCELLED") {
        failureReason = "Payment cancelled by customer (DEMO)";
    }

    auto txnStmt = conn->prepare(
        "INSERT INTO transactions "
        "(transaction_uid, customer_id, quantity_liters, price_per_liter, total_amount, "
        "payment_method, payment_status, dispense_status, idempotency_key, purchase_date) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, CURDATE())");
    txnStmt.bindString(txnUid)
        .bindInt(customerId)
        .bindDecimal(qty)
        .bindDecimal(price)
        .bindDecimal(totalAmount)
        .bindString(method)
        .bindString(outcome)
        .bindString(dispenseStatus)
        .bindString(idempKey);
    txnStmt.execute();
    long long txnId = static_cast<long long>(txnStmt.lastInsertId());

    auto payStmt = conn->prepare(
        "INSERT INTO payments "
        "(transaction_id, payment_reference, payment_method, amount, cash_tendered, change_returned, "
        "upi_vpa, status, is_demo, failure_reason, paid_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 1, ?, " +
        std::string(outcome == "SUCCESS" ? "NOW()" : "NULL") + ")");
    payStmt.bindInt(txnId)
        .bindString(payRef)
        .bindString(method)
        .bindDecimal(totalAmount);
    if (method == "CASH" && outcome == "SUCCESS") {
        payStmt.bindDecimal(cashTendered).bindDecimal(changeReturned);
    } else {
        payStmt.bindNull().bindNull();
    }
    if (method == "UPI" && !upiVpa.empty()) payStmt.bindString(upiVpa); else payStmt.bindNull();
    payStmt.bindString(outcome);
    if (failureReason.empty()) payStmt.bindNull(); else payStmt.bindString(failureReason);
    payStmt.execute();

    // Rule 5 & 7: Deduct tank stock ONLY when payment succeeds!
    if (outcome == "SUCCESS") {
        double stockAfter = json_helpers::round2(stockBefore - qty);
        conn->prepare("UPDATE milk_inventory SET current_stock_liters = ? WHERE id = 1")
            .bindDecimal(stockAfter)
            .execute();

        std::string note = "Customer " + custRow->str("customer_code") + " purchased " +
                           json_helpers::formatDecimal(qty) + " L (" + txnUid + ")";
        conn->prepare(
            "INSERT INTO stock_history "
            "(event_type, quantity_change_liters, stock_before_liters, stock_after_liters, price_per_liter, transaction_id, notes) "
            "VALUES ('PURCHASE', ?, ?, ?, ?, ?, ?)")
            .bindDecimal(-qty)
            .bindDecimal(stockBefore)
            .bindDecimal(stockAfter)
            .bindDecimal(price)
            .bindInt(txnId)
            .bindString(note.substr(0, 255))
            .execute();
    }

    auto savedRow = conn->prepare(
        "SELECT t.id, t.transaction_uid, t.customer_id, c.customer_code, c.full_name AS customer_name, "
        "c.mobile_number, 'Fresh Pure Cow Milk' AS milk_name, t.quantity_liters, t.price_per_liter, "
        "t.total_amount, t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference, p.cash_tendered, p.change_returned, p.upi_vpa, p.is_demo, p.failure_reason "
        "FROM transactions t "
        "JOIN customers c ON t.customer_id = c.id "
        "JOIN payments p ON p.transaction_id = t.id "
        "WHERE t.id = ?")
        .bindInt(txnId)
        .queryOne();

    tx.commit();

    return {
        {"idempotent_replay", false},
        {"receipt", buildReceiptJson(*savedRow)},
        {"tank", milkService_.getStatusJson()},
        {"daily_summary", getCustomerDailySummary(customerId)}
    };
}

nlohmann::json OrderService::completeDispense(int customerId, const std::string& transactionUid) {
    auto conn = pool_.acquire();
    auto row = conn->prepare(
        "SELECT id, payment_status, dispense_status FROM transactions "
        "WHERE transaction_uid = ? AND customer_id = ?")
        .bindString(transactionUid)
        .bindInt(customerId)
        .queryOne();

    if (!row.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Transaction not found.");
    }
    if (row->str("payment_status") != "SUCCESS") {
        throw ServiceError(400, "PAYMENT_NOT_SUCCESS", "Cannot dispense an unpaid or failed transaction.");
    }

    conn->prepare("UPDATE transactions SET dispense_status = 'COMPLETED' WHERE id = ?")
        .bindInt(row->integer("id"))
        .execute();

    return {
        {"transaction_uid", transactionUid},
        {"dispense_status", "COMPLETED"}
    };
}

nlohmann::json OrderService::getCustomerDashboard(int customerId) {
    auto conn = pool_.acquire();
    auto cust = conn->prepare(
        "SELECT id, customer_code, full_name, mobile_number, email, address, is_active, created_at "
        "FROM customers WHERE id = ?")
        .bindInt(customerId)
        .queryOne();
    if (!cust.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Customer not found.");
    }

    double usedToday = queryTodayPurchased(*conn, customerId);
    auto tank = milkService_.getStatusJson();
    double dailyLimit = tank["daily_limit_liters"].get<double>();
    double remainingLimit = json_helpers::round2(std::max(0.0, dailyLimit - usedToday));

    auto statsRow = conn->prepare(
        "SELECT COUNT(*) AS total_orders, "
        "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN quantity_liters ELSE 0 END), 0.00) AS total_liters, "
        "COALESCE(SUM(CASE WHEN payment_status = 'SUCCESS' THEN total_amount ELSE 0 END), 0.00) AS total_spent "
        "FROM transactions WHERE customer_id = ?")
        .bindInt(customerId)
        .queryOne();

    return {
        {"customer", {
            {"id", cust->integer("id")},
            {"customer_code", cust->str("customer_code")},
            {"full_name", cust->str("full_name")},
            {"mobile_number", cust->str("mobile_number")},
            {"email", cust->str("email")},
            {"address", cust->str("address")},
            {"created_at", cust->str("created_at")}
        }},
        {"today_purchased_liters", usedToday},
        {"daily_limit_liters", dailyLimit},
        {"remaining_daily_limit", remainingLimit},
        {"current_milk_price", tank["price_per_liter"]},
        {"available_stock_liters", tank["current_stock_liters"]},
        {"max_capacity_liters", tank["max_capacity_liters"]},
        {"low_stock_alert", tank["low_stock_alert"]},
        {"tank_empty_alert", tank["tank_empty_alert"]},
        {"total_orders", statsRow ? statsRow->integer("total_orders") : 0},
        {"lifetime_liters", statsRow ? json_helpers::round2(statsRow->dbl("total_liters")) : 0.0},
        {"lifetime_spent", statsRow ? json_helpers::round2(statsRow->dbl("total_spent")) : 0.0}
    };
}

nlohmann::json OrderService::getCustomerTransactions(int customerId,
                                                     const std::string& dateFilter,
                                                     const std::string& statusFilter) {
    auto conn = pool_.acquire();
    std::string sql =
        "SELECT t.transaction_uid, t.customer_id, c.customer_code, c.full_name AS customer_name, "
        "c.mobile_number, 'Fresh Pure Cow Milk' AS milk_name, t.quantity_liters, t.price_per_liter, "
        "t.total_amount, t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference, p.cash_tendered, p.change_returned, p.upi_vpa, p.is_demo, p.failure_reason "
        "FROM transactions t "
        "JOIN customers c ON t.customer_id = c.id "
        "LEFT JOIN payments p ON p.transaction_id = t.id "
        "WHERE t.customer_id = ? ";

    std::vector<std::string> strParams;
    if (!dateFilter.empty()) {
        sql += "AND t.purchase_date = ? ";
        strParams.push_back(dateFilter);
    }
    if (!statusFilter.empty() && statusFilter != "ALL") {
        sql += "AND t.payment_status = ? ";
        strParams.push_back(statusFilter);
    }
    sql += "ORDER BY t.id DESC LIMIT 200";

    auto stmt = conn->prepare(sql);
    stmt.bindInt(customerId);
    for (const auto& p : strParams) stmt.bindString(p);

    auto rows = stmt.query();
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& r : rows) {
        arr.push_back(buildReceiptJson(r));
    }
    return arr;
}

nlohmann::json OrderService::getCustomerReceipt(int customerId, const std::string& transactionUid) {
    auto conn = pool_.acquire();
    auto row = conn->prepare(
        "SELECT t.transaction_uid, t.customer_id, c.customer_code, c.full_name AS customer_name, "
        "c.mobile_number, 'Fresh Pure Cow Milk' AS milk_name, t.quantity_liters, t.price_per_liter, "
        "t.total_amount, t.payment_method, t.payment_status, t.dispense_status, t.purchase_date, t.created_at, "
        "p.payment_reference, p.cash_tendered, p.change_returned, p.upi_vpa, p.is_demo, p.failure_reason "
        "FROM transactions t "
        "JOIN customers c ON t.customer_id = c.id "
        "LEFT JOIN payments p ON p.transaction_id = t.id "
        "WHERE t.transaction_uid = ? AND t.customer_id = ?")
        .bindString(transactionUid)
        .bindInt(customerId)
        .queryOne();

    if (!row.has_value()) {
        throw ServiceError(404, "RECEIPT_NOT_FOUND", "Receipt not found for your account.");
    }
    return buildReceiptJson(*row);
}
