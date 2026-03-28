#include "logger.hpp"
#include "json_utils.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

// ---------------------------------------------------------------------------
// ISO 8601 timestamp  e.g. "2025-03-28T14:32:11Z"
// ---------------------------------------------------------------------------
static std::string utc_now() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    struct tm tm_buf{};
#ifdef _WIN32
    gmtime_s(&tm_buf, &t);
#else
    gmtime_r(&t, &tm_buf);
#endif
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
    return buf;
}

// ---------------------------------------------------------------------------
Logger::Logger(const std::string& log_path) : log_path_(log_path) {}

void Logger::append(const std::string& line) {
    std::ofstream f(log_path_, std::ios::app);
    if (f) f << line << "\n";
}

void Logger::log_turn(const TurnRecord& r) {
    std::ostringstream j;
    j << "{"
      << "\"turn\":"               << r.turn                         << ","
      << "\"persona\":\""          << r.persona                      << "\","
      << "\"timestamp\":\""        << utc_now()                      << "\","
      << "\"generation_ms\":"      << r.generation_ms                << ","
      << "\"prompt_tokens\":"      << r.prompt_tokens                << ","
      << "\"completion_tokens\":"  << r.completion_tokens            << ","
      << "\"code_found\":"         << (r.code_found ? "true":"false") << ","
      << "\"code_type\":\""        << r.code_type                    << "\","
      << "\"rejection_reason\":\"" << json_escape(r.rejection_reason) << "\","
      << "\"input_text\":\""       << json_escape(r.input_text)      << "\","
      << "\"response_text\":\""    << json_escape(r.response_text)   << "\","
      << "\"code_block\":\""       << json_escape(r.code_block)      << "\""
      << "}";

    append(j.str());
}

void Logger::log_skip(int turn, const std::string& persona,
                      const std::string& reason) {
    std::ostringstream j;
    j << "{"
      << "\"turn\":"        << turn                  << ","
      << "\"persona\":\""   << persona               << "\","
      << "\"timestamp\":\"" << utc_now()             << "\","
      << "\"event\":\"skip\","
      << "\"reason\":\""    << json_escape(reason)   << "\""
      << "}";

    append(j.str());
    printf("  [LOG] Skip recorded: %s\n", reason.c_str());
}

void Logger::warn(const std::string& message) {
    std::ostringstream j;
    j << "{"
      << "\"timestamp\":\"" << utc_now()              << "\","
      << "\"event\":\"warn\","
      << "\"message\":\""   << json_escape(message)   << "\""
      << "}";

    append(j.str());
    fprintf(stderr, "[WARN] %s\n", message.c_str());
}
