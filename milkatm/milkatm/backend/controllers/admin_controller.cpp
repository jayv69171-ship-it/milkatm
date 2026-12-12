#include "admin_controller.hpp"
#include "controller_utils.hpp"
#include "json_helpers.hpp"

namespace {

int parsePositiveInt(const std::string& val, const std::string& fieldName) {
    try {
        int id = std::stoi(val);
        if (id > 0) return id;
    } catch (...) {}
    throw ServiceError(400, "INVALID_PARAMETER", "Invalid " + fieldName + ".");
}

double readNumber(const nlohmann::json& body, const std::string& key, double def = 0.0) {
    if (!body.contains(key) || body[key].is_null()) return def;
    if (body[key].is_number()) return body[key].get<double>();
    if (body[key].is_string()) {
        try { return std::stod(body[key].get<std::string>()); } catch (...) {}
    }
    throw ServiceError(400, "INVALID_NUMBER", "Field '" + key + "' must be a valid number.");
}

} // namespace

void AdminController::registerRoutes(HttpServer& server) {
    server.get("/api/admin/dashboard", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            return HttpResponse::json(200, json_helpers::ok(reports_.getAdminDashboard()));
        });
    });

    server.get("/api/admin/milk", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            int limit = 50;
            if (!req.queryParam("limit").empty()) {
                limit = parsePositiveInt(req.queryParam("limit"), "limit");
            }
            return HttpResponse::json(200, json_helpers::ok({
                {"tank", milk_.getStatusJson()},
                {"history", milk_.getStockHistory(limit)}
            }));
        });
    });

    server.post("/api/admin/milk/refill", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "ADMIN");
            auto body = req.jsonBody();
            double refillLiters = readNumber(body, "refill_liters", 0.0);
            std::string notes = body.value("notes", "");
            return HttpResponse::json(200, json_helpers::ok(
                milk_.refillTank(principal.userId, refillLiters, notes)));
        });
    });

    server.put("/api/admin/milk/price", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "ADMIN");
            auto body = req.jsonBody();
            double newPrice = readNumber(body, "price_per_liter", 0.0);
            std::string notes = body.value("notes", "");
            return HttpResponse::json(200, json_helpers::ok(
                milk_.updatePrice(principal.userId, newPrice, notes)));
        });
    });

    server.get("/api/admin/customers", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            return HttpResponse::json(200, json_helpers::ok(
                reports_.listCustomers(req.queryParam("search"), req.queryParam("status"))));
        });
    });

    server.get("/api/admin/customers/:id", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            int id = parsePositiveInt(req.pathParam("id"), "customer id");
            return HttpResponse::json(200, json_helpers::ok(reports_.getCustomerDetail(id)));
        });
    });

    server.patch("/api/admin/customers/:id/status", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            int id = parsePositiveInt(req.pathParam("id"), "customer id");
            auto body = req.jsonBody();
            if (!body.contains("is_active") || !body["is_active"].is_boolean()) {
                throw ServiceError(400, "INVALID_STATUS", "Field 'is_active' boolean is required.");
            }
            return HttpResponse::json(200, json_helpers::ok(
                reports_.setCustomerStatus(id, body["is_active"].get<bool>())));
        });
    });

    server.get("/api/admin/transactions", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            int custId = 0;
            if (!req.queryParam("customer_id").empty()) {
                custId = parsePositiveInt(req.queryParam("customer_id"), "customer_id");
            }
            return HttpResponse::json(200, json_helpers::ok(
                reports_.listTransactions(
                    req.queryParam("search"),
                    req.queryParam("date"),
                    custId,
                    req.queryParam("status"))));
        });
    });

    server.get("/api/admin/transactions/:uid", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            return HttpResponse::json(200, json_helpers::ok(
                reports_.getTransactionDetail(req.pathParam("uid"))));
        });
    });

    server.get("/api/admin/reports", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            controller_utils::requireRole(req, auth_, "ADMIN");
            return HttpResponse::json(200, json_helpers::ok(
                reports_.getSalesReport(req.queryParam("period", "daily"))));
        });
    });
}
