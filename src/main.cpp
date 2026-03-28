#include "http_client.hpp"
#include "prompt_builder.hpp"
#include "history_manager.hpp"
#include "json_utils.hpp"
#include "live_server.hpp"
#include "code_extractor.hpp"
#include "surface_writer.hpp"
#include "surface_summarizer.hpp"
#include "logger.hpp"
#include "session_resume.hpp"

#include <windows.h>
#include <csignal>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <sstream>

// ---------------------------------------------------------------------------
// Runtime config (CLI-settable)
// ---------------------------------------------------------------------------
struct Config {
    const char* host        = "localhost";
    const char* port        = "9999";
    const char* yhwh_prompt = "prompts/yhwh.txt";
    const char* luc_prompt  = "prompts/lucifer.txt";
    const char* surface     = "surface/index.html";
    const char* seed        = "The surface is void. The canvas is black. Your style slot is empty. Your script slot is silent. What will you make of it?";

    const char* log_path   = "logs/session.jsonl";

    int    turns        = 20;    // turns per block (continuation interval)
    int    max_tokens   = 2048;  // raised: model is verbose; 900 cuts mid-fence
    int    turn_gap_ms  = 5000;
    int    history_keep = 6;
    int    server_port  = 8081;
    // Auto-derived from max_tokens: assume 2 tok/s (conservative floor) + 60s overhead.
    // Updated automatically when 'tokens' command is used.
    int    http_timeout = 2048 / 2 + 60;   // = 1084s default
    int    time_limit_s = -1;    // -1 = no limit
    double temp_yhwh    = 0.75;
    double temp_lucifer = 0.95;
};

// ---------------------------------------------------------------------------
// Kill switch
// ---------------------------------------------------------------------------
static volatile bool g_kill = false;
static void on_sigint(int) { g_kill = true; }

// ---------------------------------------------------------------------------
// Time-limit parsing  e.g. "2min" "90s" "1hour" "1.5hr"
// Returns seconds, or -1 on failure.
// ---------------------------------------------------------------------------
static int parse_time_limit(const char* arg) {
    if (!arg || !*arg) return -1;
    char* end = nullptr;
    double val = strtod(arg, &end);
    if (end == arg || val <= 0) return -1;
    while (*end == ' ') ++end;
    if      (strncmp(end,"hour",4)==0 || strncmp(end,"hr",2)==0 || strcmp(end,"h")==0)
        return static_cast<int>(val * 3600);
    else if (strncmp(end,"min",3)==0  || strcmp(end,"m")==0)
        return static_cast<int>(val * 60);
    else if (strncmp(end,"sec",3)==0  || strcmp(end,"s")==0)
        return static_cast<int>(val);
    return -1;
}

static std::string format_limit(int s) {
    if (s < 0) return "none";
    char buf[64];
    if      (s >= 3600) snprintf(buf, sizeof(buf), "%.4gh (%.4gmin)", s/3600.0, s/60.0);
    else if (s >= 60)   snprintf(buf, sizeof(buf), "%.4gmin (%ds)",   s/60.0,   s);
    else                snprintf(buf, sizeof(buf), "%ds", s);
    return buf;
}

// ---------------------------------------------------------------------------
// Turn loop helpers
// ---------------------------------------------------------------------------
static void print_separator(int turn, const char* persona) {
    printf("\n+--------------------------------------+\n");
    printf("|  Turn %-3d | %-26s|\n", turn + 1, persona);
    printf("+--------------------------------------+\n");
    fflush(stdout);
}

