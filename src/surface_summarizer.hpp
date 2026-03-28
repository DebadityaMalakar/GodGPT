#pragma once
#include <string>

class SurfaceSummarizer {
public:
    explicit SurfaceSummarizer(const std::string& surface_path);

    // Call immediately after every surface write.
    void record_write(const std::string& persona, bool is_replace, int turn);

    // Returns a compact plain-text digest for injection into the next prompt.
    std::string summarize() const;

private:
    std::string surface_path_;

    // Running state — updated on record_write
    int         replace_count_  = 0;
    int         augment_count_  = 0;
    std::string last_creator_;
    int         last_turn_      = -1;
    bool        last_was_replace_ = false;
};
