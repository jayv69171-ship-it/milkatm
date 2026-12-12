#include "auth_service.hpp"
#include "security.hpp"
#include <iomanip>
#include <sstream>

std::string AuthService::createSession(DbConnection& conn, const std::string& role, int userId) {
    std::string rawToken = security::generateRandomToken(32);
    std::string tokenHash = security::sha256Hex(rawToken);

    conn.prepare("DELETE FROM sessions WHERE expires_at <= NOW()").execute();
    conn.prepare("INSERT INTO sessions (token_hash, user_role, user_id, expires_at) "
                 "VALUES (?, ?, ?, DATE_ADD(NOW(), INTERVAL 24 HOUR))")
        .bindString(tokenHash)
        .bindString(role)
        .bindInt(userId)
        .execute();

    return rawToken;
}

nlohmann::json AuthService::registerCustomer(const std::string& rawName,
                                             const std::string& rawMobile,
                                             const std::string& rawEmail,
                                             const std::string& rawAddress,
                                             const std::string& password) {
    std::string fullName = security::trim(rawName);
    std::string mobile = security::trim(rawMobile);
    std::string email = security::trim(rawEmail);
    std::string address = security::trim(rawAddress);

    if (!security::isValidFullName(fullName)) {
        throw ServiceError(400, "INVALID_NAME", "Full name must be between 2 and 100 characters.");
    }
    if (!security::isValidMobile(mobile)) {
        throw ServiceError(400, "INVALID_MOBILE", "Mobile number must be exactly 10 numeric digits.");
    }
    if (!security::isValidEmail(email)) {
        throw ServiceError(400, "INVALID_EMAIL", "Please provide a valid email address.");
    }
    if (!security::isValidPassword(password)) {
        throw ServiceError(400, "INVALID_PASSWORD", "Password must be between 6 and 100 characters.");
    }
    if (address.size() > 255) {
        throw ServiceError(400, "INVALID_ADDRESS", "Address cannot exceed 255 characters.");
    }

    std::string pwHash = security::hashPassword(password);

    auto conn = pool_.acquire();
    TransactionGuard tx(*conn);

    auto existing = conn->prepare("SELECT id FROM customers WHERE mobile_number = ?")
                        .bindString(mobile)
                        .queryOne();
    if (existing.has_value()) {
        throw ServiceError(409, "MOBILE_EXISTS", "This mobile number is already registered.");
    }

    // Temporary unique placeholder code, immediately updated with sequential CUST-XXXXX
    std::string tempCode = "TMP-" + security::generateRandomToken(6);
    auto stmt = conn->prepare(
        "INSERT INTO customers (customer_code, full_name, mobile_number, email, address, password_hash, is_active) "
        "VALUES (?, ?, ?, ?, ?, ?, 1)");
    stmt.bindString(tempCode)
        .bindString(fullName)
        .bindString(mobile);
    if (email.empty()) stmt.bindNull(); else stmt.bindString(email);
    if (address.empty()) stmt.bindNull(); else stmt.bindString(address);
    stmt.bindString(pwHash);
    stmt.execute();

    long long newId = static_cast<long long>(stmt.lastInsertId());
    std::ostringstream codeStream;
    codeStream << "CUST-" << std::setw(5) << std::setfill('0') << (10000 + newId);
    std::string customerCode = codeStream.str();

    conn->prepare("UPDATE customers SET customer_code = ? WHERE id = ?")
        .bindString(customerCode)
        .bindInt(newId)
        .execute();

    std::string token = createSession(*conn, "CUSTOMER", static_cast<int>(newId));
    tx.commit();

    return {
        {"token", token},
        {"role", "CUSTOMER"},
        {"user", {
            {"id", newId},
            {"customer_code", customerCode},
            {"full_name", fullName},
            {"mobile_number", mobile},
            {"email", email},
            {"address", address},
            {"is_active", true}
        }}
    };
}

