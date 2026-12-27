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
  `enableJsonOutput` is true. System blocks are declared as typed
  `edai::ContextBlock`s and rendered by `ContextAssembler`; the assembler owns
  the ChatML envelope, JSON reminder and first-turn few-shot.
- `JsonReply`: dependency-free parser/renderer for the pure-JSON reply. It
  tolerates code fences and surrounding prose. `dialogue` is required.
  `toJson()` emits the canonical wire order `action, dialogue, emotion, state`;
  `state` uses `gameTime/npcLocation/npcState/playerState/weather/lastEvent`
  and is omitted when empty. The full training/runtime contract is in
  `docs/json-contract.md`; the authoritative schema is
  `schemas/planetes.npc.v1.schema.json`, and the two older schema files are
  compatibility `$ref` views. `tools/validate_sft.py` checks exported JSONL
  without third-party dependencies.
- `Persona::saveState/loadState`: runtime state lives in
  `data/saves/<role>.state`, never in `data/personas/*.txt`.
- `MemoryBank::roleFromPersona`: stable ASCII role from display name or config
  path; Chinese names fall back to a hash.
- `ScenarioEval`: line-based `.scn` loader and multi-turn runner. `persona` is
  resolved relative to the scenario file; `mock_reply` is only used by
  `MockLlmEngine`. `tools=true` runs the intent classifier first; Mock mode
  consumes `intent_reply` (or `NONE`) before the `mock_reply` queue. The runner
  also applies `Persona::applyUserInput`, writes the user turn to `MemoryBank`,
  and calls `applyTalkTurn` so affection and willingness behave like `main.cpp`.
  `scenario_eval` is the CLI (`--scenario` or `--scenario-dir`). It can also
  write `--json-report <file>` (prompt/context trace/raw/visible/tool state/
  affection per turn) and `--sft-jsonl <file>` (last `mock_reply` as `kind=dialogue`
  completion; `tools=true` turns also emit `kind=intent` rows from
  `IntentClassifier::buildPrompt`, including `NONE` negatives). Every SFT row
  carries `"schema":"planetes.npc.v1"`. Multi-turn prompts include prior
  user/assistant history; assistant history is canonical JSON, summaries use
  plain dialogue. `expect_json=false` turns are skipped. `scenario_eval_test`
  runs every checked-in scenario in Mock mode.

## Training

- `training/train_qlora.py` consumes the JSONL from `scenario_eval --sft-jsonl`.
  Start with `--kind dialogue`; `kind=intent` rows are for tool routing.
- It masks prompt tokens with `-100`, appends `<|im_end|>` to completions, and
  splits validation by scenario to reduce leakage.
- `training/merge_lora.py` merges the adapter for `convert_hf_to_gguf.py`.
- The default sandbox has no GPU (4 CPU cores, 15 GB RAM). Do not attempt real
  training here; use a GPU host or run the scripts there.

## Invariants

- JSON mode is the default (`FeatureFlags::enableJsonOutput = true`). The old
  `[动作]/[对话]` text protocol is the compatibility fallback.
- A malformed JSON reply is not an engine failure: fall back to free text and do
  not write to the engine warning stream.
- `InputValidator::validate` counts UTF-8 characters (CJK counts as one), strips
  ASCII controls, and neutralizes `<|im_start|>`/`<|im_end|>`/`<|endoftext|>`
  before returning `sanitizedInput`, so player text cannot close the ChatML
  system block. `PromptBuilder`, `IntentClassifier`, `DialogueMemory` and the
  memory-file sanitizers call the same public helper so a caller that bypasses
  `validate()` still cannot inject special tokens.
- Ordinary NPCs must not state setting secrets as fact. `神明已死`, the orbital
  satellite, and the civilization cycle stay as rumors or unknown; `大衰减` can
  appear as a folk-historical phrase. Use `knowledgeScope` to keep NPCs local.
- `MockLlmEngine::extractUserLine` reads the last user turn, not the few-shot
  `你好` example, so knowledge-boundary checks inspect the current input.
- `GenerateResult::rawModelText` keeps the unparsed model output (or cached raw
  value). Eval reports use it to distinguish model failures from renderer or
  assertion failures.
