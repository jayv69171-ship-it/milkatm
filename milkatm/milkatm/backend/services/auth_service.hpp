#pragma once
#include "database.hpp"
#include "models.hpp"
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>

struct ServiceError : public std::runtime_error {
    int statusCode;
    std::string code;
    ServiceError(int status, std::string errCode, const std::string& msg)
        : std::runtime_error(msg), statusCode(status), code(std::move(errCode)) {}
};

class AuthService {
public:
    explicit AuthService(DatabasePool& pool) : pool_(pool) {}

    nlohmann::json registerCustomer(const std::string& fullName,
                                    const std::string& mobileNumber,
                                    const std::string& email,
                                    const std::string& address,
                                    const std::string& password);

    nlohmann::json loginCustomer(const std::string& identifier,
                                 const std::string& password);

    nlohmann::json loginAdmin(const std::string& username,
                              const std::string& password);

    std::optional<AuthPrincipal> authenticate(const std::string& bearerToken);
    void logout(const std::string& bearerToken);

    nlohmann::json getCustomerProfile(int customerId);
    nlohmann::json updateCustomerProfile(int customerId,
                                         const std::string& fullName,
                                         const std::string& email,
                                         const std::string& address,
                                         const std::string& currentPassword,
                                         const std::string& newPassword);

private:
    std::string createSession(DbConnection& conn, const std::string& role, int userId);
    DatabasePool& pool_;
};
