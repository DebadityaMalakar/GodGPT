# GodGPT — Architectural Plan (Implemented)

This document records the architecture as built. It diverges from the original CLAUDE.md spec in several places where implementation constraints forced different choices.

---

## A Note on Intent

This project is not a mockery of God, religion, or faith. The theological framing is structural, not satirical. YHWH and Lucifer are the most precise language available for describing the tension between order and entropy — a language with thousands of years of accumulated meaning behind it.

What this actually is: a playful experiment in creative AI. What happens when a language model is given complete creative freedom and a devil on its shoulder — another instance of itself, adversarially prompted — to ensure that freedom never collapses into self-satisfaction? The names are the most honest way to frame that dynamic. The canvas is just a canvas.

---

## Core Concept

Two instances of the same model, same weights, running as adversarial archetypes. YHWH builds order; Lucifer corrupts it. Their argument accumulates on a live HTML canvas. The orchestrator holds both in its hands and is indifferent to the outcome.

```
llama-server (:9999)   ←──── stateless inference
       │
  WinHTTP POST          ←──── orchestrator drives
       │
  godgpt.exe
  ├─ per-persona history (separate HistoryManager per god)
  ├─ prompt assembly (system prompt + history + surface digest)
  ├─ code extraction (JS from ```html fences)
  ├─ surface injection (IIFE-scoped, atomic write)
  └─ live server (Winsock, auto-reload on write)
       │
  surface/index.html    ←──── the firmament
       │
  browser (:8081)       ←──── the witness
```

---

## Key Architectural Decisions

### WinHTTP, not Boost.Beast

The original spec called for Boost.Beast. The vendor Boost was an incomplete overlay — missing `boost/config/user.hpp` and core headers. WinHTTP provides identical functionality (synchronous POST, hard timeout, retry) with zero external dependencies on Windows.

### Per-persona history, not shared

Each god has its own `HistoryManager`. The conversation is framed from each persona's perspective: they are `"assistant"`, the other god is `"user"`. This preserves coherent dialogue structure and prevents interleaving confusion. Drawback: neither god can see the other's reasoning process, only their final words.

### Blocking inference, not streaming

Streaming adds console complexity for no functional gain. The surface updates once per completed turn, which is the right cadence for accumulated creation.

### Surface as ground truth

`SurfaceSummarizer` re-reads `surface/index.html` from disk after every write and injects a plain-text digest into the next turn's prompt. Without this, by turn 8 each god is arguing about an imagined surface, not the actual one. Static string scan only — no DOM parser, no JS execution.

### IIFE isolation

Every injected `<script>` block is wrapped in `(()=>{ try{...}catch(e){} })()`. Without this, `const c` in turn 2 throws a redeclaration error (all inline scripts share global scope) and the surface silently stops updating. The catch block logs the error and continues — the gods are unaware their code failed, which is theologically appropriate.

### Orchestrator-owned turn counter

Models must not spend tokens updating the turn counter. The orchestrator appends `<script>document.getElementById('turn-counter').textContent='N/PERSONA';</script>` after every injection. Models are explicitly forbidden from calling `getElementById`.

### Token budget constraint

At 3.5–5 tok/s on CPU, 1024 tokens = ~3.5–5 minutes per half-turn. The prompt enforces a 400-token code budget to leave room for reflection and seed/thorn. HTTP timeout is auto-derived as `max_tokens/2 + 60` seconds and updated whenever `tokens` is changed in the CLI.

---

## Turn Loop

```
total_turns = 0 (or resume point)

loop:
    ── YHWH ────────────────────────────────────
    input = (total_turns==0) ? seed : last_lucifer_response
    surface_ctx = summarizer.summarize()
    raw = http.post_with_retry(build_payload(yhwh_history, input, surface_ctx))
    response = parse_completion(raw)   // falls back to reasoning_content
    if response valid:
        extraction = extractor.extract(response)
        if extraction.found:
            surface.augment(code, turn, "YHWH")
            summarizer.record_write(...)
            server.bump_version()       // browser reloads
        yhwh_history.add(input, response)
        logger.log_turn(...)
    else:
        logger.log_skip(...)
    sleep(5s)

    ── LUCIFER ─────────────────────────────────
    input = yhwh_response (or seed if YHWH skipped)
    surface_ctx = summarizer.summarize()  // re-read after YHWH wrote
    [same structure]
    sleep(5s)

    total_turns++

    if total_turns % block_size == 0:
        prompt "Continue? [y/n]"
```

---

## Surface Contract

**Pre-initialized globals (never redeclare):**

| Symbol | Value |
|--------|-------|
| `c` | `document.getElementById('firmament')` |
| `x` | `c.getContext('2d')` |
| `w`, `h` | viewport dimensions, updated on resize |
| `cx`, `cy` | center (set once at load) |
| `phi` | 1.6180339887 |
| `turn` | current turn number |

**Models write raw JS only.** The orchestrator handles:
- IIFE scoping
- Error catching
- Turn counter
- Atomic file write
- Browser reload trigger

---

## Prompt Contract

Both prompts lead with a **CRITICAL** format block. Required structure:

```
[reflection — 2-3 sentences]

```html
[raw JS drawing code]
```

[seed/thorn — provocation for the other god]
```

The ` ```html ` fence is mandatory. It is specified at the top of both prompts, demonstrated with a worked example, and reinforced with an explicit warning. Models that output code without the fence produce a failed turn.

---

## Extraction Pipeline

```
response
  → find first ```html fence
  → extract content (recovery mode if closing fence missing)
  → reject if < 20 chars
  → if truncated or !ends_cleanly():
      salvage_to_last_brace() → last depth=0 closing brace
      if salvageable: append rAF if draw() defined without it
      else: reject
  → repair_script(): close open backticks, append </script> if missing
  → detect REPLACE / AUGMENT (comment at top; default AUGMENT)
  → validate: REPLACE needs <html; AUGMENT needs JS or HTML tags
```

---

## Session Resume

`resume` command reads `logs/session.jsonl`, reconstructs both persona histories as `user`/`assistant` pairs, restores surface write metadata, and continues from the last logged turn. The surface file is already on disk.

---

## What Was Not Built (from original spec)

| Feature | Reason |
|---------|--------|
| `session_state.json` | Log-based resume covers the use case; JSON snapshot is additional redundancy |
| History summarization | Deferred — truncation (drop oldest) works for current session lengths |
| Streaming inference | Complexity not justified for this use case |
| Multi-model support | Single model, dual temperature covers the theological requirement |
| `config.json` file | All config lives in `Config` struct; CLI is sufficient for tuning |
| CMakeLists.txt | Makefile requested; Clang+MSVC target doesn't need CMake |

---

## File List

```
src/main.cpp              entry point, Config, CLI, turn loop
src/http_client.*         WinHTTP synchronous POST
src/prompt_builder.*      message array assembly, surface context injection
src/history_manager.*     per-persona message history
src/code_extractor.*      fence extraction, truncation salvage
src/surface_writer.*      atomic write, IIFE injection, turn counter
src/surface_summarizer.*  static HTML digest generator
src/live_server.*         Winsock background HTTP server
src/session_resume.*      JSONL → ResumeState reconstruction
src/logger.*              JSONL append-only structured logging
src/json_utils.hpp        json_escape, json_get_string, parse_completion
src/types.hpp             Message struct
prompts/yhwh.txt          YHWH system prompt (load-bearing)
prompts/lucifer.txt       Lucifer system prompt (load-bearing)
surface/index.html        the firmament
logs/session.jsonl        forensic record, resume source
Makefile                  clang++ -std=c++17, links winhttp + ws2_32
```