// Returns {response_text, raw_json}. Both empty on skip.
static std::pair<std::string,std::string>
run_half_turn(HttpClient& http,
              PromptBuilder& builder,
              HistoryManager& history,
              const std::string& input,
              double temperature,
              int turn, const char* persona,
              const Config& cfg,
              Logger& logger,
              const std::string& surface_context = "") {
    print_separator(turn, persona);
    printf("  Generating...\n");
    fflush(stdout);

    std::string payload = builder.build(history.get(cfg.history_keep),
                                        input, cfg.max_tokens, temperature,
                                        surface_context);

    auto t0  = std::chrono::steady_clock::now();
    std::string raw = http.post_with_retry("/v1/chat/completions", payload);
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - t0).count();

    if (raw.size() < 20) {
        printf("  [SKIP] No response from server.\n");
        fflush(stdout);
        logger.log_skip(turn, persona, "empty_response");
        return {"", ""};
    }

    std::string response = parse_completion(raw);
    if (response.empty()) {
        printf("  [SKIP] Could not parse content.\n");
        fflush(stdout);
        logger.log_skip(turn, persona, "parse_failed");
        return {"", ""};
    }

    auto usage = parse_usage(raw);
    printf("  [%lldms | %d tok]\n\n", ms, usage.completion_tokens);
    printf("%s\n", response.c_str());
    fflush(stdout);

    history.add("user", input);
    history.add("assistant", response);
    return {response, raw};
}

