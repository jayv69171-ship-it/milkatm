#include "customer_controller.hpp"
#include "controller_utils.hpp"
#include "json_helpers.hpp"

void CustomerController::registerRoutes(HttpServer& server) {
    server.get("/api/customer/dashboard", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            return HttpResponse::json(200, json_helpers::ok(orders_.getCustomerDashboard(principal.userId)));
        });
    });

    server.get("/api/customer/profile", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            return HttpResponse::json(200, json_helpers::ok(auth_.getCustomerProfile(principal.userId)));
        });
    });

    server.put("/api/customer/profile", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            auto body = req.jsonBody();
            auto updated = auth_.updateCustomerProfile(
                principal.userId,
                body.value("full_name", ""),
                body.value("email", ""),
                body.value("address", ""),
                body.value("current_password", ""),
                body.value("new_password", "")
            );
            return HttpResponse::json(200, json_helpers::ok(updated));
        });
    });

    server.get("/api/customer/transactions", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            std::string dateFilter = req.queryParam("date");
            std::string statusFilter = req.queryParam("status");
            return HttpResponse::json(200, json_helpers::ok(
                orders_.getCustomerTransactions(principal.userId, dateFilter, statusFilter)));
        });
    });

    server.get("/api/customer/receipt/:uid", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            std::string uid = req.pathParam("uid");
            return HttpResponse::json(200, json_helpers::ok(
                orders_.getCustomerReceipt(principal.userId, uid)));
        });
    });
}
