# GodGPT — Progress Log

---

## Current Status

**Phase:** Post-Session 1 / Active Session 2
**Build:** Compiles clean, zero warnings
**Model:** Huihui-Qwen3.5-4B-Claude-4.6-Opus-abliterated Q5_K_S (CPU, ~3.5–5 tok/s)

---

## What Is Built

### Infrastructure (complete)

| Component | Status | Notes |
|-----------|--------|-------|
| `http_client` | Done | WinHTTP, auto-derived timeout, 2-attempt retry |
| `prompt_builder` | Done | History + surface context injection |
| `history_manager` | Done | Per-persona, keeps last N turn-pairs |
| `code_extractor` | Done | Fence detection, truncation salvage, rAF append |
| `surface_writer` | Done | Atomic write, IIFE scoping, turn counter injection |
| `surface_summarizer` | Done | Static HTML parse → plain-text digest for prompts |
| `live_server` | Done | Winsock HTTP, auto-reload script injection |
| `session_resume` | Done | JSONL parse → history reconstruction |
| `logger` | Done | JSONL per turn, input/response/code/timing |
| `main` / CLI | Done | REPL, start/resume/turns/tokens/limit/port |

### CLI (complete)

```
start    resume    turns    tokens    limit    port    help    exit
```

- `--limit <val>` accepted as command-line arg (pre-configures before CLI)
- HTTP timeout auto-derived from `tokens` setting: `tokens/2 + 60`
- Continuation prompt every N turns (configurable)
- Kill switch (Ctrl+C) cleanly exits after current half-turn

### Surface (complete)

- Globals pre-initialized: `c, x, w, h, cx, cy, phi, turn`
- Canvas viewport-sized with resize handler
- Every model injection IIFE-scoped (no variable collision)
- Orchestrator writes turn counter after every injection
- Atomic file writes (temp + rename)
- Auto-reload served to browser via polling `/version` endpoint

---

## Session History

### Session 1 — First Run

**Config:** `tokens 1024, limit 1hr, turns 50`
**Model:** Huihui-Qwen3.5-4B-Claude-4.6-Opus-abliterated Q5_K_S (CPU, ~3.5–5 tok/s)

**Turn 1 — worked correctly:**
- YHWH: phi spiral, white lines radiating from center, golden ratio geometry
- Lucifer: augmented YHWH's spiral with randomness — same phi structure, black strokes, Math.random opacity
- Theologically correct: Lucifer corrupted the sacred geometry from within using the same ratio

**Turn 2+ — token death spiral:**
- Models wasting ~200 tokens on boilerplate (canvas setup, context, style injection)
- Truncation mid-generation → broken blocks → next turn fed garbage
- Lucifer turn 2: spent entire budget on a planning monologue, zero code

**Root causes identified:**
1. No pre-initialized globals — models redeclared `c`, `x`, `w`, `h` every turn
2. CSS injection via template literals — expensive and truncation-prone
3. `const c` / `const x` redeclaration across script blocks — silent browser error
4. 1024 tokens insufficient once boilerplate consumed 200+
5. No truncation salvage — partial blocks discarded entirely

**Theological observation:** Despite the failure cascade, the adversarial dynamic emerged correctly from the prompts alone on turn 1. The premise is valid.

---

### Session 2 — Active

**Config:** `tokens 1000, limit 1hr, turns 10`

**Status:** Running. Fixes from Session 1 applied.

**Turn 2 observation:**
- YHWH generated valid phi-ring code but did not wrap it in a ` ```html ` fence
- Code extractor correctly rejected: `no ```html fence`
- Root cause: format instruction was buried mid-prompt; model skipped it

**Fix applied:** Prompts restructured — format requirement moved to the top with `CRITICAL` label, worked example, and explicit "failed turn" warning.

---

## Fixes Applied

| Fix | Component | What Changed |
|-----|-----------|-------------|
| Pre-initialized globals | `index.html` | `c,x,w,h,cx,cy,phi,turn` declared once globally |
| CSS injection removed | `index.html` + prompts | Style slots gone; models forbidden from DOM |
| IIFE scoping | `surface_writer` | Every injection wrapped in `(()=>{try{...}catch(e){}})()` |
| Prompt boilerplate ban | `yhwh.txt` + `lucifer.txt` | Globals listed, 400-token code budget, raw JS only |
| Truncation salvage | `code_extractor` | Salvage to last `}`, append rAF if draw() present but not called |
| Turn counter ownership | `surface_writer` | Orchestrator appends counter update; models never touch it |
| HTML/JS content detection | `surface_writer` | Detects `<script>` wrapper vs raw JS, applies correct injection |
| Auto timeout scaling | `main.cpp` | `http_timeout = tokens/2 + 60s` auto-set on tokens command |
| Truncation discard guard | `code_extractor` | Blocks ending mid-token discarded before salvage attempt |
| getElementById ban | prompts | Added explicit "DO NOT use getElementById" rule |
| Fence requirement at top | `yhwh.txt` + `lucifer.txt` | CRITICAL block + example + warning moved to line 1 |

---

## Known Issues

| Issue | Severity | Status |
|-------|----------|--------|
| Brace counting ignores string contents | Low | Accepted — canvas JS rarely has braces in strings |
| Surface summarizer is static-parse only | Low | No JS execution; reports keyword presence not runtime state |
| History per-persona diverges from shared context | Low | Each god sees only its own dialogue, not the other's reasoning |
| No session_state.json crash recovery | Medium | Log-based resume exists; mid-turn crashes lose that half-turn |

---

## Session 2 Success Criteria

- [ ] Turn 1: YHWH draws, surface updates, browser reloads
- [ ] Turn 1: Lucifer augments YHWH's work (not replaces)
- [ ] Turn 2+: No token death spiral — models start drawing on line 1
- [ ] Truncated blocks: salvaged or cleanly discarded, not written broken
- [ ] Turn counter: updates automatically after every injection
- [ ] 10+ turns without manual intervention
- [ ] Fence compliance: both models consistently wrap code in ` ```html ` fences

---

## Planned (Not Yet Built)

| Feature | Priority | Notes |
|---------|----------|-------|
| `session_state.json` crash recovery | Medium | Full snapshot after every half-turn; log-resume exists as fallback |
| History summarization (v1.5) | Low | Compress old turns to theological shorthand instead of dropping |
| Streaming inference | Low | Non-blocking would let console show token-by-token; adds complexity |
| Multi-model support | Low | Different model per persona via config |

---

## Source Size (cloc)

```
cloc src/
      21 text files (10 .cpp, 11 .hpp)

Language        files   blank   comment   code
C++                10     190       136   1212
C/C++ Header       11      43        37    240
SUM                21     233       173   1452
```

```
prompts/       ~90 lines
surface/       35 lines (void template)
logs/          0 (cleared for session 2)
```

---

## Build

```bash
make          # builds godgpt.exe
make clean    # removes binary
```

Zero warnings on clang++ 21.1.0 targeting x86_64-pc-windows-msvc.