// ---------------------------------------------------------------------------
// Dialectic loop — runs one block of cfg.turns turns.
// Returns total turns completed across all blocks.
// ---------------------------------------------------------------------------
static void run_dialectic(const Config& cfg,
                           const ResumeState* resume = nullptr) {
    HttpClient        http(cfg.host, cfg.port, cfg.http_timeout);
    CodeExtractor     extractor;
    SurfaceWriter     surface(cfg.surface);
    SurfaceSummarizer summarizer(cfg.surface);
    Logger            logger(cfg.log_path);

    PromptBuilder yhwh_builder(cfg.yhwh_prompt);
    PromptBuilder lucifer_builder(cfg.luc_prompt);

    HistoryManager yhwh_history;
    HistoryManager lucifer_history;

    // Restore state from a previous session if resuming
    if (resume && resume->valid) {
        for (const auto& m : resume->yhwh_history)    yhwh_history.add(m.role, m.content);
        for (const auto& m : resume->lucifer_history)  lucifer_history.add(m.role, m.content);
        if (resume->replace_count > 0 || resume->augment_count > 0)
            summarizer.record_write(resume->last_creator,
                                    resume->last_was_replace,
                                    resume->last_write_turn);
        printf("[GodGPT] Resumed from turn %d. YHWH history: %zu msgs, Lucifer: %zu msgs.\n",
               resume->total_turns,
               resume->yhwh_history.size(),
               resume->lucifer_history.size());
    }

    LiveServer server(cfg.surface, cfg.server_port);
    server.start();

    using clock = std::chrono::steady_clock;
    auto start  = clock::now();

    auto time_expired = [&]() -> bool {
        if (cfg.time_limit_s <= 0) return false;
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                           clock::now() - start).count();
        if (elapsed >= cfg.time_limit_s) {
            printf("\n[GodGPT] Time limit reached (%llds elapsed).\n", elapsed);
            return true;
        }
        return false;
    };

    std::string yhwh_response   = resume ? resume->last_yhwh_response    : "";
    std::string lucifer_response = resume ? resume->last_lucifer_response : "";
    int total_turns = resume ? resume->total_turns : 0;
    bool keep_going = true;

    while (keep_going && !g_kill && !time_expired()) {
        // ── one block of cfg.turns turns ─────────────────────────────────
        for (int t = 0; t < cfg.turns && !g_kill && !time_expired(); ++t, ++total_turns) {

            auto write_surface = [&](const std::string& response,
                                     const std::string& persona, int turn)
                                     -> CodeExtractor::Result {
                auto result = extractor.extract(response);
                if (!result.found) {
                    printf("  [Surface] No code block (%s).\n",
                           result.rejection_reason.c_str());
                    fflush(stdout);
                    return result;
                }
                try {
                    if (result.is_replace) {
                        surface.replace(result.code);
                        printf("  [Surface] REPLACE written.\n");
                    } else {
                        surface.augment(result.code, turn, persona);
                        printf("  [Surface] AUGMENT injected%s.\n",
                               result.rejection_reason=="truncated_salvaged"
                               ? " (salvaged)" : "");
                    }
                    summarizer.record_write(persona, result.is_replace, turn);
                    server.bump_version();
                } catch (const std::exception& e) {
                    printf("  [Surface] Write failed: %s\n", e.what());
                }
                fflush(stdout);
                return result;
            };

            // YHWH
            std::string yhwh_input = (total_turns == 0)
                ? cfg.seed
                : (lucifer_response.empty() ? cfg.seed : lucifer_response);

            std::string surface_ctx = summarizer.summarize();
            auto [yr, yraw] = run_half_turn(http, yhwh_builder, yhwh_history,
                                             yhwh_input, cfg.temp_yhwh,
                                             total_turns, "YHWH", cfg, logger,
                                             surface_ctx);
            yhwh_response = yr;
            if (!yr.empty()) {
                auto ex = write_surface(yr, "YHWH", total_turns);
                auto usage = parse_usage(yraw);
                TurnRecord rec;
                rec.turn               = total_turns;
                rec.persona            = "yhwh";
                rec.generation_ms      = usage.predicted_ms;
                rec.prompt_tokens      = usage.prompt_tokens;
                rec.completion_tokens  = usage.completion_tokens;
                rec.code_found         = ex.found;
                rec.code_type          = ex.found ? (ex.is_replace ? "replace" : "augment") : "";
                rec.rejection_reason   = ex.rejection_reason;
                rec.input_text         = yhwh_input;
                rec.response_text      = yr;
                rec.code_block         = ex.found ? ex.code : "";
                logger.log_turn(rec);
            }

            if (g_kill || time_expired()) goto done;
            Sleep(cfg.turn_gap_ms);

            // LUCIFER
            std::string lucifer_input = yhwh_response.empty()
                ? yhwh_input : yhwh_response;

            surface_ctx = summarizer.summarize();  // re-summarize after YHWH wrote
            auto [lr, lraw] = run_half_turn(http, lucifer_builder, lucifer_history,
                                             lucifer_input, cfg.temp_lucifer,
                                             total_turns, "LUCIFER", cfg, logger,
                                             surface_ctx);
            lucifer_response = lr;
            if (!lr.empty()) {
                auto ex = write_surface(lr, "LUCIFER", total_turns);
                auto usage = parse_usage(lraw);
                TurnRecord rec;
                rec.turn               = total_turns;
                rec.persona            = "lucifer";
                rec.generation_ms      = usage.predicted_ms;
                rec.prompt_tokens      = usage.prompt_tokens;
                rec.completion_tokens  = usage.completion_tokens;
                rec.code_found         = ex.found;
                rec.code_type          = ex.found ? (ex.is_replace ? "replace" : "augment") : "";
                rec.rejection_reason   = ex.rejection_reason;
                rec.input_text         = lucifer_input;
                rec.response_text      = lr;
                rec.code_block         = ex.found ? ex.code : "";
                logger.log_turn(rec);
            }

            if (g_kill || time_expired()) goto done;
            Sleep(cfg.turn_gap_ms);
        }

        // ── continuation prompt ───────────────────────────────────────────
        if (!g_kill && !time_expired()) {
            printf("\n[GodGPT] %d turns complete. Continue for %d more? [y/n]: ",
                   total_turns, cfg.turns);
            fflush(stdout);
            char c = 0;
            if (scanf_s(" %c", &c, 1) != 1 || (c != 'y' && c != 'Y'))
                keep_going = false;
        }
    }

done:
    printf("\n[GodGPT] Session ended. Total turns: %d\n", total_turns);
    server.stop();
}

// ---------------------------------------------------------------------------
// CLI
// ---------------------------------------------------------------------------
static void print_banner() {
    printf("\n");
    printf("  +==========================================+\n");
    printf("  |    GodGPT  --  Dialectic Engine         |\n");
    printf("  |    The Theological Argument Machine      |\n");
    printf("  +==========================================+\n\n");
}

