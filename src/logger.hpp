#pragma once
#include <string>

struct TurnRecord {
    int         turn;
    std::string persona;           // "yhwh" | "lucifer"
    long long   generation_ms;
    int         prompt_tokens;
    int         completion_tokens;
    bool        code_found;
    std::string code_type;         // "replace" | "augment" | ""
    std::string rejection_reason;
    std::string input_text;        // what this persona was given as input
    std::string response_text;
    std::string code_block;
};

class Logger {
public:
    explicit Logger(const std::string& log_path);

    void log_turn(const TurnRecord& record);
    void log_skip(int turn, const std::string& persona, const std::string& reason);
    void warn(const std::string& message);   // stderr + log file

private:
    std::string log_path_;
    void append(const std::string& json_line);
};
