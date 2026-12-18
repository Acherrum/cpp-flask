#include "cppflask/HttpServer.h"

#include <csignal>

#include "httplib/httplib.h"

#include "cppflask/IRoute.h"
#include "cppflask/JsonObject.h"
#include "cppflask/Logger.h"

namespace {

void parseCookies(const std::string& cookies, std::unordered_map<std::string, std::string>& jar) {

    std::stringstream stream(cookies);
    std::string keyValue;

    while (std::getline(stream, keyValue, ';')) {
        size_t start = keyValue.find_first_not_of(' ');
        if (start == std::string::npos) continue;
        keyValue = keyValue.substr(start);
        size_t assignmentPos = keyValue.find('=');
        if (assignmentPos != std::string::npos) {
            jar.emplace(keyValue.substr(0, assignmentPos), keyValue.substr(assignmentPos + 1));
        }
    }
}

template<typename MAP_LIKE>
cppflask::JsonObject createObjectFromKeyValueList(const MAP_LIKE& keyValueList) {
    auto result = cppflask::JsonObject{};
    for (const auto& [key, value] : keyValueList) {
        result.set(key, value);
    }
    return result;
}

std::pair<cppflask::JsonObject, cppflask::JsonObject> createHeaders(const httplib::Headers& headers) {
    auto jar = std::unordered_map<std::string, std::string>{};
    auto headerJson = cppflask::JsonObject{};
    for (const auto& entry : headers) {
        if (entry.first == "Cookie") {
            parseCookies(entry.second, jar);
        } else {
            headerJson.set(entry.first, entry.second);
        }
    }
    return { std::move(headerJson), std::move(createObjectFromKeyValueList(jar)) };
}


cppflask::JsonObject createForm(const httplib::MultipartFormData& form) {

    auto result = cppflask::JsonObject{};
    for (const auto& field : form.fields) {
        result.set(field.second.name, field.second.content);
    }
    auto filesIndex = 0;
    for (const auto& file : form.files) {
        auto fileJson = cppflask::JsonObject{};
        fileJson.set("name", file.second.name);
        fileJson.set("content", file.second.content);
        fileJson.set("filename", file.second.filename);
        fileJson.set("content_type", file.second.content_type);
        result.set("files/" + std::to_string(filesIndex++), fileJson);
    }
    return result;
}

cppflask::JsonObject generateDataFromRequest(const httplib::Request& req) {
    auto json = cppflask::JsonObject{};
    json.set("path", req.path);
    auto [headers, cookies] = createHeaders(req.headers);
    json.set("headers", headers);
    json.set("cookies", cookies);
    json.set("get", createObjectFromKeyValueList(req.params));
    json.set("params", createObjectFromKeyValueList(req.path_params));
    json.set("form", createForm(req.form));
    return json;
}

void setUpRoutes(httplib::Server& server, const cppflask::IRouter& router, const std::string& prefix = "/") {

    for (const auto& route : router.getRoutes()) {
        auto handleRoute = [&](const httplib::Request& req, httplib::Response& res) {

            auto data = generateDataFromRequest(req);
            res.set_content(route->generatePage(data), route->getContentType());
            for (const auto& header : route->getHeaders()) {
                res.set_header(header.first, header.second);
            }
        };

        switch (route->getType()) {
            case cppflask::RouteType::GET: {
                server.Get(prefix + route->getName(), handleRoute);
                break;
            }
            case cppflask::RouteType::POST: {
                server.Post(prefix + route->getName(), handleRoute);
                break;
            }
            case cppflask::RouteType::PUT: {
                server.Put(prefix + route->getName(), handleRoute);
                break;
            }
            case cppflask::RouteType::DEL: {
                server.Delete(prefix + route->getName(), handleRoute);
                break;
            }
        }

        if (!route->getRoutes().empty()) {
            auto additionalPrefix = route->getName().empty() ? "" : route->getName() + '/';
            setUpRoutes(server, *route, prefix + additionalPrefix);
        }
    }
}
}

namespace cppflask {
    HttpServer::HttpServer(IRouter& router) :
        _server{std::make_unique<httplib::Server>()},
        _logger{std::make_unique<Logger>("HttpServer")} {

        router.setStopCommand([&]{ stop(); });
        setUpRoutes(*_server, router);
    }

    HttpServer::~HttpServer() {

        _server->stop();
    }

    void HttpServer::start(int port) {

        _port = port;
        _logger->log(LogLevel::Info, "Starting @ localhost:" + std::to_string(port));
        _serverThread = std::thread(&HttpServer::listen, this);
    }

    void HttpServer::stop() {

        if (_isStarted) {
            _logger->log(LogLevel::Info, "Stopping server");
            _server->stop();
            _serverThread.join();
            _isStarted = false;
            _stopSignal.set_value();
            _logger->log(LogLevel::Debug, "Stopped");
        }
    }

    bool HttpServer::isRunning() const {

        return _isStarted;
    }

    std::future<void> HttpServer::getStopSignal() {

        return _stopSignal.get_future();
    }

    void HttpServer::run(IRouter &router, int port) {

        static HttpServer server{router};

        auto catchSignal = [](int sig) {
            server._logger->log(LogLevel::Debug, "[signal] Caught interrupt: " + std::to_string(sig));
            server.stop();
        };

        std::signal(SIGINT, catchSignal);
        std::signal(SIGTERM, catchSignal);

        server.start(port);

        auto promise = server.getStopSignal();
        promise.wait();
    }

    void HttpServer::listen() {

        _isStarted = true;
        _logger->log(LogLevel::Debug, "Listening");
        _server->listen("0.0.0.0", _port);
    }
}