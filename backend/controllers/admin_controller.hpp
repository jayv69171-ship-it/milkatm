#pragma once
#include "auth_service.hpp"
#include "http_server.hpp"
#include "milk_service.hpp"
#include "report_service.hpp"

class AdminController {
public:
    AdminController(AuthService& auth, MilkService& milk, ReportService& reports)
        : auth_(auth), milk_(milk), reports_(reports) {}
    void registerRoutes(HttpServer& server);

private:
    AuthService& auth_;
    MilkService& milk_;
    ReportService& reports_;
};