nlohmann::json AuthService::loginCustomer(const std::string& rawIdentifier,
                                          const std::string& password) {
    std::string identifier = security::trim(rawIdentifier);
    if (identifier.empty() || password.empty()) {
        throw ServiceError(400, "MISSING_CREDENTIALS", "Mobile number or Customer ID and password are required.");
    }

    auto conn = pool_.acquire();
    auto row = conn->prepare(
        "SELECT id, customer_code, full_name, mobile_number, email, address, password_hash, is_active "
        "FROM customers WHERE mobile_number = ? OR UPPER(customer_code) = UPPER(?)")
        .bindString(identifier)
        .bindString(identifier)
        .queryOne();

    if (!row.has_value() || !security::verifyPassword(password, row->str("password_hash"))) {
        throw ServiceError(401, "INVALID_CREDENTIALS", "Invalid Mobile/Customer ID or password.");
    }

    if (!row->boolean("is_active")) {
        throw ServiceError(403, "ACCOUNT_DEACTIVATED", "Your account has been deactivated by the administrator.");
    }

    int custId = static_cast<int>(row->integer("id"));
    std::string token = createSession(*conn, "CUSTOMER", custId);

    return {
        {"token", token},
        {"role", "CUSTOMER"},
        {"user", {
            {"id", custId},
            {"customer_code", row->str("customer_code")},
            {"full_name", row->str("full_name")},
            {"mobile_number", row->str("mobile_number")},
            {"email", row->str("email")},
            {"address", row->str("address")},
            {"is_active", true}
        }}
    };
}

nlohmann::json AuthService::loginAdmin(const std::string& rawUsername,
                                       const std::string& password) {
    std::string username = security::trim(rawUsername);
    if (username.empty() || password.empty()) {
        throw ServiceError(400, "MISSING_CREDENTIALS", "Username and password are required.");
    }

    auto conn = pool_.acquire();
    auto row = conn->prepare(
        "SELECT admin_id, username, full_name, email, password_hash, is_active "
        "FROM admins WHERE username = ?")
        .bindString(username)
        .queryOne();

    if (!row.has_value() || !security::verifyPassword(password, row->str("password_hash"))) {
        throw ServiceError(401, "INVALID_CREDENTIALS", "Invalid administrator username or password.");
    }

    if (!row->boolean("is_active")) {
        throw ServiceError(403, "ACCOUNT_DEACTIVATED", "Administrator account is inactive.");
    }

    int adminId = static_cast<int>(row->integer("admin_id"));
    std::string token = createSession(*conn, "ADMIN", adminId);

    return {
        {"token", token},
        {"role", "ADMIN"},
        {"user", {
            {"admin_id", adminId},
            {"username", row->str("username")},
            {"full_name", row->str("full_name")},
            {"email", row->str("email")},
            {"is_active", true}
        }}
    };
}

std::optional<AuthPrincipal> AuthService::authenticate(const std::string& bearerToken) {
    if (bearerToken.empty()) return std::nullopt;
    std::string tokenHash = security::sha256Hex(bearerToken);

    auto conn = pool_.acquire();
    auto sess = conn->prepare(
        "SELECT user_role, user_id FROM sessions WHERE token_hash = ? AND expires_at > NOW()")
        .bindString(tokenHash)
        .queryOne();
    if (!sess.has_value()) return std::nullopt;

    std::string role = sess->str("user_role");
    int userId = static_cast<int>(sess->integer("user_id"));

    if (role == "ADMIN") {
        auto admin = conn->prepare(
            "SELECT admin_id, username, full_name, is_active FROM admins WHERE admin_id = ?")
            .bindInt(userId)
            .queryOne();
        if (!admin.has_value() || !admin->boolean("is_active")) return std::nullopt;
        return AuthPrincipal{userId, "ADMIN", admin->str("username"), admin->str("full_name")};
    }

    if (role == "CUSTOMER") {
        auto cust = conn->prepare(
            "SELECT id, customer_code, full_name, is_active FROM customers WHERE id = ?")
            .bindInt(userId)
            .queryOne();
        if (!cust.has_value() || !cust->boolean("is_active")) return std::nullopt;
        return AuthPrincipal{userId, "CUSTOMER", cust->str("customer_code"), cust->str("full_name")};
    }

    return std::nullopt;
}

