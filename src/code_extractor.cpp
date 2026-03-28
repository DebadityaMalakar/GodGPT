#include "code_extractor.hpp"
#include <algorithm>
#include <cctype>
#include <string>

static bool icontains(const std::string& haystack, const char* needle) {
    std::string h = haystack.substr(0, 2048);
    std::string lo = h;
    std::transform(lo.begin(), lo.end(), lo.begin(), ::tolower);
    return lo.find(needle) != std::string::npos;
}

// ---------------------------------------------------------------------------
// Repair: close open template literals and append missing </script>.
// Only applied when the block is a <script>...</script> wrapper.
// ---------------------------------------------------------------------------
static std::string repair_script(std::string code) {
    while (!code.empty() && (code.back()=='\n'||code.back()=='\r'||
                              code.back()==' ' ||code.back()=='\t'))
        code.pop_back();

    int backticks=0;
    bool in_line=false, in_block=false;
    for (size_t i=0;i<code.size();++i) {
        char c=code[i];
        if (in_line)  { if(c=='\n') in_line=false; continue; }
        if (in_block) {
            if(c=='*'&&i+1<code.size()&&code[i+1]=='/'){in_block=false;++i;}
            continue;
        }
        if(c=='/'&&i+1<code.size()){
            if(code[i+1]=='/'){in_line=true;continue;}
            if(code[i+1]=='*'){in_block=true;continue;}
        }
        if(c=='`') ++backticks;
    }
    if (backticks%2==1) code+="\n`;\n";

    std::string lo=code;
    std::transform(lo.begin(),lo.end(),lo.begin(),::tolower);
    if(lo.find("<script")!=std::string::npos &&
       lo.find("</script>")==std::string::npos)
        code+="\n</script>";

    return code;
}

// ---------------------------------------------------------------------------
// Salvage truncated code to the last structurally complete top-level block.
//
// Walks forward tracking brace depth. Every time depth returns to 0 after a
// closing brace, that is a complete top-level block — record the position.
// Returns code up to and including the last such position.
//
// Strings/template literals may contain braces that throw off the count —
// acceptable for canvas-heavy JS where braces are almost always structural.
// ---------------------------------------------------------------------------
static std::string salvage_to_last_brace(const std::string& code) {
    int depth=0;
    int last_stable=-1;
    for (int i=0;i<(int)code.size();++i) {
        if      (code[i]=='{') ++depth;
        else if (code[i]=='}') {
            --depth;
            if (depth==0) last_stable=i;
        }
    }
    if (last_stable<0) return {};
    return code.substr(0, last_stable+1);
}

// ---------------------------------------------------------------------------
// Check whether the last non-whitespace character is a valid terminal.
// ---------------------------------------------------------------------------
static bool ends_cleanly(const std::string& code) {
    for (int i=(int)code.size()-1;i>=0;--i) {
        char c=code[i];
        if(c=='\n'||c=='\r'||c==' '||c=='\t') continue;
        return c=='}'||c==';'||c==')'||c=='>'||c=='`'||c==']'||c=='"'||c=='\'';
    }
    return false;
}

// ---------------------------------------------------------------------------
CodeExtractor::Result CodeExtractor::extract(const std::string& response) const {
    Result r{"",false,false,""};

    static const char* FENCES[]={"```html\n","```html\r\n","``` html\n",nullptr};
    size_t fence_start=std::string::npos, content_start=std::string::npos;
    for (const char** f=FENCES;*f;++f) {
        size_t pos=response.find(*f);
        if(pos!=std::string::npos){fence_start=pos;content_start=pos+strlen(*f);break;}
    }
    if(fence_start==std::string::npos){r.rejection_reason="no ```html fence";return r;}

    size_t close_pos=response.find("\n```",content_start);
    std::string code;
    bool truncated=false;

    if(close_pos!=std::string::npos) {
        code=response.substr(content_start,close_pos-content_start);
    } else {
        code=response.substr(content_start);
        truncated=true;
        while(!code.empty()&&(code.back()=='\n'||code.back()=='\r'||
                               code.back()==' ' ||code.back()=='\t'))
            code.pop_back();
    }

    if(code.size()<20){r.rejection_reason="block too short";return r;}

    // ── Truncation handling ────────────────────────────────────────────────
    if(truncated || !ends_cleanly(code)) {
        // Attempt salvage to last complete brace-delimited block
        std::string salvaged=salvage_to_last_brace(code);

        if(salvaged.empty()||salvaged.size()<40) {
            r.rejection_reason="truncated_no_salvage";
            return r;
        }

        // If a draw function is defined but rAF was cut off, append it
        bool has_draw = salvaged.find("function draw")!=std::string::npos;
        bool has_raf  = salvaged.find("requestAnimationFrame")!=std::string::npos;
        if(has_draw && !has_raf)
            salvaged+="\nrequestAnimationFrame(draw);";

        printf("  [Extractor] Salvaged %zu/%zu chars%s.\n",
               salvaged.size(), code.size(),
               (has_draw&&!has_raf) ? " + rAF appended" : "");

        code=salvaged;
        r.rejection_reason="truncated_salvaged";   // note even though found=true
    }

    // Repair script wrapper if present
    code=repair_script(code);

    // Detect REPLACE vs AUGMENT
    std::string head=code.substr(0,std::min(code.size(),size_t(256)));
    bool is_replace=head.find("<!-- REPLACE -->")!=std::string::npos;
    bool is_augment=head.find("<!-- AUGMENT -->")!=std::string::npos;
    if(!is_replace&&!is_augment) is_augment=true;

    // Validate
    if(is_replace&&!icontains(code,"<html")) {
        r.rejection_reason="REPLACE missing <html";return r;
    }
    if(is_augment) {
        bool has_html=icontains(code,"<script")||icontains(code,"<style")||
                      icontains(code,"<div")||icontains(code,"<canvas");
        // Also accept raw JS (doesn't start with '<')
        bool raw_js=!code.empty()&&code.front()!='<';
        if(!has_html&&!raw_js){
            r.rejection_reason="no recognisable content";return r;
        }
    }

    r.code=std::move(code);
    r.is_replace=is_replace;
    r.found=true;
    return r;
}
