#include "surface_writer.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

SurfaceWriter::SurfaceWriter(const std::string& surface_path)
    : surface_path_(surface_path),
      temp_path_(surface_path + ".tmp") {}

void SurfaceWriter::atomic_write(const std::string& content) {
    {
        std::ofstream f(temp_path_, std::ios::binary);
        if (!f) throw std::runtime_error("Cannot write temp file: " + temp_path_);
        f << content;
    }
    if (std::rename(temp_path_.c_str(), surface_path_.c_str()) != 0) {
        std::ofstream dst(surface_path_, std::ios::binary);
        std::ifstream src(temp_path_,    std::ios::binary);
        dst << src.rdbuf();
        std::remove(temp_path_.c_str());
    }
}

static std::string repair_html(std::string html) {
    if (html.find("</body>") == std::string::npos) html += "\n</body>";
    if (html.find("</html>") == std::string::npos) html += "\n</html>";
    return html;
}

void SurfaceWriter::replace(const std::string& html) {
    atomic_write(repair_html(html));
}

// ---------------------------------------------------------------------------
// Returns true if content starts with '<' (HTML/CSS fragment).
// ---------------------------------------------------------------------------
static bool is_html_content(const std::string& s) {
    for (char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) continue;
        return c == '<';
    }
    return false;
}

// ---------------------------------------------------------------------------
// Detect if content is a <script>...</script> block.
// Returns true and sets inner_start/inner_end to the JS content bounds.
// ---------------------------------------------------------------------------
static bool is_script_block(const std::string& s,
                             size_t& inner_start, size_t& inner_end) {
    std::string lo = s;
    std::transform(lo.begin(), lo.end(), lo.begin(), ::tolower);

    size_t tag_start = lo.find("<script");
    if (tag_start == std::string::npos) return false;

    size_t tag_close = lo.find('>', tag_start);
    if (tag_close == std::string::npos) return false;

    size_t close_tag = lo.find("</script>", tag_close);
    if (close_tag == std::string::npos) {
        // closing tag missing — treat everything after > as inner content
        inner_start = tag_close + 1;
        inner_end   = s.size();
    } else {
        inner_start = tag_close + 1;
        inner_end   = close_tag;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Build a scope-isolated injection tag for a JS payload.
//
// Every injected script is wrapped in an IIFE so that top-level const/let/var
// declarations don't collide across turns. Without this, each new block that
// declares `const c = getElementById('firmament')` throws a redeclaration
// error because all inline <script> blocks share the same global scope.
//
//   (()=>{ try{ <inner> }catch(e){...} })();
// ---------------------------------------------------------------------------
static std::string make_iife(const std::string& inner_js, int turn) {
    return "\n<script>\n"
           "(()=>{\n"
           "try{\n" +
           inner_js +
           "\n}catch(e){"
           "console.error('[GodGPT t" + std::to_string(turn) + "]',e);}"
           "\n})();\n"
           "</script>\n";
}

// ---------------------------------------------------------------------------
void SurfaceWriter::augment(const std::string& content, int turn,
                            const std::string& persona) {
    std::ifstream f(surface_path_);
    if (!f) throw std::runtime_error("Cannot read surface: " + surface_path_);
    std::ostringstream ss;
    ss << f.rdbuf();
    std::string html = ss.str();
    f.close();

    html = repair_html(html);

    std::string tag;

    size_t inner_start = 0, inner_end = 0;
    if (is_script_block(content, inner_start, inner_end)) {
        // Extract inner JS and re-wrap in a scoped IIFE.
        // This fixes the `const c` / `const x` redeclaration problem — each
        // turn's drawing code runs in its own closure, not the global scope.
        std::string inner = content.substr(inner_start, inner_end - inner_start);
        tag = make_iife(inner, turn);
    } else if (is_html_content(content)) {
        // CSS <style> block or raw HTML fragment — inject directly, no wrapping
        tag = "\n" + content + "\n";
    } else {
        // Raw JS (no enclosing script tag) — wrap in IIFE
        tag = make_iife(content, turn);
    }

    // Orchestrator owns the turn counter — models never spend tokens on it
    std::string counter =
        "<script>document.getElementById('turn-counter').textContent='"
        + std::to_string(turn) + "/" + persona + "';</script>\n";

    std::string inject = tag + counter;
    size_t pos = html.rfind("</body>");
    if (pos != std::string::npos)
        html.insert(pos, inject);
    else
        html += inject;

    atomic_write(html);
}