- The reply cache stores the raw model reply, not rendered text, so JSON state
  can be re-applied on a cache hit.
- `applyJsonReply` and `postProcess` write merged state back into the mutable
  `PromptBuilder`, so the next prompt sees `state` changes even when the caller
  does not call `setGameContext` again.
- Cache key includes normalized user input, flags, game context, persona
  willingness bucket, knowledge hits, memory revision and recent dialogue. A
  memory write or a state-changing reply changes the key on the next turn.
- `MemoryBank::appendEvent` stores structured events: `eventType`, `location`,
  `gameTime` and `importance` alongside the text. `Hit` exposes the same
  metadata. Layer files are v2; the loader still accepts the old
  `weight|turn|appearance|speaker|text` format. Event text is flattened to one
  line before writing, so model dialogue containing `\n` cannot corrupt the
  line-based store. `sanitizeSpeakerId` keeps non-ASCII IDs (for example `村长`)
  while `sanitizeRole` remains the ASCII-only filename role.
- `main.cpp` takes a non-blocking `edai::FileLock` on
  `data/saves/<role>.lock` before loading runtime state, so a second `edai`
  process for the same role exits instead of racing writes. Library callers
  that bypass the CLI must provide their own single-writer guarantee.
- `MemoryFacts::lastWriteFailed()` / `RelationshipBook::lastWriteFailed()` record
  whether the latest `flush()` failed. `MemoryBank::persistenceHealthy()`
  combines those flags with its own state; `ResponseGenerator::emitMemoryWriteback`
  turns a failure into `GenerateResult::persistenceDegraded` +
  `persistenceError`, which `main` prints. Do not silently ignore these flags
  when adding new write paths.
- `MemoryFacts` is the structured fact layer (`memory_facts_<role>.txt`), separate from
  hot/warm/cold events. Facts are keyed by `subject|predicate|object`, carry
  `source` (`witnessed`/`heard`/`rumor`/`inferred`), `status`
  (`active`/`done`/`declined`/`superseded`) and `confidence`. `MemoryBank`
  forwards `load`/`flush`/`switchRole`/`clear` to it. Single-valued predicates
  (`identity`/`debt`/`impression`) supersede older active objects instead of
  leaving contradictory active facts; rumors never supersede witnessed facts.
- `RelationshipBook` is the per-target trust/debt/grudge ledger
  (`relationship_<role>.txt`). `ResponseGenerator` calls
  `MemoryBank::observeTurn` with `PromptBuilder::dialoguePartner().id` before
  prompt assembly, so the current reply already sees the relationship change;
  empty ids fall back to `player`. `emitMemoryWriteback` also calls
  `MemoryBank::observeReply` for the assistant side (for example a refusal adds
  grudge), except on cache hits. `recordTurnFacts` handles facts and the
  periodic `impression` fact, not a second relationship update.
- `MemoryBank::recordScheduleEvent` writes `eventType=schedule` events with
  location/game time. `recordOverheard` writes an `eventType=overheard` event
  plus a `subject=<speaker>`, `predicate=knowledge`, `source=rumor` fact whose
  text starts with `你听<speaker>说`.
- Facts persist rumor provenance (`origin`, `heardFrom`, `hops`) as optional
  trailing fields; 11-field files still load. `hearGossip` decays confidence,
  rejects returns to `origin`, stops at `maxHops`, and skips duplicate keys.
- `addSchedule`/`advanceSchedule` persist `schedule_<role>.txt`; due entries
  fire once, and absent-player events get a “玩家不在场” note.
- `recordRelationshipEvent(target, action, detail)` is the explicit game-logic
  path for help/betray/apologize/owe/repay. It updates the ledger, writes an
  `eventType=relation` event, and stores a `predicate=relation_event` fact whose
  object includes target/action/turn.
- `ResponseGenerator::emitMemoryWriteback` calls `appendEvent` and then
  `MemoryBank::recordTurnFacts`, so rule extraction runs on every successful
  reply. `AddItem` and `StartQuest` also write facts directly.
- `MemoryFacts::formatForPrompt` injects up to 4 relevant facts, then fills from
  recent/important active facts so unrelated questions do not hide debts or
  stored items. Rumor/low-confidence facts go into `【不确定】`.
