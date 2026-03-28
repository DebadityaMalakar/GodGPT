#pragma once
#include <atomic>
#include <string>
#include <thread>

// Minimal HTTP server that serves surface/index.html on localhost:<port>.
// Injects a polling script that reloads the browser whenever bump_version()
// is called (i.e. after every surface write).
class LiveServer {
public:
    LiveServer(const std::string& surface_path, int port = 8081);
    ~LiveServer();

    void start();           // spawn background thread, non-blocking
    void stop();            // signal thread to exit and join
    void bump_version();    // call after each surface write

    int  port() const { return port_; }
    bool running() const { return running_.load(); }

private:
    void        serve_loop();
    void        handle_client(uintptr_t client_sock);
    std::string read_surface() const;

    std::string       surface_path_;
    int               port_;
    std::atomic<int>  version_{0};
    std::atomic<bool> running_{false};
    std::thread       thread_;
    uintptr_t         server_sock_{static_cast<uintptr_t>(~0)};  // INVALID_SOCKET
};
