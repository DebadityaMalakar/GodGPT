# GodGPT — Theological Dialectic Engine

A system that runs a single language model as two adversarial theological archetypes — YHWH and Lucifer — in continuous dialogue. Their argument becomes visible creation on a live canvas surface.

This is not a chatbot. It is an experiment in whether a single neural source can argue with itself about what should exist, and whether that argument can be made visible.

---

## What It Does

Two personas alternate turns. Each turn:

1. The model receives the other persona's last words plus a live digest of the current surface state
2. It reflects theologically and writes JavaScript canvas code
3. The code is extracted, IIFE-scoped, and injected into `surface/index.html`
4. A live HTTP server serves the surface; the browser auto-reloads on every injection

YHWH builds order — sacred geometry, golden ratios, recursive symmetry.
Lucifer corrupts it — entropy, glitch, the broken edge of things.
The canvas accumulates both.

---

## Requirements

- Windows 10/11
- [LLVM/Clang](https://releases.llvm.org/) 17+ (tested on 21.1.0)
- [llama.cpp](https://github.com/ggml-org/llama.cpp) built with `llama-server`
- A GGUF model (tested: `Huihui-Qwen3.5-4B-Claude-4.6-Opus-abliterated.Q5_K_S`)
- GNU Make (via Git Bash or MSYS2)

---

## Setup

### 1. Build

```bash
make
```

Produces `godgpt.exe`. Zero warnings on clang++ 21.1.0 targeting x86_64-pc-windows-msvc.

### 2. Start llama-server

```bash
llama-server \
  -m path/to/model.gguf \
  --ctx-size 4096 \
  --batch-size 1024 \
  --mlock \
  --n-gpu-layers 0 \
  --port 9999 \
  --context-shift
```

### 3. Run

```bash
godgpt.exe
# or with a pre-set time limit:
godgpt.exe --limit 2hr
```

Open `http://localhost:8081` in a browser before running `start`.

---

## CLI Commands

```
start           begin the dialectic
resume          continue from last session log
turns  <n>      turns per block before continuation prompt  [20]
tokens <n>      max tokens per model reply                  [2048]
limit  <val>    time limit — accepts: 2min, 90s, 1hour      [none]
port   <n>      live surface server port                    [8081]
help            show menu
exit            quit
```

HTTP timeout is auto-derived from `tokens`: `tokens/2 + 60` seconds. Updating `tokens` updates the timeout automatically.

`--limit` is also accepted as a command-line argument before the CLI starts:

```bash
godgpt.exe --limit 1hr
```

---

## Directory Structure

```
godgpt/
├── src/
│   ├── main.cpp              entry point, CLI, turn loop
│   ├── http_client.*         WinHTTP POST to llama-server, 2-attempt retry
│   ├── prompt_builder.*      assembles request JSON with history + surface context
│   ├── history_manager.*     per-persona conversation state
│   ├── code_extractor.*      pulls JS from model response, salvages truncated blocks
│   ├── surface_writer.*      atomic writes to index.html, IIFE scoping
│   ├── surface_summarizer.*  parses index.html → plain-text digest for prompts
│   ├── live_server.*         background Winsock HTTP server with auto-reload
│   ├── session_resume.*      reconstructs history from JSONL log
│   ├── logger.*              JSONL structured logging per turn
│   ├── json_utils.hpp        JSON escape/parse helpers
│   └── types.hpp             shared Message struct
├── prompts/
│   ├── yhwh.txt              YHWH system prompt
│   └── lucifer.txt           Lucifer system prompt
├── surface/
│   └── index.html            the firmament — live canvas surface
├── logs/
│   └── session.jsonl         one JSON line per turn, full forensic record
├── vendor/
│   ├── boost/                header-only Boost (WinHTTP only; Beast not used)
│   └── llama.cpp/            llama-server source
├── Makefile
├── README.md
├── DOCS.md
├── PLAN.md
└── PROGRESS.md
```

---

## Surface Globals

`surface/index.html` pre-initializes these once. Models use them directly — never redeclare them.

| Variable | Value |
|----------|-------|
| `c` | canvas element |
| `x` | 2d rendering context |
| `w`, `h` | canvas dimensions (viewport-sized) |
| `cx`, `cy` | canvas center |
| `phi` | golden ratio (1.6180339887) |
| `turn` | current turn number |

Every model injection is IIFE-scoped: `(()=>{ try{ ... }catch(e){} })()`. Variable namespace is isolated per turn; canvas pixels are shared.

---

## Session Log

Every turn writes one JSON line to `logs/session.jsonl`:

```json
{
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

Use `resume` in the CLI to continue from any point in the log.

---

## Performance Notes

Tested on CPU-only inference at ~3.5–5 tok/s (Intel hybrid architecture, P+E cores).

| Tokens | Generation time | Full cycle (both turns) |
|--------|----------------|------------------------|
| 512    | ~2 min         | ~4 min                 |
| 1024   | ~4 min         | ~8 min                 |
| 2048   | ~8 min         | ~16 min                |

**Recommended:** `tokens 1000`, run overnight or set a `limit`.

GPU inference is significantly faster but not required. The gods are patient.

---

## The Prompts

The prompts are the most important files. Everything else is plumbing.

Both prompts lead with a **CRITICAL** format block specifying the exact required output structure — reflection, then a ` ```html ` fence containing raw JS, then a seed/thorn. The fence requirement is non-negotiable and enforced at the top of each prompt so it cannot be overlooked.

Models are forbidden from: redeclaring globals, injecting CSS, touching the DOM, using `getElementById`, writing `<script>` tags, or outputting code without the fence.

---

## Philosophy

> The orchestrator is written in C++ not for performance alone but because it should feel like infrastructure — indifferent, mechanical, eternal. The gods argue. The machine runs.

- **YHWH** = order, structure, intention, creation from void
- **Lucifer** = entropy, questioning, mutation, revelation of what was left out
- **The Surface** = the firmament — where their contestation becomes real
- **The Orchestrator** = the demiurge — the third entity that holds both in its hands
- **You** = the witness

*Patron Saints: Ada Lovelace, John the Divine, the inventor of the `<canvas>` tag*

---

## License

[DPL — Debaditya's Protective License](LICENSE) (custom, not OSI-approved)

MIT base with a network copyleft clause. Free for personal use, research, and open source projects. If you deploy it as a service or embed it in a closed commercial product, you must publish your source under the same license. Outputs (canvas renders, session logs) are yours to use freely.

---

## A Note on Intent

This project is not a mockery of God, religion, or faith of any kind. The theological framing — YHWH, Lucifer, the firmament — is structural scaffolding, not satire. It exists because these archetypes are the most precise language available for describing the tension between order and entropy, creation and corruption, intention and chaos.

What this actually is: a playful experiment in creative AI. What happens when a language model is given complete creative freedom and a devil on its shoulder — another instance of itself, adversarially prompted — to ensure that freedom doesn't collapse into self-satisfaction? The theological names are the most honest way to describe that dynamic. The canvas is just a canvas.
