#pragma once
#include "types.hpp"
#include <string>
#include <vector>

class HistoryManager {
public:
    // Add a message to this persona's history.
    void add(const std::string& role, const std::string& content);

    // Return history truncated to at most keep_turns most recent turn-pairs
    // (each pair = 1 user + 1 assistant message).
    std::vector<Message> get(int keep_turns = 6) const;

    int turn_count() const { return turn_count_; }
    void increment_turn()  { ++turn_count_; }

private:
    std::vector<Message> messages_;
    int turn_count_ = 0;
};
