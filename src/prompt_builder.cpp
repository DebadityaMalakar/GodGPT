#include "prompt_builder.hpp"
#include "json_utils.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

PromptBuilder::PromptBuilder(const std::string& system_prompt_path) {
    std::ifstream f(system_prompt_path);
    if (!f)
        throw std::runtime_error("Cannot open system prompt: " + system_prompt_path);
    std::ostringstream ss;
    ss << f.rdbuf();
    system_prompt_ = ss.str();
}

std::string PromptBuilder::build(const std::vector<Message>& history,
                                 const std::string& current_input,
                                 int    max_tokens,
                                 double temperature,
                                 const std::string& surface_context) const {
    // Build the messages array
    std::string messages;
    messages += "    {\"role\":\"system\",\"content\":\"" +
                json_escape(system_prompt_) + "\"}";

    for (const auto& msg : history) {
        messages += ",\n    {\"role\":\"" + msg.role + "\",\"content\":\"" +
                    json_escape(msg.content) + "\"}";
    }

    // Build the user message: surface context (if any) + the actual input
    std::string user_msg;
    if (!surface_context.empty()) {
        user_msg  = surface_context + "\n\n";
        user_msg += "The surface above is the actual current state. "
                    "Write your <script> block to extend it — update your designated style slot, "
                    "draw on the canvas, and manipulate #app. "
                    "Do not reset or erase what exists unless you use <!-- REPLACE --> "
                    "with deliberate intent. Build on what is already there.\n\n";
    }
    user_msg += current_input;

    messages += ",\n    {\"role\":\"user\",\"content\":\"" +
                json_escape(user_msg) + "\"}";

    // Format temperature with enough decimal places
    char temp_buf[32];
    snprintf(temp_buf, sizeof(temp_buf), "%.2f", temperature);

    return std::string("{\n") +
           "  \"model\": \"ignored\",\n" +
           "  \"max_tokens\": " + std::to_string(max_tokens) + ",\n" +
           "  \"temperature\": " + temp_buf + ",\n" +
           "  \"messages\": [\n" +
           messages + "\n" +
           "  ]\n" +
           "}";
}
