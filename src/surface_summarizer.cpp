#include "surface_summarizer.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static std::string read_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s;
}

// Count non-overlapping occurrences of needle in haystack
static int count_occurrences(const std::string& hay, const std::string& needle) {
    int count = 0;
    size_t pos = 0;
    while ((pos = hay.find(needle, pos)) != std::string::npos) {
        ++count;
        pos += needle.size();
    }
    return count;
}

// Extract value of a CSS property from an inline style or <style> block.
// Returns first match or empty string.
static std::string extract_css_value(const std::string& html,
                                     const std::string& prop) {
    std::string lo = to_lower(html);
    std::string p  = to_lower(prop) + ":";
    size_t pos = lo.find(p);
    if (pos == std::string::npos) return {};
    pos += p.size();
    while (pos < lo.size() && lo[pos] == ' ') ++pos;
    size_t end = lo.find_first_of(";}\n\"'", pos);
    if (end == std::string::npos) end = std::min(lo.size(), pos + 32);
    std::string val = html.substr(pos, end - pos);
    // trim trailing whitespace
    while (!val.empty() && (val.back() == ' ' || val.back() == '\r'))
        val.pop_back();
    return val;
}

// Rough node count: count opening tags (< followed by a letter)
static int count_nodes(const std::string& html) {
    int count = 0;
    for (size_t i = 0; i + 1 < html.size(); ++i) {
        if (html[i] == '<' && std::isalpha(static_cast<unsigned char>(html[i+1])))
            ++count;
    }
    return count;
}

// Find the most common non-structural tag
static std::string dominant_tag(const std::string& html) {
    static const char* TAGS[] = {
        "canvas", "div", "svg", "path", "circle", "rect",
        "span", "p", "section", "article", nullptr
    };
    std::string lo = to_lower(html);
    const char* best = nullptr;
    int best_count = 0;
    for (const char** t = TAGS; *t; ++t) {
        std::string needle = std::string("<") + *t;
        int c = count_occurrences(lo, needle);
        if (c > best_count) { best_count = c; best = *t; }
    }
    return best ? best : "none";
}

// Scan script content for behaviour keywords
static std::string detect_behaviors(const std::string& html) {
    static const struct { const char* kw; const char* label; } BEHAVIORS[] = {
        {"requestanimationframe", "animation-loop"},
        {"setinterval",           "interval-loop"},
        {"math.random",           "randomness"},
        {"particle",              "particles"},
        {"glitch",                "glitch"},
        {"canvas",                "canvas-drawing"},
        {"webgl",                 "webgl"},
        {"audio",                 "audio"},
        {"oscillator",            "oscillator"},
        {"recursion",             "recursion"},
        {"fractal",               "fractal"},
        {"vortex",                "vortex"},
        {nullptr, nullptr}
    };
    std::string lo = to_lower(html);
    std::string result;
    for (auto* b = BEHAVIORS; b->kw; ++b) {
        if (lo.find(b->kw) != std::string::npos) {
            if (!result.empty()) result += ", ";
            result += b->label;
        }
    }
    return result.empty() ? "none detected" : result;
}

// Entropy signal: ratio of chaos-keywords to order-keywords
static std::string entropy_signal(const std::string& html) {
    std::string lo = to_lower(html);
    int chaos = count_occurrences(lo, "random")   +
                count_occurrences(lo, "glitch")   +
                count_occurrences(lo, "noise")    +
                count_occurrences(lo, "mutate")   +
                count_occurrences(lo, "corrupt")  +
                count_occurrences(lo, "shadow");
    int order = count_occurrences(lo, "symmetr")  +
                count_occurrences(lo, "grid")     +
                count_occurrences(lo, "mandala")  +
                count_occurrences(lo, "golden")   +
                count_occurrences(lo, "pattern")  +
                count_occurrences(lo, "geometry");
    if (chaos == 0 && order == 0) return "VOID";
    if (chaos > order * 2)        return "HIGH";
    if (chaos > order)            return "MEDIUM";
    return "LOW";
}

// Extract <title> content
static std::string extract_title(const std::string& html) {
    size_t s = html.find("<title>");
    if (s == std::string::npos) s = html.find("<title ");
    if (s == std::string::npos) return {};
    size_t c = html.find('>', s);
    if (c == std::string::npos) return {};
    size_t e = html.find("</title>", c);
    if (e == std::string::npos) return {};
    return html.substr(c + 1, e - c - 1);
}

// Collect notable element IDs (first 5)
static std::string collect_ids(const std::string& html) {
    std::string result;
    int count = 0;
    size_t pos = 0;
    while (count < 5 && (pos = html.find("id=\"", pos)) != std::string::npos) {
        pos += 4;
        size_t end = html.find('"', pos);
        if (end == std::string::npos) break;
        if (!result.empty()) result += ", ";
        result += "#" + html.substr(pos, end - pos);
        pos = end + 1;
        ++count;
    }
    return result.empty() ? "none" : result;
}

// ---------------------------------------------------------------------------
// SurfaceSummarizer
// ---------------------------------------------------------------------------
SurfaceSummarizer::SurfaceSummarizer(const std::string& surface_path)
    : surface_path_(surface_path) {}

void SurfaceSummarizer::record_write(const std::string& persona,
                                     bool is_replace, int turn) {
    last_creator_    = persona;
    last_turn_       = turn;
    last_was_replace_ = is_replace;
    if (is_replace) ++replace_count_;
    else            ++augment_count_;
}

std::string SurfaceSummarizer::summarize() const {
    std::string html = read_file(surface_path_);
    if (html.empty())
        return "Current Surface State: [surface file not readable]";

    int script_count = count_occurrences(to_lower(html), "<script");
    int node_count   = count_nodes(html);
    int total_writes = replace_count_ + augment_count_;
    double script_density = node_count > 0
        ? static_cast<double>(script_count) / node_count : 0.0;

    std::string bg     = extract_css_value(html, "background");
    if (bg.empty()) bg = extract_css_value(html, "background-color");
    if (bg.empty()) bg = "unknown";

    std::string title     = extract_title(html);
    std::string dom_tag   = dominant_tag(html);
    std::string behaviors = detect_behaviors(html);
    std::string entropy   = entropy_signal(html);
    std::string ids       = collect_ids(html);
    bool has_canvas       = to_lower(html).find("<canvas") != std::string::npos;

    char buf[2048];
    snprintf(buf, sizeof(buf),
        "=== Current Surface State ===\n"
        "Title: %s\n"
        "Background: %s\n"
        "Has canvas: %s\n"
        "Notable element IDs: %s\n"
        "Dominant tag: <%s>\n"
        "Node count: ~%d\n"
        "Script blocks: %d (density: %.2f)\n"
        "Detected behaviours: %s\n"
        "Last write: %s on turn %d (%s)\n"
        "Write history: %d REPLACE, %d AUGMENT (%d total)\n"
        "Entropy signal: %s\n"
        "%s"
        "=== End Surface State ===",
        title.empty() ? "untitled" : title.c_str(),
        bg.c_str(),
        has_canvas ? "yes" : "no",
        ids.c_str(),
        dom_tag.c_str(),
        node_count,
        script_count, script_density,
        behaviors.c_str(),
        last_creator_.empty() ? "none" : last_creator_.c_str(),
        last_turn_,
        last_was_replace_ ? "REPLACE" : "AUGMENT",
        replace_count_, augment_count_, total_writes,
        entropy.c_str(),
        (script_count > 8 ?
            "WARNING: Surface saturation high. Consider REPLACE to restore coherence.\n"
            : "")
    );

    return buf;
}
