#include "config.hpp"
#include "database.hpp"
#include "http_server.hpp"
#include "json_helpers.hpp"
#include "auth_service.hpp"
#include "milk_service.hpp"
#include "order_service.hpp"
#include "report_service.hpp"
#include "auth_controller.hpp"
#include "atm_controller.hpp"
#include "customer_controller.hpp"
#include "admin_controller.hpp"

#include <csignal>
#include <iostream>
#include <memory>

namespace {
HttpServer* gServer = nullptr;

void handleSignal(int) {
    if (gServer) {
        gServer->stop();
    }
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        std::string envPath = (argc > 1) ? argv[1] : "";
        AppConfig cfg = AppConfig::load(envPath);

        std::cout << "Connecting to MySQL at " << cfg.dbHost << ":" << cfg.dbPort
                  << " (database: " << cfg.dbName << ", user: " << cfg.dbUser << ")..." << std::endl;

        DatabasePool dbPool(cfg.dbHost, cfg.dbPort, cfg.dbUser, cfg.dbPass, cfg.dbName, 4, 16);
        if (!dbPool.ping()) {
            std::cerr << "ERROR: Unable to ping MySQL database." << std::endl;
            return 1;
        }
        std::cout << "MySQL connection pool ready." << std::endl;

        AuthService authService(dbPool);
        MilkService milkService(dbPool);
        OrderService orderService(dbPool, milkService);
        ReportService reportService(dbPool, milkService);

        HttpServer server(cfg.serverHost, cfg.serverPort, cfg.staticDir);
        gServer = &server;
        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);

        server.get("/api/health", [&dbPool](const HttpRequest&) {
            bool dbOk = dbPool.ping();
            return HttpResponse::json(dbOk ? 200 : 500, json_helpers::ok({
                {"status", dbOk ? "healthy" : "degraded"},
                {"database", dbOk ? "connected" : "disconnected"}
            }));
        });

        AuthController authCtrl(authService);
        AtmController atmCtrl(authService, milkService, orderService);
        CustomerController custCtrl(authService, orderService);
        AdminController adminCtrl(authService, milkService, reportService);

        authCtrl.registerRoutes(server);
        atmCtrl.registerRoutes(server);
        custCtrl.registerRoutes(server);
        adminCtrl.registerRoutes(server);

        server.start();
    } catch (const std::exception& ex) {
        std::cerr << "FATAL ERROR: " << ex.what() << std::endl;
        return 1;
    }
    return 0;
}
