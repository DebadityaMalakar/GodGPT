#pragma once
#include <string>

struct Message {
    std::string role;    // "system" | "user" | "assistant"
    std::string content;
};
