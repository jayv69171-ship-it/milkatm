#include "atm_controller.hpp"
#include "controller_utils.hpp"
#include "json_helpers.hpp"

void AtmController::registerRoutes(HttpServer& server) {
    server.get("/api/atm/status", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            nlohmann::json status = milk_.getStatusJson();
            std::string token = req.getBearerToken();
            if (!token.empty()) {
                auto principal = auth_.authenticate(token);
                if (principal.has_value() && principal->role == "CUSTOMER") {
                    status["customer"] = orders_.getCustomerDailySummary(principal->userId);
                }
            }
            return HttpResponse::json(200, json_helpers::ok(status));
        });
    });

    server.post("/api/atm/preview", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            auto body = req.jsonBody();
            double qty = body.value("quantity_liters", 0.0);
            auto preview = orders_.previewOrder(principal.userId, qty);
            return HttpResponse::json(200, json_helpers::ok(preview));
        });
    });

    server.post("/api/atm/purchase", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            auto body = req.jsonBody();
            double qty = body.value("quantity_liters", 0.0);
            std::string method = body.value("payment_method", "");
            std::string outcome = body.value("simulate_outcome", "SUCCESS");
            double cashTendered = body.value("cash_tendered", 0.0);
            std::string upiVpa = body.value("upi_vpa", "");
            std::string idempKey = body.value("idempotency_key", "");

            auto result = orders_.processPurchase(
                principal.userId, qty, method, outcome, cashTendered, upiVpa, idempKey
            );
            return HttpResponse::json(200, json_helpers::ok(result));
        });
    });

    server.post("/api/atm/dispense-complete", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "CUSTOMER");
            auto body = req.jsonBody();
            std::string txnUid = body.value("transaction_uid", "");
            auto result = orders_.completeDispense(principal.userId, txnUid);
            return HttpResponse::json(200, json_helpers::ok(result));
        });
    });
}
