#include "history_manager.hpp"

void HistoryManager::add(const std::string& role, const std::string& content) {
    messages_.push_back({role, content});
}

std::vector<Message> HistoryManager::get(int keep_turns) const {
    // Each turn = 2 messages (user + assistant).
    // Keep the most recent keep_turns pairs.
    int max_msgs = keep_turns * 2;
    if (static_cast<int>(messages_.size()) <= max_msgs)
        return messages_;

    return std::vector<Message>(messages_.end() - max_msgs, messages_.end());
}
