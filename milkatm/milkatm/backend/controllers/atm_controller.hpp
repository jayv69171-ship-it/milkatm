#pragma once
#include "auth_service.hpp"
#include "http_server.hpp"
#include "milk_service.hpp"
#include "order_service.hpp"

class AtmController {
public:
    AtmController(AuthService& auth, MilkService& milk, OrderService& orders)
        : auth_(auth), milk_(milk), orders_(orders) {}
    void registerRoutes(HttpServer& server);

private:
    AuthService& auth_;
    MilkService& milk_;
    OrderService& orders_;
};
