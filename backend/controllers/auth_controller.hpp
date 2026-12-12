#pragma once
#include "auth_service.hpp"
#include "http_server.hpp"

class AuthController {
public:
    explicit AuthController(AuthService& authService) : auth_(authService) {}
    void registerRoutes(HttpServer& server);

private:
    AuthService& auth_;
};
