#pragma once
#include <string>

class CodeExtractor {
public:
    struct Result {
        std::string code;
        bool        is_replace;   // true = REPLACE, false = AUGMENT
        bool        found;
        std::string rejection_reason;
    };

    // Extract the first ```html ... ``` block from a model response.
    // Handles unclosed fences (uses everything to end of string).
    // Validates the block before returning found=true.
    Result extract(const std::string& response) const;
};
