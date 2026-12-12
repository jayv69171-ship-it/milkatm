#pragma once
#include <nlohmann/json.hpp>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

struct HttpRequest {
    std::string method;
    std::string rawTarget;
    std::string path;
    std::unordered_map<std::string, std::string> queryParams;
    std::unordered_map<std::string, std::string> pathParams;
    std::unordered_map<std::string, std::string> headers; // lowercased keys
    std::string body;

    std::string getHeader(const std::string& key) const;
    std::string getBearerToken() const;
    std::string queryParam(const std::string& key, const std::string& def = "") const;
    std::string pathParam(const std::string& key, const std::string& def = "") const;
    nlohmann::json jsonBody() const;
};

struct HttpResponse {
    int statusCode = 200;
    std::string statusText = "OK";
    std::unordered_map<std::string, std::string> headers;
    std::string body;

    static HttpResponse json(int status, const nlohmann::json& payload);
    static HttpResponse error(int status, const std::string& code, const std::string& message);
    static HttpResponse raw(int status, const std::string& contentType, std::string content);
};

using RouteHandler = std::function<HttpResponse(const HttpRequest&)>;

class HttpServer {
public:
    HttpServer(std::string host, int port, std::string staticDir);
    ~HttpServer();

    void route(const std::string& method, const std::string& pattern, RouteHandler handler);
    void get(const std::string& pattern, RouteHandler handler) { route("GET", pattern, std::move(handler)); }
    void post(const std::string& pattern, RouteHandler handler) { route("POST", pattern, std::move(handler)); }
    void put(const std::string& pattern, RouteHandler handler) { route("PUT", pattern, std::move(handler)); }
    void patch(const std::string& pattern, RouteHandler handler) { route("PATCH", pattern, std::move(handler)); }
    void del(const std::string& pattern, RouteHandler handler) { route("DELETE", pattern, std::move(handler)); }

    void start();
    void stop();

private:
    struct RouteEntry {
        std::string method;
        std::string pattern;
        std::vector<std::string> segments;
        RouteHandler handler;
    };

    void handleClient(uintptr_t clientSocket);
    HttpResponse dispatch(HttpRequest& req) const;
    HttpResponse serveStatic(const std::string& path) const;
    static bool matchRoute(const RouteEntry& entry, const std::vector<std::string>& reqSegs,
                           std::unordered_map<std::string, std::string>& params);

    std::string host_;
    int port_;
    std::string staticDir_;
    std::vector<RouteEntry> routes_;

    std::atomic<bool> running_{false};
    uintptr_t listenSocket_ = static_cast<uintptr_t>(-1);

    std::vector<std::thread> workers_;
    std::queue<uintptr_t> clientQueue_;
    std::mutex queueMu_;
    std::condition_variable queueCv_;
};
