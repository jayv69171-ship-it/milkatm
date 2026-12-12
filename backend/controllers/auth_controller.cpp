#include "auth_controller.hpp"
#include "controller_utils.hpp"
#include "json_helpers.hpp"

void AuthController::registerRoutes(HttpServer& server) {
    server.post("/api/auth/customer/register", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto body = req.jsonBody();
            auto res = auth_.registerCustomer(
                body.value("full_name", ""),
                body.value("mobile_number", ""),
                body.value("email", ""),
                body.value("address", ""),
                body.value("password", "")
            );
            return HttpResponse::json(201, json_helpers::ok(res));
        });
    });

    server.post("/api/auth/customer/login", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto body = req.jsonBody();
            auto res = auth_.loginCustomer(
                body.value("identifier", ""),
                body.value("password", "")
            );
            return HttpResponse::json(200, json_helpers::ok(res));
        });
    });

    server.post("/api/auth/admin/login", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto body = req.jsonBody();
            auto res = auth_.loginAdmin(
                body.value("username", ""),
                body.value("password", "")
            );
            return HttpResponse::json(200, json_helpers::ok(res));
        });
    });

    server.post("/api/auth/logout", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auth_.logout(req.getBearerToken());
            return HttpResponse::json(200, json_helpers::ok({{"logged_out", true}}));
        });
    });

    server.get("/api/auth/me", [this](const HttpRequest& req) {
        return controller_utils::executeSafely([&]() {
            auto principal = controller_utils::requireRole(req, auth_, "");
            return HttpResponse::json(200, json_helpers::ok({
                {"user_id", principal.userId},
                {"role", principal.role},
                {"identifier", principal.usernameOrCode},
                {"full_name", principal.fullName}
            }));
        });
    });
}
