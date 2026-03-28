#pragma once
#include "types.hpp"
#include <string>
#include <vector>

struct ResumeState {
    std::vector<Message> yhwh_history;
    std::vector<Message> lucifer_history;
    int         total_turns        = 0;
    std::string last_yhwh_response;
    std::string last_lucifer_response;
    // Summarizer state
    int         replace_count      = 0;
    int         augment_count      = 0;
    std::string last_creator;
    int         last_write_turn    = -1;
    bool        last_was_replace   = false;

    bool valid = false;   // false if log was empty or unreadable
};

// Read a JSONL session log and reconstruct enough state to continue the
// dialectic from where it left off.
ResumeState load_resume_state(const std::string& log_path);