static void print_menu(const Config& cfg) {
    printf("  Commands:\n");
    printf("    start           begin the dialectic\n");
    printf("    resume          continue from last session log\n");
    printf("    turns  <n>      turns per block        [%d]\n",   cfg.turns);
    printf("    tokens <n>      max tokens per reply   [%d]\n",   cfg.max_tokens);
    printf("    limit  <val>    time limit             [%s]\n",   format_limit(cfg.time_limit_s).c_str());
    printf("    port   <n>      surface server port    [%d]\n",   cfg.server_port);
    printf("    help            show this menu\n");
    printf("    exit            quit\n\n");
}

static void run_cli(Config& cfg) {
    print_banner();
    print_menu(cfg);

    char line[256];
    while (!g_kill) {
        printf("godgpt> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) break;

        // strip trailing newline
        size_t len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r'))
            line[--len] = '\0';

        // tokenise: first word = command, rest = argument
        char* cmd = line;
        while (*cmd == ' ') ++cmd;           // leading whitespace
        char* arg = cmd;
        while (*arg && *arg != ' ') ++arg;   // end of command word
        if (*arg) { *arg = '\0'; ++arg; }
        while (*arg == ' ') ++arg;           // leading whitespace on arg

        if (strcmp(cmd, "start") == 0) {
            run_dialectic(cfg);
            printf("\n");
            print_menu(cfg);

        } else if (strcmp(cmd, "resume") == 0) {
            printf("  Loading session log: %s\n", cfg.log_path);
            ResumeState rs = load_resume_state(cfg.log_path);
            if (!rs.valid) {
                printf("  No resumable session found in log.\n");
                continue;
            }
            printf("  Resuming from turn %d...\n\n", rs.total_turns);
            run_dialectic(cfg, &rs);
            printf("\n");
            print_menu(cfg);

        } else if (strcmp(cmd, "turns") == 0) {
            int n = atoi(arg);
            if (n < 1) { printf("  Usage: turns <n>  (n >= 1)\n"); continue; }
            cfg.turns = n;
            printf("  Turns per block set to %d.\n", n);

        } else if (strcmp(cmd, "tokens") == 0) {
            int n = atoi(arg);
            if (n < 64) { printf("  Usage: tokens <n>  (n >= 64)\n"); continue; }
            cfg.max_tokens  = n;
            cfg.http_timeout = n / 2 + 60;
            printf("  Max tokens set to %d (HTTP timeout auto-set to %ds).\n",
                   n, cfg.http_timeout);

        } else if (strcmp(cmd, "limit") == 0) {
            if (!*arg) {
                cfg.time_limit_s = -1;
                printf("  Time limit removed.\n");
                continue;
            }
            int s = parse_time_limit(arg);
            if (s < 0) {
                printf("  Bad value. Examples: 2min  90s  1hour  1.5hr\n");
                continue;
            }
            cfg.time_limit_s = s;
            printf("  Time limit set to %s.\n", format_limit(s).c_str());

        } else if (strcmp(cmd, "port") == 0) {
            int n = atoi(arg);
            if (n < 1024 || n > 65535) { printf("  Usage: port <1024-65535>\n"); continue; }
            cfg.server_port = n;
            printf("  Server port set to %d.\n", n);

        } else if (strcmp(cmd, "help") == 0 || strcmp(cmd, "?") == 0) {
            print_menu(cfg);

        } else if (strcmp(cmd, "exit") == 0 || strcmp(cmd, "quit") == 0) {
            break;

        } else if (*cmd) {
            printf("  Unknown command '%s'. Type 'help'.\n", cmd);
        }
    }
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------
int main(int argc, char* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    std::signal(SIGINT, on_sigint);

    Config cfg;

    // Pre-configure from command-line args (CLI can override later)
    for (int i = 1; i < argc - 1; ++i) {
        if (strcmp(argv[i], "--limit") == 0) {
            int s = parse_time_limit(argv[i + 1]);
            if (s < 0) {
                fprintf(stderr, "Bad --limit value: '%s'\n"
                                "Examples: 2min  90s  1hour\n", argv[i+1]);
                return 1;
            }
            cfg.time_limit_s = s;
        }
    }

    run_cli(cfg);
    return 0;
}
