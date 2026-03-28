#include "http_client.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <stdexcept>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

HttpClient::HttpClient(const std::string& host, const std::string& port,
                       int timeout_seconds)
    : host_(host), port_(port), timeout_seconds_(timeout_seconds) {}

// Widen a UTF-8 string to UTF-16 for WinHTTP APIs
static std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring ws(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, ws.data(), len);
    return ws;
}

std::string HttpClient::post(const std::string& endpoint,
                             const std::string& body) {
    DWORD timeout_ms = static_cast<DWORD>(timeout_seconds_) * 1000;
    int   port_num   = std::stoi(port_);

    HINTERNET session = WinHttpOpen(
        L"godgpt/1.0",
        WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!session)
        throw std::runtime_error("[HTTP] WinHttpOpen failed: " +
                                 std::to_string(GetLastError()));

    // Set timeouts: resolve, connect, send, receive
    WinHttpSetTimeouts(session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);

    HINTERNET connect = WinHttpConnect(
        session,
        widen(host_).c_str(),
        static_cast<INTERNET_PORT>(port_num),
        0);
    if (!connect) {
        WinHttpCloseHandle(session);
        throw std::runtime_error("[HTTP] WinHttpConnect failed: " +
                                 std::to_string(GetLastError()));
    }

    HINTERNET request = WinHttpOpenRequest(
        connect,
        L"POST",
        widen(endpoint).c_str(),
        nullptr,           // HTTP/1.1
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        0);                // no HTTPS flag — talking to localhost
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("[HTTP] WinHttpOpenRequest failed: " +
                                 std::to_string(GetLastError()));
    }

    const wchar_t* headers =
        L"Content-Type: application/json\r\nAccept: application/json";

    BOOL ok = WinHttpSendRequest(
        request,
        headers, (DWORD)-1L,
        const_cast<char*>(body.c_str()),
        static_cast<DWORD>(body.size()),
        static_cast<DWORD>(body.size()),
        0);

    if (!ok) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("[HTTP] WinHttpSendRequest failed: " +
                                 std::to_string(err));
    }

    ok = WinHttpReceiveResponse(request, nullptr);
    if (!ok) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("[HTTP] WinHttpReceiveResponse failed: " +
                                 std::to_string(err));
    }

    // Check HTTP status
    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(request,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX,
                        &status_code, &status_size,
                        WINHTTP_NO_HEADER_INDEX);

    // Read response body
    std::string response;
    DWORD bytes_available = 0;
    while (WinHttpQueryDataAvailable(request, &bytes_available) &&
           bytes_available > 0) {
        std::vector<char> buf(bytes_available + 1, '\0');
        DWORD bytes_read = 0;
        WinHttpReadData(request, buf.data(), bytes_available, &bytes_read);
        response.append(buf.data(), bytes_read);
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);

    if (status_code != 200) {
        throw std::runtime_error("[HTTP] server returned status " +
                                 std::to_string(status_code) +
                                 ": " + response);
    }

    return response;
}

std::string HttpClient::post_with_retry(const std::string& endpoint,
                                        const std::string& body) {
    for (int attempt = 0; attempt < 2; attempt++) {
        try {
            std::string response = post(endpoint, body);
            if (!response.empty()) return response;
        } catch (const std::exception& e) {
            fprintf(stderr, "[HTTP] attempt %d failed: %s\n",
                    attempt + 1, e.what());
        }
    }
    return "";
}