void AuthService::logout(const std::string& bearerToken) {
    if (bearerToken.empty()) return;
    std::string tokenHash = security::sha256Hex(bearerToken);
    auto conn = pool_.acquire();
    conn->prepare("DELETE FROM sessions WHERE token_hash = ?")
        .bindString(tokenHash)
        .execute();
}

nlohmann::json AuthService::getCustomerProfile(int customerId) {
    auto conn = pool_.acquire();
    auto row = conn->prepare(
        "SELECT id, customer_code, full_name, mobile_number, email, address, is_active, created_at "
        "FROM customers WHERE id = ?")
        .bindInt(customerId)
        .queryOne();
    if (!row.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Customer not found.");
    }
    return {
        {"id", row->integer("id")},
        {"customer_code", row->str("customer_code")},
        {"full_name", row->str("full_name")},
        {"mobile_number", row->str("mobile_number")},
        {"email", row->str("email")},
        {"address", row->str("address")},
        {"is_active", row->boolean("is_active")},
        {"created_at", row->str("created_at")}
    };
}

nlohmann::json AuthService::updateCustomerProfile(int customerId,
                                                  const std::string& rawName,
                                                  const std::string& rawEmail,
                                                  const std::string& rawAddress,
                                                  const std::string& currentPassword,
                                                  const std::string& newPassword) {
    std::string fullName = security::trim(rawName);
    std::string email = security::trim(rawEmail);
    std::string address = security::trim(rawAddress);

    if (!security::isValidFullName(fullName)) {
        throw ServiceError(400, "INVALID_NAME", "Full name must be between 2 and 100 characters.");
    }
    if (!security::isValidEmail(email)) {
        throw ServiceError(400, "INVALID_EMAIL", "Please provide a valid email address.");
    }
    if (address.size() > 255) {
        throw ServiceError(400, "INVALID_ADDRESS", "Address cannot exceed 255 characters.");
    }

    auto conn = pool_.acquire();
    auto row = conn->prepare("SELECT password_hash FROM customers WHERE id = ?")
                   .bindInt(customerId)
                   .queryOne();
    if (!row.has_value()) {
        throw ServiceError(404, "NOT_FOUND", "Customer not found.");
    }

    if (!newPassword.empty()) {
        if (currentPassword.empty() || !security::verifyPassword(currentPassword, row->str("password_hash"))) {
            throw ServiceError(400, "INVALID_CURRENT_PASSWORD", "Current password is incorrect.");
        }
        if (!security::isValidPassword(newPassword)) {
            throw ServiceError(400, "INVALID_PASSWORD", "New password must be between 6 and 100 characters.");
        }
        std::string newHash = security::hashPassword(newPassword);
        auto st = conn->prepare(
            "UPDATE customers SET full_name = ?, email = ?, address = ?, password_hash = ? WHERE id = ?");
        st.bindString(fullName);
        if (email.empty()) st.bindNull(); else st.bindString(email);
        if (address.empty()) st.bindNull(); else st.bindString(address);
        st.bindString(newHash).bindInt(customerId).execute();
    } else {
        auto st = conn->prepare(
            "UPDATE customers SET full_name = ?, email = ?, address = ? WHERE id = ?");
        st.bindString(fullName);
        if (email.empty()) st.bindNull(); else st.bindString(email);
        if (address.empty()) st.bindNull(); else st.bindString(address);
        st.bindInt(customerId).execute();
    }

    return getCustomerProfile(customerId);
}
