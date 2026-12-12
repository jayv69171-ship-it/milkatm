#pragma once
#include "auth_service.hpp"
#include "database.hpp"
#include "http_server.hpp"
#include "json_helpers.hpp"
#include <functional>
#include <string>

namespace controller_utils {

inline AuthPrincipal requireRole(const HttpRequest& req, AuthService& auth, const std::string& role) {
    std::string token = req.getBearerToken();
    if (token.empty()) {
        throw ServiceError(401, "UNAUTHORIZED", "Authentication token is required.");
    }
    auto principal = auth.authenticate(token);
    if (!principal.has_value()) {
        throw ServiceError(401, "INVALID_SESSION", "Session expired or invalid. Please log in again.");
    }
    if (!role.empty() && principal->role != role) {
        throw ServiceError(403, "FORBIDDEN", "Access denied for role: " + principal->role + ".");
    }
    return *principal;
}

inline HttpResponse executeSafely(const std::function<HttpResponse()>& fn) {
    try {
        return fn();
    } catch (const ServiceError& e) {
        return HttpResponse::error(e.statusCode, e.code, e.what());
    } catch (const nlohmann::json::exception& e) {
        return HttpResponse::error(400, "INVALID_JSON", std::string("Invalid JSON payload: ") + e.what());
    } catch (const DbException& e) {
        return HttpResponse::error(500, "DATABASE_ERROR", e.what());
    } catch (const std::exception& e) {
        return HttpResponse::error(500, "INTERNAL_ERROR", e.what());
    }
}

} // namespace controller_utils
