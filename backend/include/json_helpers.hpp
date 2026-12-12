#pragma once
#include <nlohmann/json.hpp>
#include <iomanip>
#include <sstream>
#include <cmath>
#include <string>

namespace json_helpers {

inline double round2(double val) {
    return std::round(val * 100.0) / 100.0;
}

inline std::string formatDecimal(double val) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << round2(val);
    return oss.str();
}

inline nlohmann::json ok(const nlohmann::json& data = nlohmann::json::object()) {
    return nlohmann::json{
        {"success", true},
        {"data", data}
    };
}

inline nlohmann::json err(const std::string& code, const std::string& message) {
    return nlohmann::json{
        {"success", false},
        {"error", {
            {"code", code},
            {"message", message}
        }}
    };
}

} // namespace json_helpers
