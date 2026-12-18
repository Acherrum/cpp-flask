#pragma once

#include <thread>
#include <memory>
#include <future>

namespace httplib { class Server; }

namespace cppflask {
    class Logger;
    class IRouter;

    class HttpServer {
    public:
        explicit HttpServer(IRouter& router);
        ~HttpServer();

        void start(int port = 8080);
        void stop();

        [[nodiscard]] bool isRunning() const;
        [[nodiscard]] std::future<void> getStopSignal();

        /**
         * Convenience function to simply run a server.
         * This method will create a default server, start it and wait for the stop to be called.
         * @param router
         * @param port
         */
        static void run(IRouter& router, int port = 8080);

    private:
        std::unique_ptr<httplib::Server> _server;
        std::unique_ptr<Logger> _logger;
        std::thread _serverThread{};
        bool _isStarted{false};
        int _port{80};
        std::promise<void> _stopSignal{};

        void listen();
    };
}