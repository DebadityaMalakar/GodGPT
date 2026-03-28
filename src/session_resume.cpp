#include "session_resume.hpp"
#include "json_utils.hpp"

#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal JSONL line parser — extracts only the fields we need.
// ---------------------------------------------------------------------------
struct LogEntry {
    int         turn          = -1;
    std::string persona;       // "yhwh" | "lucifer"
    std::string event;         // empty for turn records, "skip" / "warn" otherwise
    std::string input_text;
    std::string response_text;
    std::string code_type;     // "replace" | "augment" | ""
    bool        code_found    = false;
};

static int parse_int_field(const std::string& line, const std::string& key) {
    return json_get_int(line, key);
}

static bool parse_bool_field(const std::string& line, const std::string& key) {
    std::string needle = "\"" + key + "\":";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    pos += needle.size();
    while (pos < line.size() && line[pos] == ' ') ++pos;
    return line.substr(pos, 4) == "true";
}

static LogEntry parse_line(const std::string& line) {
    LogEntry e;
    e.turn          = parse_int_field(line, "turn");
    e.persona       = json_get_string(line, "persona");
    e.event         = json_get_string(line, "event");
    e.input_text    = json_get_string(line, "input_text");
    e.response_text = json_get_string(line, "response_text");
    e.code_type     = json_get_string(line, "code_type");
    e.code_found    = parse_bool_field(line, "code_found");
    return e;
}

// ---------------------------------------------------------------------------
ResumeState load_resume_state(const std::string& log_path) {
    ResumeState state;

    std::ifstream f(log_path);
    if (!f) return state;   // valid=false

    std::vector<LogEntry> entries;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] != '{') continue;
        auto e = parse_line(line);
        if (e.turn >= 0 && e.event.empty())   // only proper turn records
            entries.push_back(e);
    }

    if (entries.empty()) return state;

    // Sort by turn then yhwh-before-lucifer (stable, log is already ordered)
    std::stable_sort(entries.begin(), entries.end(), [](const LogEntry& a, const LogEntry& b) {
        if (a.turn != b.turn) return a.turn < b.turn;
        // yhwh first within the same turn
        return (a.persona == "yhwh") > (b.persona == "yhwh");
    });

    // Rebuild per-persona histories and derive continuation state
    for (const auto& e : entries) {
        if (e.persona == "yhwh") {
            state.yhwh_history.push_back({"user",      e.input_text});
            state.yhwh_history.push_back({"assistant", e.response_text});
            state.last_yhwh_response = e.response_text;
        } else if (e.persona == "lucifer") {
            state.lucifer_history.push_back({"user",      e.input_text});
            state.lucifer_history.push_back({"assistant", e.response_text});
            state.last_lucifer_response = e.response_text;
        }

        // Track the latest surface write metadata for the summarizer
        if (e.code_found && !e.code_type.empty()) {
            bool is_replace = (e.code_type == "replace");
            if (is_replace) ++state.replace_count;
            else            ++state.augment_count;
            state.last_creator    = e.persona;
            state.last_write_turn = e.turn;
            state.last_was_replace = is_replace;
        }

        state.total_turns = std::max(state.total_turns, e.turn + 1);
    }

    state.valid = true;
    return state;
}
