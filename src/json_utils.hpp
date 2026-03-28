#pragma once
#include <string>

// Escape a raw string for embedding inside a JSON string literal.
inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    // control characters → \uXXXX
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

// Extract the value of a JSON string field by key from a flat JSON object.
// Handles basic escape sequences. Not a full parser — good enough for
// known-shape llama-server responses.
inline std::string json_get_string(const std::string& json,
                                   const std::string& key) {
    std::string needle = "\"" + key + "\":\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return {};
    pos += needle.size();

    std::string result;
    bool escaped = false;
    while (pos < json.size()) {
        char c = json[pos++];
        if (escaped) {
            switch (c) {
                case '"':  result += '"';  break;
                case '\\': result += '\\'; break;
                case 'n':  result += '\n'; break;
                case 'r':  result += '\r'; break;
                case 't':  result += '\t'; break;
                default:   result += c;
            }
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == '"') {
            break;
        } else {
            result += c;
        }
    }
    return result;
}

// Parse the assistant content from a /v1/chat/completions response.
// Falls back to reasoning_content for thinking models (e.g. Qwen3).
inline std::string parse_completion(const std::string& json) {
    std::string content = json_get_string(json, "content");
    if (!content.empty()) return content;
    return json_get_string(json, "reasoning_content");
}

// Extract an integer field from JSON by key.  Returns -1 if not found.
inline int json_get_int(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\":";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return -1;
    pos += needle.size();
    while (pos < json.size() && json[pos] == ' ') ++pos;
    char* end = nullptr;
    long v = strtol(json.c_str() + pos, &end, 10);
    return (end != json.c_str() + pos) ? static_cast<int>(v) : -1;
}

struct CompletionUsage {
    int  prompt_tokens     = -1;
    int  completion_tokens = -1;
    long predicted_ms      = -1;   // from llama timings block
};

inline CompletionUsage parse_usage(const std::string& json) {
    CompletionUsage u;
    u.prompt_tokens     = json_get_int(json, "prompt_tokens");
    u.completion_tokens = json_get_int(json, "completion_tokens");
    // llama-server exposes "predicted_ms" inside the "timings" object
    size_t tpos = json.find("\"timings\"");
    if (tpos != std::string::npos) {
        std::string timings_slice = json.substr(tpos);
        int ms = json_get_int(timings_slice, "predicted_ms");
        u.predicted_ms = ms;
    }
    return u;
}
