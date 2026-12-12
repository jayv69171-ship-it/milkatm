#define WIN32_LEAN_AND_MEAN
#include "http_server.hpp"
#include "json_helpers.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            unsigned int val = 0;
            std::istringstream iss(s.substr(i + 1, 2));
            if (iss >> std::hex >> val) {
                out.push_back(static_cast<char>(val));
                i += 2;
                continue;
            }
        } else if (s[i] == '+') {
            out.push_back(' ');
            continue;
        }
        out.push_back(s[i]);
    }
    return out;
}

std::vector<std::string> splitPath(const std::string& path) {
    std::vector<std::string> segs;
    std::stringstream ss(path);
    std::string item;
    while (std::getline(ss, item, '/')) {
        if (!item.empty()) segs.push_back(item);
    }
    return segs;
}

std::string statusReason(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 422: return "Unprocessable Entity";
        case 500: return "Internal Server Error";
        default:  return "OK";
    }
}

std::string mimeTypeFor(const fs::path& p) {
    std::string ext = toLower(p.extension().string());
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

bool sendAll(SOCKET sock, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = send(sock, data + sent, static_cast<int>(std::min<size_t>(len - sent, 65536)), 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

} // namespace

std::string HttpRequest::getHeader(const std::string& key) const {
    auto it = headers.find(toLower(key));
    return it == headers.end() ? "" : it->second;
}

std::string HttpRequest::getBearerToken() const {
    std::string auth = getHeader("authorization");
    if (auth.size() > 7 && toLower(auth.substr(0, 7)) == "bearer ") {
        return auth.substr(7);
    }
    return "";
}

std::string HttpRequest::queryParam(const std::string& key, const std::string& def) const {
    auto it = queryParams.find(key);
    return it == queryParams.end() ? def : it->second;
}

std::string HttpRequest::pathParam(const std::string& key, const std::string& def) const {
    auto it = pathParams.find(key);
    return it == pathParams.end() ? def : it->second;
}

nlohmann::json HttpRequest::jsonBody() const {
    if (body.empty()) return nlohmann::json::object();
    return nlohmann::json::parse(body);
}

HttpResponse HttpResponse::json(int status, const nlohmann::json& payload) {
    HttpResponse res;
    res.statusCode = status;
    res.statusText = statusReason(status);
    res.headers["Content-Type"] = "application/json; charset=utf-8";
    res.headers["Cache-Control"] = "no-store";
    res.body = payload.dump();
    return res;
}

HttpResponse HttpResponse::error(int status, const std::string& code, const std::string& message) {
    return json(status, json_helpers::err(code, message));
}

HttpResponse HttpResponse::raw(int status, const std::string& contentType, std::string content) {
    HttpResponse res;
    res.statusCode = status;
    res.statusText = statusReason(status);
    res.headers["Content-Type"] = contentType;
    res.body = std::move(content);
    return res;
}

HttpServer::HttpServer(std::string host, int port, std::string staticDir)
    : host_(std::move(host)), port_(port), staticDir_(std::move(staticDir)) {}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::route(const std::string& method, const std::string& pattern, RouteHandler handler) {
    RouteEntry entry;
    entry.method = method;
    entry.pattern = pattern;
    entry.segments = splitPath(pattern);
    entry.handler = std::move(handler);
    routes_.push_back(std::move(entry));
}

bool HttpServer::matchRoute(const RouteEntry& entry, const std::vector<std::string>& reqSegs,
                            std::unordered_map<std::string, std::string>& params) {
    if (entry.segments.size() != reqSegs.size()) return false;
    params.clear();
    for (size_t i = 0; i < entry.segments.size(); ++i) {
        const auto& pat = entry.segments[i];
        if (!pat.empty() && pat[0] == ':') {
            params[pat.substr(1)] = urlDecode(reqSegs[i]);
        } else if (pat != reqSegs[i]) {
            return false;
        }
    }
    return true;
}

HttpResponse HttpServer::serveStatic(const std::string& reqPath) const {
    if (reqPath.find("..") != std::string::npos || reqPath.find('\\') != std::string::npos) {
        return HttpResponse::error(403, "FORBIDDEN", "Invalid path");
    }

    std::string rel = reqPath;
    if (rel.empty() || rel == "/") {
        rel = "/index.html";
    } else if (rel == "/atm" || rel == "/atm/") {
        rel = "/atm/index.html";
    } else if (rel == "/customer" || rel == "/customer/") {
        rel = "/customer/index.html";
    } else if (rel == "/admin" || rel == "/admin/") {
        rel = "/admin/index.html";
    }

    if (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());

    fs::path baseDir = fs::weakly_canonical(staticDir_);
    fs::path target = fs::weakly_canonical(baseDir / rel);

    std::string baseStr = baseDir.string();
    std::string targetStr = target.string();
    if (targetStr.rfind(baseStr, 0) != 0) {
        return HttpResponse::error(403, "FORBIDDEN", "Access denied");
    }

    if (!fs::exists(target) || fs::is_directory(target)) {
        return HttpResponse::raw(404, "text/plain; charset=utf-8", "404 Not Found");
    }

    std::ifstream file(target, std::ios::binary);
    if (!file.is_open()) {
        return HttpResponse::raw(500, "text/plain; charset=utf-8", "Failed to read file");
    }
    std::ostringstream oss;
    oss << file.rdbuf();
    HttpResponse res = HttpResponse::raw(200, mimeTypeFor(target), oss.str());
    res.headers["Cache-Control"] = "no-cache";
    return res;
}

HttpResponse HttpServer::dispatch(HttpRequest& req) const {
    if (req.method == "OPTIONS") {
        HttpResponse res;
        res.statusCode = 204;
        res.statusText = "No Content";
        return res;
    }

    if (req.path.rfind("/api/", 0) == 0) {
        auto reqSegs = splitPath(req.path);
        bool pathMatched = false;
        for (const auto& entry : routes_) {
            std::unordered_map<std::string, std::string> params;
            if (matchRoute(entry, reqSegs, params)) {
                pathMatched = true;
                if (entry.method == req.method) {
                    req.pathParams = std::move(params);
                    try {
                        return entry.handler(req);
                    } catch (const nlohmann::json::exception& e) {
                        return HttpResponse::error(400, "INVALID_JSON", std::string("Malformed JSON: ") + e.what());
                    } catch (const std::exception& e) {
                        return HttpResponse::error(500, "INTERNAL_ERROR", e.what());
                    }
                }
            }
        }
        if (pathMatched) {
            return HttpResponse::error(405, "METHOD_NOT_ALLOWED", "HTTP method not allowed for this endpoint");
        }
        return HttpResponse::error(404, "NOT_FOUND", "API endpoint not found");
    }

    if (req.method != "GET" && req.method != "HEAD") {
        return HttpResponse::error(405, "METHOD_NOT_ALLOWED", "Method not allowed");
    }
    return serveStatic(req.path);
}

void HttpServer::handleClient(uintptr_t sockVal) {
    SOCKET client = static_cast<SOCKET>(sockVal);

    DWORD timeoutMs = 15000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    std::string raw;
    char buf[8192];
    size_t headerEnd = std::string::npos;

    while (raw.size() < 65536) {
        int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, n);
        headerEnd = raw.find("\r\n\r\n");
        if (headerEnd != std::string::npos) break;
    }

    if (headerEnd == std::string::npos) {
        closesocket(client);
        return;
    }

    std::string headerBlock = raw.substr(0, headerEnd);
    std::string bodyData = raw.substr(headerEnd + 4);

    std::istringstream hss(headerBlock);
    std::string requestLine;
    std::getline(hss, requestLine);
    if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();

    std::istringstream rls(requestLine);
    HttpRequest req;
    std::string httpVer;
    rls >> req.method >> req.rawTarget >> httpVer;
    if (req.method.empty() || req.rawTarget.empty()) {
        closesocket(client);
        return;
    }

    std::string hLine;
    while (std::getline(hss, hLine)) {
        if (!hLine.empty() && hLine.back() == '\r') hLine.pop_back();
        auto colon = hLine.find(':');
        if (colon != std::string::npos) {
            std::string k = toLower(hLine.substr(0, colon));
            std::string v = hLine.substr(colon + 1);
            size_t first = v.find_first_not_of(" \t");
            v = (first == std::string::npos) ? "" : v.substr(first);
            req.headers[k] = v;
        }
    }

    size_t contentLen = 0;
    if (!req.getHeader("content-length").empty()) {
        try {
            contentLen = std::stoull(req.getHeader("content-length"));
        } catch (...) {
            contentLen = 0;
        }
    }
    if (contentLen > 2 * 1024 * 1024) {
        HttpResponse tooBig = HttpResponse::error(400, "PAYLOAD_TOO_LARGE", "Request body exceeds 2 MB limit");
        std::ostringstream out;
        out << "HTTP/1.1 " << tooBig.statusCode << " " << tooBig.statusText << "\r\n"
            << "Content-Type: application/json; charset=utf-8\r\n"
            << "Content-Length: " << tooBig.body.size() << "\r\nConnection: close\r\n\r\n"
            << tooBig.body;
        std::string payload = out.str();
        sendAll(client, payload.data(), payload.size());
        closesocket(client);
        return;
    }

    while (bodyData.size() < contentLen) {
        int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0) break;
        bodyData.append(buf, n);
    }
    if (bodyData.size() > contentLen) {
        bodyData.resize(contentLen);
    }
    req.body = std::move(bodyData);

    // Split path & query string
    auto qpos = req.rawTarget.find('?');
    if (qpos == std::string::npos) {
        req.path = req.rawTarget;
    } else {
        req.path = req.rawTarget.substr(0, qpos);
        std::string qs = req.rawTarget.substr(qpos + 1);
        std::stringstream qss(qs);
        std::string pair;
        while (std::getline(qss, pair, '&')) {
            if (pair.empty()) continue;
            auto eq = pair.find('=');
            if (eq == std::string::npos) {
                req.queryParams[urlDecode(pair)] = "";
            } else {
                req.queryParams[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
            }
        }
    }

    HttpResponse res = dispatch(req);
    res.headers["Access-Control-Allow-Origin"] = "*";
    res.headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization";
    res.headers["Access-Control-Allow-Methods"] = "GET, POST, PUT, PATCH, DELETE, OPTIONS";
    res.headers["X-Content-Type-Options"] = "nosniff";
    res.headers["Connection"] = "close";
    res.headers["Content-Length"] = std::to_string(res.body.size());

    std::ostringstream respStream;
    respStream << "HTTP/1.1 " << res.statusCode << " " << res.statusText << "\r\n";
    for (const auto& [k, v] : res.headers) {
        respStream << k << ": " << v << "\r\n";
    }
    respStream << "\r\n";
    if (req.method != "HEAD") {
        respStream << res.body;
    }

    std::string wire = respStream.str();
    sendAll(client, wire.data(), wire.size());
    closesocket(client);
}

void HttpServer::start() {
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        throw std::runtime_error("WSAStartup failed");
    }

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        WSACleanup();
        throw std::runtime_error("Failed to create socket");
    }

    int opt = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port_));
    if (host_ == "0.0.0.0" || host_.empty()) {
        addr.sin_addr.s_addr = INADDR_ANY;
    } else {
        inet_pton(AF_INET, host_.c_str(), &addr.sin_addr);
    }

    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        closesocket(s);
        WSACleanup();
        throw std::runtime_error("Failed to bind to " + host_ + ":" + std::to_string(port_));
    }

    if (listen(s, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(s);
        WSACleanup();
        throw std::runtime_error("Failed to listen on socket");
    }

    listenSocket_ = static_cast<uintptr_t>(s);
    running_.store(true);

    const size_t numWorkers = 16;
    for (size_t i = 0; i < numWorkers; ++i) {
        workers_.emplace_back([this]() {
            while (true) {
                uintptr_t clientSock = static_cast<uintptr_t>(-1);
                {
                    std::unique_lock<std::mutex> lock(queueMu_);
                    queueCv_.wait(lock, [this]() {
                        return !running_.load() || !clientQueue_.empty();
                    });
                    if (!running_.load() && clientQueue_.empty()) return;
                    clientSock = clientQueue_.front();
                    clientQueue_.pop();
                }
                handleClient(clientSock);
            }
        });
    }

    std::cout << "Smart Milk ATM Server listening on http://" << host_ << ":" << port_ << std::endl;
    std::cout << "Serving static frontend from: " << staticDir_ << std::endl;

    while (running_.load()) {
        SOCKET client = accept(s, nullptr, nullptr);
        if (client == INVALID_SOCKET) {
            if (!running_.load()) break;
            continue;
        }
        {
            std::lock_guard<std::mutex> lock(queueMu_);
            clientQueue_.push(static_cast<uintptr_t>(client));
        }
        queueCv_.notify_one();
    }
}

void HttpServer::stop() {
    if (!running_.exchange(false)) return;
    if (listenSocket_ != static_cast<uintptr_t>(-1)) {
        closesocket(static_cast<SOCKET>(listenSocket_));
        listenSocket_ = static_cast<uintptr_t>(-1);
    }
    queueCv_.notify_all();
    for (auto& w : workers_) {
        if (w.joinable()) w.join();
    }
    workers_.clear();
    WSACleanup();
}