- `Persona::life_memory` is a repeatable persona field for fixed backstory. It
  is injected by `PromptBuilder::formatLifeMemories`, not by `MemoryBank`.
- `MemoryBank::search` ranks hot/warm/cold together instead of returning the
  first non-empty layer. Retrieval uses IDF weighting so common tokens do not
  drown out rare phrases. Importance extends retention and contributes to the
  final score. Cold memory may enter the prompt as a low-confidence impression
  when neither hot nor warm has a strong match.
- `TextSimilarity` provides a deterministic, model-free embedding (hashed CJK
  unigram/bigram features plus a small concept alias table). `KnowledgeBase`
  and `MemoryBank` union keyword candidates with vector candidates, then rank
  by `0.65 * normalized_keyword + 0.35 * cosine`. `Hit.score` stays the raw
  lexical score; `Hit.keywordScore`, `semanticScore`, `hybridScore` and
  `matchReason` make the decision auditable. `MemoryBank::search` adds layer,
  emotional and importance boosts to `hybridScore` after per-layer ranking.
  `stage42_roadmap_p2_test` covers exact, semantic-only and mixed hits.
- `MemoryBank::ForgettingPolicy` controls cold capacity, the low-importance
  threshold and retention weights. Low-importance details skip warm and fade
  directly to cold; cold overflow evicts the lowest retention score instead of
  blindly dropping the oldest record. `forgottenCount()`, `coldImportance()` and
  `coldRetentionScore()` expose the policy for tests and debugging.
- `ResponseGenerator::setMemoryBank` also wires the same bank into
  `PromptBuilder`. A generator-only bank is not enough: retrieval and writeback
  would work while the prompt stays empty.
- `PromptBuilder` passes its `budget.memory` slice to `MemoryBank`; the
  injection has a small floor so a cold hint still fits on short contexts.
  Tool results are always injected, even on short chitchat turns, because they
  are facts the NPC must know immediately.
- `PromptBuilder::lastContextTrace()` is a read-only side channel. It records
  every prompt section with source, priority, raw/final tokens, and a
  `ContextTrimReason` (`empty`/`disabled`/`chitchat`/`module_budget`/
  `global_budget`). Trace code must never reorder, trim, or render prompt text;
  `stage37_p0_contract_test` checks the trace and `stage38_golden_prompt_test`
  keeps normal-budget bytes unchanged and pins the over-budget `hard_cap`
  shape. `ResponseGenerator::lastContextTrace()` forwards its internal
  builder's trace; `DebugCommands` `/context [json]` and
  `scenario_eval --json-report` expose it via `contextTraceToJson()`.
- On the `hardCap` path, global fallback trims sections by
  `ContextPriority` rank: Low -> Normal -> High -> Hard. List-like sections drop
  whole lines, tiny single-line fragments are dropped instead of leaving a
  two-character header, and `UserInput` is never dropped.
  `stage41_priority_budget_test` covers the ordering and budget bound.
  `stage42_roadmap_p2_test` covers hybrid retrieval and importance-aware
  forgetting.
- `ContextAssembler` is the single ChatML renderer. `renderSystemBlocks()`
  preserves the old rule that empty conditional blocks are skipped, while
  persona/partner newlines are emitted even when empty. `assemble()` adds the
  JSON reminder before `<|im_end|>` and the first-turn few-shot only when JSON
  mode is on and history is empty. `stage40_context_assembler_test` covers the
  envelope; golden prompts cover `PromptBuilder` end to end.
- Prompt order is prefix-stability-sensitive: safety header, static persona,
  JSON/emote contracts and dialogue partner come first; `Persona::formatStatePrompt()`
  (affection/mood/willingness) and `lifeMemories` come after them. Do not move
  volatile state back into the static prefix; it breaks KV reuse on CPU.
  `stage43_prefix_layout_test` pins the order and a minimum common prefix.
- `IntentClassifier` and `QueryRewriter` call `ILlmEngine::generateAuxiliary()`.
  `LlamaCppEngine` serves those short prompts from a separate 1024-token
  `auxCtx_`/`auxCachedPromptTokens_`, so classification does not evict the main
  prompt cache. If the auxiliary context cannot be allocated, the call falls
  back to the main context.
