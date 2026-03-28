#pragma once
#include "types.hpp"
#include <string>
#include <vector>

class PromptBuilder {
public:
    // Loads the system prompt from file on construction.
    explicit PromptBuilder(const std::string& system_prompt_path);

    // Build a JSON request body for /v1/chat/completions.
    //   history       — prior user/assistant turns for this persona
    //   current_input — the message to respond to now
    //   max_tokens    — hard output cap
    //   temperature   — sampling temperature
    // surface_context is injected before current_input so the model
    // responds to the actual surface state, not an imagined one.
    std::string build(const std::vector<Message>& history,
                      const std::string& current_input,
                      int    max_tokens      = 900,
                      double temperature     = 0.85,
                      const std::string& surface_context = "") const;

private:
    std::string system_prompt_;
};
