#pragma once
#include "auth_service.hpp"
#include "http_server.hpp"
#include "order_service.hpp"

class CustomerController {
public:
    CustomerController(AuthService& auth, OrderService& orders)
        : auth_(auth), orders_(orders) {}
    void registerRoutes(HttpServer& server);

private:
    AuthService& auth_;
    OrderService& orders_;
};
