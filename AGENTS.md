# AGENTS.md

## Build

```bash
cmake -B build_linux -DEDAI_ENABLE_LLAMA=OFF
cmake --build build_linux -j4
ctest --test-dir build_linux --output-on-failure
```

`cmake` may be installed at `/home/openhands/.local/bin` (pip). There is no
network dependency at runtime; llama.cpp is optional under `third_party/`.

## Run

```bash
EDAI_LLM_MOCK=1 ./build_linux/edai
```

`EDAI_LLM_MOCK` selects `MockLlmEngine`. The Mock wraps role replies in the JSON
contract when `jsonMode_` is on and the prompt contains `"dialogue"`.

## Architecture

- `src/main.cpp`: REPL wiring, persona load, engine selection, debug context.
- `ResponseGenerator::generateWithContext`: the 10-step pipeline. Keep cache
  lookup before the engine call and memory writeback after the reply.
- `PromptBuilder::buildChatMl`: ChatML prompt. JSON instruction is in
  `jsonOutputInstruction()` and replaces the bracket-action rule when
  `enableJsonOutput` is true.
- `JsonReply`: dependency-free parser/renderer for the pure-JSON reply. It
  tolerates code fences and surrounding prose. `dialogue` is required.
- `Persona::saveState/loadState`: runtime state lives in
  `data/saves/<role>.state`, never in `data/personas/*.txt`.
- `MemoryBank::roleFromPersona`: stable ASCII role from display name or config
  path; Chinese names fall back to a hash.

## Invariants

- JSON mode is the default (`FeatureFlags::enableJsonOutput = true`). The old
  `[动作]/[对话]` text protocol is the compatibility fallback.
- A malformed JSON reply is not an engine failure: fall back to free text and do
  not write to the engine warning stream.
- The reply cache stores the raw model reply, not rendered text, so JSON state
  can be re-applied on a cache hit.
- Cache key includes normalized user input, flags, game context, persona
  willingness bucket and knowledge hits. A state-changing reply changes the
  key on the next turn.
- All test executables must be registered in `EDAI_TEST_TARGETS` in
  `CMakeLists.txt`.

## Tests

`stage26_json_output_test` covers parser, prompt contract, generator JSON path,
fallback, cache re-parse, persona state and role naming. Tests that assert the
old emote prompt must set `enableJsonOutput = false`.
