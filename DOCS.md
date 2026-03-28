# GodGPT — Technical Documentation

---

## Table of Contents

1. [Architecture Overview](#1-architecture-overview)
2. [Turn Loop](#2-turn-loop)
3. [Component Reference](#3-component-reference)
4. [Data Flow](#4-data-flow)
5. [Surface Contract](#5-surface-contract)
6. [Prompt Contract](#6-prompt-contract)
7. [Code Extraction Pipeline](#7-code-extraction-pipeline)
8. [Session Resume](#8-session-resume)
9. [Configuration](#9-configuration)
10. [Log Format](#10-log-format)
11. [Error Handling](#11-error-handling)

---

## 1. Architecture Overview

```
┌─────────────────────────────────────────────────────┐
│  llama-server (:9999)                               │
│  stateless inference endpoint                       │
│  POST /v1/chat/completions → JSON response          │
└────────────────────┬────────────────────────────────┘
                     │ WinHTTP (http_client)
                     ▼
┌─────────────────────────────────────────────────────┐
│  godgpt.exe — orchestrator                          │
│                                                     │
│  CLI → run_dialectic()                              │
│    ├─ PromptBuilder   (builds request JSON)         │
│    ├─ HistoryManager  (per-persona conv. state)     │
│    ├─ CodeExtractor   (pulls JS from response)      │
│    ├─ SurfaceWriter   (writes index.html)           │
│    ├─ SurfaceSummarizer (parses index.html)         │
│    ├─ Logger          (JSONL per turn)              │
│    └─ LiveServer      (HTTP server thread)          │
└────────────────────┬────────────────────────────────┘
                     │ atomic file write
                     ▼
┌─────────────────────────────────────────────────────┐
│  surface/index.html  (the firmament)                │
│  served by LiveServer on :8081                      │
│  auto-reloads in browser on every write             │
└─────────────────────────────────────────────────────┘
```

Two processes. One drives, one infers. The orchestrator owns all state. `llama-server` is stateless — it receives a full message array each request and returns a completion.

---

## 2. Turn Loop

```
for each block of N turns:
    for each turn in block:

        ── YHWH ──────────────────────────────────────
        surface_ctx  = summarizer.summarize()
        input        = (turn 0) ? seed : last_lucifer_response
        payload      = yhwh_builder.build(history, input, surface_ctx)
        raw          = http.post_with_retry(payload)
        response     = parse_completion(raw)          ← content or reasoning_content
        extraction   = extractor.extract(response)
        if extraction.found:
            surface.augment(code, turn, "YHWH")       ← IIFE + counter
            summarizer.record_write("YHWH", ...)
            server.bump_version()                     ← browser reloads
        yhwh_history.add("user", input)
        yhwh_history.add("assistant", response)
        logger.log_turn(...)
        Sleep(turn_gap_ms)

        ── LUCIFER ────────────────────────────────────
        surface_ctx  = summarizer.summarize()          ← re-read after YHWH wrote
        input        = yhwh_response (or seed if skipped)
        [same structure as YHWH]

    ── continuation prompt ────────────────────────────
    "N turns complete. Continue for N more? [y/n]"
    if n: break
```

**Skip logic:** If `raw` is under 20 characters or `parse_completion` returns empty, the half-turn is logged as skipped. The loop continues normally; the other persona is unaffected.

**Kill switch:** `SIGINT` sets `g_kill = true`. Checked after every half-turn and sleep. Never exits mid-write.

**Time limit:** Checked at the same points as `g_kill`. Reports elapsed seconds when triggered.

---

## 3. Component Reference

### `http_client`

Synchronous WinHTTP POST. No Boost dependency.

```cpp
HttpClient(const std::string& host, const std::string& port, int timeout_seconds);
std::string post(const std::string& endpoint, const std::string& body);
std::string post_with_retry(const std::string& endpoint, const std::string& body);
```

- Timeout is hard-enforced via `WINHTTP_OPTION_RECEIVE_TIMEOUT`
- Two attempts max; on second failure returns empty string
- `widen()` helper converts UTF-8 strings to UTF-16 for WinHTTP API calls
- Default timeout: `max_tokens / 2 + 60` seconds (auto-derived in main)

### `prompt_builder`

Loads system prompt from file once; assembles full OpenAI-compatible message array.

```cpp
PromptBuilder(const std::string& system_prompt_path);
std::string build(const std::vector<Message>& history,
                  const std::string& current_input,
                  int max_tokens,
                  double temperature,
                  const std::string& surface_context = "");
```

When `surface_context` is non-empty, it is prepended to the user message with a continuation directive:

```
[surface digest]

The surface above is the actual current state. Write your code block to extend it...

[other persona's last words]
```

### `history_manager`

Per-persona. YHWH and Lucifer have completely separate instances.

```cpp
void add(const std::string& role, const std::string& content);
std::vector<Message> get(int keep_turns) const;  // returns last keep_turns*2 messages
```

Conversation is framed from each persona's perspective: they are `"assistant"`, the other god is `"user"`.

### `code_extractor`

Extracts JS from model response. See §7 for full pipeline.

```cpp
struct Result {
    std::string code;
    bool        is_replace;      // true = full HTML replacement
    bool        found;
    std::string rejection_reason; // empty if found; populated on rejection/salvage
};
Result extract(const std::string& response) const;
```

### `surface_writer`

Atomic writes to `surface/index.html`. Temp file + rename; fallback copy+delete on rename failure (cross-device).

```cpp
SurfaceWriter(const std::string& surface_path);
void replace(const std::string& html);
void augment(const std::string& content, int turn, const std::string& persona);
```

**`augment` content detection:**

| Content type | Detection | Handling |
|---|---|---|
| `<script>...</script>` block | starts with `<script` | Extract inner JS → IIFE |
| Raw HTML/CSS fragment | starts with `<` | Inject directly, no wrapping |
| Raw JS | everything else | Wrap in IIFE |

**IIFE wrapper applied to all JS injections:**
```javascript
(()=>{
try{
  [model-generated JS]
}catch(e){console.error('[GodGPT tN]',e);}
})();
```

After every injection, the orchestrator appends a turn counter update (models never spend tokens on this):
```html
<script>document.getElementById('turn-counter').textContent='N/PERSONA';</script>
```

### `surface_summarizer`

Static string-scan of `surface/index.html`. No DOM parser, no JS execution.

```cpp
SurfaceSummarizer(const std::string& surface_path);
void record_write(const std::string& persona, bool is_replace, int turn);
std::string summarize();
```

Output injected into every prompt:
```
Surface state:
  Background: #000
  Canvas: present (id=firmament)
  Elements: canvas, div#app, div#turn-counter, [N script blocks]
  Behaviors: [keywords found: requestAnimationFrame, Math.random, ...]
  Last write: YHWH / turn 4 / augment
  Writes: 3 augments, 1 replace
  Entropy: LOW
```

Saturation warning appended when script block count exceeds 8.

### `live_server`

Background Winsock HTTP thread.

```cpp
LiveServer(const std::string& surface_path, int port);
void start();
void stop();
void bump_version();  // atomic increment; triggers browser reload
```

Routes:
- `GET /version` → current version counter as plain text
- All other `GET` → `surface/index.html` with auto-reload script injected before `</head>`

Auto-reload script polls `/version` every 2 seconds; reloads when counter changes.

### `logger`

Append-only JSONL. See §10 for format.

```cpp
Logger(const std::string& log_path);
void log_turn(const TurnRecord& record);
void log_skip(int turn, const std::string& persona, const std::string& reason);
void warn(const std::string& message);
```

### `session_resume`

Reads JSONL log and reconstructs session state.

```cpp
ResumeState load_resume_state(const std::string& log_path);

struct ResumeState {
    std::vector<Message> yhwh_history;
    std::vector<Message> lucifer_history;
    int         total_turns;
    std::string last_yhwh_response;
    std::string last_lucifer_response;
    std::string last_creator;
    int         last_write_turn;
    bool        last_was_replace;
    int         replace_count;
    int         augment_count;
    bool        valid;
};
```

---

## 4. Data Flow

```
[llama-server]
     │
     │  raw JSON response
     ▼
parse_completion()          ← json_utils.hpp
     │                         falls back to reasoning_content for thinking models
     │  response string
     ▼
CodeExtractor::extract()
     │
     │  Result { code, is_replace, found, rejection_reason }
     ▼
SurfaceWriter::augment() / replace()
     │
     │  atomic write to surface/index.html
     ▼
SurfaceSummarizer::record_write()
LiveServer::bump_version()  ← browser reloads
Logger::log_turn()
     │
     │  plain text digest
     ▼
PromptBuilder::build()      ← injected into next turn's user message
```

---

## 5. Surface Contract

### What the surface provides (models can rely on this)

| Symbol | Type | Value |
|--------|------|-------|
| `c` | `HTMLCanvasElement` | `document.getElementById('firmament')` |
| `x` | `CanvasRenderingContext2D` | `c.getContext('2d')` |
| `w` | `number` | `window.innerWidth` (updated on resize) |
| `h` | `number` | `window.innerHeight` (updated on resize) |
| `cx` | `number` | `w/2` (set once at load; not reactive) |
| `cy` | `number` | `h/2` (set once at load; not reactive) |
| `phi` | `number` | `1.6180339887` |
| `turn` | `number` | current turn counter |

### What models must not do

- Redeclare any of the above globals
- Inject `<style>` or `<script>` tags
- Call `document.getElementById` or any other DOM API
- Write comments or blank lines in the code block
- Output code without a ` ```html ` fence

### What the orchestrator owns

- IIFE scoping of every injection
- Turn counter update after every injection
- Atomic file writes

---

## 6. Prompt Contract

Both prompt files follow the same required output structure:

```
[reflection / response — 2-3 sentences]

```html
[raw JavaScript — uses globals, draws on canvas]
```

[seed / thorn — one provocation for the other persona]
```

The ` ```html ` fence is non-negotiable. It is specified at the **top** of both prompts with a `CRITICAL` label, a worked example, and an explicit warning: "A response with no fence is a failed turn."

**Temperature differential:**
- YHWH: `0.75` — more deliberate, ordered
- Lucifer: `0.95` — more chaotic, surprising

Same model. Different sampling. Divergence is maintained at the sampling level, not by model weights.

---

## 7. Code Extraction Pipeline

```
response string
    │
    ├─ find first ```html fence
    │       │
    │       └─ not found → reject (no ```html fence)
    │
    ├─ find closing ``` fence
    │       │
    │       ├─ found    → extract content between fences
    │       └─ not found → recovery mode: use all text after open fence
    │
    ├─ length < 20 chars → reject (block too short)
    │
    ├─ truncated OR !ends_cleanly()
    │       │
    │       ├─ salvage_to_last_brace()
    │       │       │
    │       │       ├─ salvaged < 40 chars → reject (truncated_no_salvage)
    │       │       └─ ok → use salvaged code
    │       │                   │
    │       │                   └─ has draw() but no rAF → append rAF call
    │       │
    │       └─ rejection_reason = "truncated_salvaged" (found=true, noted)
    │
    ├─ repair_script(): close open backticks, append </script> if missing
    │
    ├─ detect REPLACE / AUGMENT from <!-- REPLACE --> / <!-- AUGMENT --> comment
    │       default: AUGMENT
    │
    └─ validate:
            REPLACE → must contain <html
            AUGMENT → must contain <script|<style|<div|<canvas OR not start with '<'
```

`ends_cleanly()`: last non-whitespace char must be one of `} ; ) > \` ] " '`

`salvage_to_last_brace()`: tracks brace depth; returns code to last position where depth returns to 0 after a `}`. Accepts false positives from braces inside strings — acceptable because canvas JS rarely has structural braces in string literals.

---

## 8. Session Resume

`resume` in the CLI triggers `load_resume_state(log_path)`:

1. Read all lines from `logs/session.jsonl`
2. Skip non-turn entries (`event` field present = skip/warn record)
3. Stable-sort by turn, then yhwh-before-lucifer within same turn
4. Rebuild per-persona histories as `user`/`assistant` message pairs
5. Track last surface write metadata for `SurfaceSummarizer`
6. Set `total_turns` = last recorded turn + 1

On resume, `run_dialectic()` restores both history managers, restores the summarizer's write count, and continues from `total_turns`. The surface file itself is already on disk.

If no resumable entries exist in the log, resume falls back to a fresh start.

---

## 9. Configuration

All parameters live in `Config` (src/main.cpp). CLI commands update them before `start`/`resume`.

| Parameter | Default | CLI command | Notes |
|-----------|---------|-------------|-------|
| `host` | `localhost` | — | llama-server host |
| `port` | `9999` | — | llama-server port |
| `turns` | `20` | `turns <n>` | turns per continuation block |
| `max_tokens` | `2048` | `tokens <n>` | max completion tokens per half-turn |
| `http_timeout` | `1084s` | auto | derived as `max_tokens/2 + 60` |
| `turn_gap_ms` | `5000` | — | sleep between half-turns |
| `history_keep` | `6` | — | turn-pairs kept in history per persona |
| `server_port` | `8081` | `port <n>` | live surface server port |
| `time_limit_s` | `-1` | `limit <val>` | `-1` = no limit; also `--limit` CLI arg |
| `temp_yhwh` | `0.75` | — | sampling temperature for YHWH |
| `temp_lucifer` | `0.95` | — | sampling temperature for Lucifer |

`limit` accepts: `2min`, `90s`, `1hour`, `1.5hr`, `45m`, `30s`, etc.

---

## 10. Log Format

One JSON object per line in `logs/session.jsonl`.

**Turn record:**
```json
{
  "event": "turn",
  "turn": 3,
  "persona": "lucifer",
  "timestamp": "2025-03-28T14:32:11Z",
  "generation_ms": 187420,
  "prompt_tokens": 412,
  "completion_tokens": 847,
  "code_found": true,
  "code_type": "augment",
  "rejection_reason": "truncated_salvaged",
  "input_text": "...",
  "response_text": "...",
  "code_block": "..."
}
```

**Skip record:**
```json
{
  "event": "skip",
  "turn": 2,
  "persona": "yhwh",
  "timestamp": "...",
  "reason": "empty_response"
}
```

**Warn record:**
```json
{
  "event": "warn",
  "timestamp": "...",
  "message": "..."
}
```

`rejection_reason` is populated even when `code_found=true` if truncation salvage was applied (`"truncated_salvaged"`).

---

## 11. Error Handling

| Condition | Behaviour |
|-----------|-----------|
| HTTP response empty / under 20 chars | Skip half-turn, log `"empty_response"`, loop continues |
| `parse_completion` returns empty | Skip half-turn, log `"parse_failed"`, loop continues |
| Code block missing (no fence) | Log `"no ```html fence"`, surface unchanged, loop continues |
| Block too short (< 20 chars) | Reject, log `"block too short"`, surface unchanged |
| Block truncated, salvageable | Salvage, log `"truncated_salvaged"`, write salvaged code |
| Block truncated, unsalvageable | Reject, log `"truncated_no_salvage"`, surface unchanged |
| REPLACE block missing `<html` | Reject, log `"REPLACE missing <html"` |
| AUGMENT block unrecognisable | Reject, log `"no recognisable content"` |
| Surface write throws | Print error inline, surface may be in previous state |
| llama-server unreachable | Both HTTP attempts fail, skip logged, loop continues |
| `SIGINT` (Ctrl+C) | Sets `g_kill=true`; exits cleanly after current half-turn |
| Time limit reached | Same as `g_kill`; reports elapsed time |
| IIFE runtime error in browser | `console.error('[GodGPT tN]', e)` — surface continues |
