#pragma once
#include <string>

class HttpClient {
public:
    HttpClient(const std::string& host, const std::string& port,
               int timeout_seconds = 60);

    // Single POST — throws on error
    std::string post(const std::string& endpoint, const std::string& body);

    // POST with one retry — returns empty string if both attempts fail
    std::string post_with_retry(const std::string& endpoint, const std::string& body);

private:
    std::string host_;
    std::string port_;
    int timeout_seconds_;
};