- `include/SchemaVersions.h` is the schema anchor: persona v1, persona state v1,
  memory event layers v2, facts v1, relationship ledger v1, schedule v1,
  context trace v1. New writes start with `#schema=<name>.v<n>`. Loaders still
  accept headerless legacy files; a future version or wrong name is rejected.
  `stage39_schema_migration_test` covers legacy load, header write, reload and
  rejection. Bump a version and keep the old loader before changing a layout.
- On small contexts the input/generation slice is split instead of letting
  `nPredict` consume nearly all of it.
- Multi-turn history is trimmed by dropping whole ChatML messages, never by
  character truncation, so canonical assistant JSON stays parseable.
- `DialogueMemory` summaries keep both sides of an evicted exchange: what the
  player asked and what the NPC answered.
- All test executables must be registered in `EDAI_TEST_TARGETS` in
  `CMakeLists.txt`.

## Tests

`stage26_json_output_test` covers parser, prompt contract, generator JSON path,
state propagation into the next prompt, fallback, cache re-parse, persona state
and role naming. Tests that assert the old emote prompt must set
`enableJsonOutput = false`.

`stage27_memory_context_test` covers cross-layer retrieval, IDF ranking, cold
fallback, two-sided summaries, short follow-ups, and cache invalidation on
memory writes.

`stage28_memory_event_eval_test` covers structured event metadata, v2
roundtrip, legacy layer parsing, importance retention, and a small multi-turn
eval (JSON validity, memory recall, persona presence, malformed JSON fallback).

`stage29_memory_facts_test` covers rule extraction (identity, debt, promise,
item, stored item, rumor, negation), fact persistence/status, prompt formatting,
and `MemoryBank::recordTurnFacts`.

`stage30_relationship_test` covers trust/debt/grudge deltas, relationship
persistence and prompt formatting, pre-prompt observation, fact supersession,
rumor separation, and periodic `impression` facts.

`stage31_phase3_memory_test` covers NPC-to-NPC relationship targets including
assistant-side refusals, schedule event metadata, one-hop overheard gossip,
attribution/source preservation, and persistence across `flush`/`load`.

`stage32_schedule_gossip_test` covers due/one-shot schedule dispatch, absent
player notes, multi-hop rumor decay, origin/return protection, max-hop limits,
and provenance persistence.

`stage33_relation_event_test` covers explicit relationship actions, ledger
deltas, relation event/fact writeback, and persistence.

`stage37_p0_contract_test` covers the P0 schema constants and the context trace:
section presence, source/priority, empty/disabled reasons, input truncation,
reference trimming, and token totals matching the assembled prompt.

`stage38_golden_prompt_test` compares six checked-in golden prompts (full,
chitchat, emote, no-history JSON, empty persona, hard cap). Regenerate with
`./stage38_golden_prompt_test --update` only for an intentional prompt change.

`stage39_schema_migration_test` covers persona/state, memory bank, layer,
facts, relationship and schedule legacy files: load, header write, reload and
future-version rejection.

`stage40_context_assembler_test` covers typed block rendering, the ChatML
envelope, JSON reminder/few-shot rules, trace text/JSON, and `/context`.

`stage41_priority_budget_test` covers priority ranking, global fallback order,
dropping low-priority sections before hard user input, and the budget bound.
`stage42_roadmap_p2_test` covers deterministic embeddings, cross-language
aliases, exact/semantic/hybrid retrieval and importance-aware forgetting.
`stage43_prefix_layout_test` covers the stable-prefix prompt order, the
PersonaState section, and a minimum common prefix across two states.

`scenario_eval_test` runs `testdata/scenarios/*.scn` through the `scenario_eval`
CLI in Mock mode and checks the JSON report contains `contextTrace` sections. It covers persona boundaries, memory recall, malformed JSON,
quest chains, item grants, memory-tool search, affection changes, fact
assertions (`expect_fact`/`expect_no_fact`/`expect_fact_status`),
relationship assertions (`expect_trust`/`expect_relation_debt`/`expect_grudge`)
and `life_memory` injection. Add a scenario when a new multi-turn behavior matters;
keep deterministic `mock_reply` values in the file so CI does not need a model.
