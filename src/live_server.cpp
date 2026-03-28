#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

#include "live_server.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

// ---------------------------------------------------------------------------
// Auto-reload script injected into every served HTML page.
// Polls /version every 2 seconds; reloads if the value changes.
// ---------------------------------------------------------------------------
static const char* REFRESH_SCRIPT =
    "<script>\n"
    "(function(){\n"
    "  var v=null;\n"
    "  setInterval(function(){\n"
    "    fetch('/version').then(function(r){return r.text();})\n"
    "      .then(function(t){\n"
    "        if(v===null){v=t;return;}\n"
    "        if(t!==v){location.reload();}\n"
    "      }).catch(function(){});\n"
    "  },2000);\n"
    "})();\n"
    "</script>\n";

static std::string inject_refresh(const std::string& html) {
    size_t pos = html.find("</head>");
    if (pos != std::string::npos)
        return html.substr(0, pos) + REFRESH_SCRIPT + html.substr(pos);
    return REFRESH_SCRIPT + html;   // fallback: prepend
}

// ---------------------------------------------------------------------------
// LiveServer
// ---------------------------------------------------------------------------
LiveServer::LiveServer(const std::string& surface_path, int port)
    : surface_path_(surface_path), port_(port) {}

LiveServer::~LiveServer() { stop(); }

void LiveServer::start() {
    if (running_.load()) return;
    running_.store(true);
    thread_ = std::thread(&LiveServer::serve_loop, this);
}

void LiveServer::stop() {
    if (!running_.load()) return;
    running_.store(false);
    // Closing the server socket unblocks accept()
    if (server_sock_ != static_cast<uintptr_t>(~0))
        closesocket(static_cast<SOCKET>(server_sock_));
    if (thread_.joinable()) thread_.join();
}

void LiveServer::bump_version() { version_.fetch_add(1); }

std::string LiveServer::read_surface() const {
    std::ifstream f(surface_path_);
    if (!f) return "<html><body>Surface not found.</body></html>";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// ---------------------------------------------------------------------------
// HTTP request handling — minimal, single-connection-at-a-time
// ---------------------------------------------------------------------------
void LiveServer::handle_client(uintptr_t sock) {
    SOCKET client = static_cast<SOCKET>(sock);

    char buf[4096] = {};
    recv(client, buf, sizeof(buf) - 1, 0);

    // Parse first line: "GET /path HTTP/..."
    std::string req(buf);
    std::string path = "/";
    if (req.size() >= 5 && req.substr(0, 4) == "GET ") {
        size_t end = req.find(' ', 4);
        if (end != std::string::npos)
            path = req.substr(4, end - 4);
    }

    std::string header, body;

    if (path == "/version") {
        body   = std::to_string(version_.load());
        header = "HTTP/1.1 200 OK\r\n"
                 "Content-Type: text/plain\r\n"
                 "Cache-Control: no-store\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Length: " + std::to_string(body.size()) + "\r\n"
                 "Connection: close\r\n\r\n";
    } else {
        body   = inject_refresh(read_surface());
        header = "HTTP/1.1 200 OK\r\n"
                 "Content-Type: text/html; charset=utf-8\r\n"
                 "Cache-Control: no-store\r\n"
                 "Content-Length: " + std::to_string(body.size()) + "\r\n"
                 "Connection: close\r\n\r\n";
    }

    std::string response = header + body;
    send(client, response.c_str(), static_cast<int>(response.size()), 0);
}

// ---------------------------------------------------------------------------
// Server loop — runs in background thread
// ---------------------------------------------------------------------------
void LiveServer::serve_loop() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[Server] WSAStartup failed.\n");
        running_.store(false);
        return;
    }

    SOCKET srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == INVALID_SOCKET) {
        fprintf(stderr, "[Server] socket() failed: %d\n", WSAGetLastError());
        running_.store(false);
        WSACleanup();
        return;
    }
    server_sock_ = static_cast<uintptr_t>(srv);

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(static_cast<u_short>(port_));
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(srv, 8) != 0) {
        fprintf(stderr, "[Server] bind/listen failed: %d\n", WSAGetLastError());
        closesocket(srv);
        running_.store(false);
        WSACleanup();
        return;
    }

    printf("[Server] Live surface at http://localhost:%d\n", port_);
    fflush(stdout);

    while (running_.load()) {
        SOCKET client = accept(srv, nullptr, nullptr);
        if (client == INVALID_SOCKET) break;   // stop() closed the socket
        handle_client(static_cast<uintptr_t>(client));
        closesocket(client);
    }

    closesocket(srv);
    WSACleanup();
    running_.store(false);
}
