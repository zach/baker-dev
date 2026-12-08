# Baker under the data-oriented lens: project notes and known gaps

SKILL.md is general. This file is what it means for Baker: Baker's equivalents of the
skill's rules, the questions to ask of each of its subsystems, and the status of every gap
found against the lens. Read it before reviewing a change to Baker.

## Baker's equivalents of the skill's rules

- **The posture.** Baker is built for a project whose technical director is Mike Acton,
  and it sits at the heart of a game engine, so the full lens applies. Its answer is in its
  build: zero external runtime dependencies (spec §6), every costly feature off or
  removable by a switch.
- **Public headers** reach only D55's allowed standard headers: the language-support
  headers plus `string_view`, `span` and `optional`. `tools/check_headers.py` enforces the
  list.
- **Allocation tests:** `tests/support/alloc_counter`. `baker_alloc_tests` fails if a
  Context or Config reaches `operator new`.
- **Switches:**
  - `BAKER_SHIPPING` (`if constexpr (kShipping)`);
  - `BAKER_USE_EASTL` (D55);
  - `BAKER_ATOMIC_REFCOUNT`;
  - per-Context allocators and an arena per load (D56, D61, D64).
- **No exceptions** (D54, D59), and no RTTI needed (D49's `TypeRecord`).
- **Evidence:** `bench/` rows with before/after numbers from the same machine (D47, D51,
  D52), `tools/bench_compare.py` and `tools/count_instructions.py`. Spec §7 states the
  targets.
- **Decisions:** deviations go into `dev/decisions.md` as a D-entry (spec §11).
- **Templates:** the binding layer is templates, deliberately. Spec §5 deduces signatures
  so that binding needs no macro tables.

## Baker's subsystems

| Area | The question a data-oriented TD asks |
|---|---|
| Parser, preprocessor | Is this a load-time transform whose output (the tree) is shaped for the runtime's reads, and could the bake do it instead? |
| `Node` / `Array` | 16-byte nodes, contiguous children, one arena and one count per load (D64), a tag run beside the nodes (D77). Does a change keep arrays in their load's arena, and keep the tag run current? |
| Lookup (`find*`) | Is the linear scan right for the real child counts (mostly < 20)? Sorted mode exists for the rest; is it used where the data is big? |
| Symbols | One process-wide table, lock-free to read (D197), with immortal entries and FNV-1a 64 as a format promise. Does a change intern on a hot path, or let content grow the table without a bound? |
| Tweaks | Is the read one load (it is: §7 codegen test)? Is it read once per frame, not inside a per-entity loop? Are tweaks updated in a batch on reload rather than chased one by one? Does reload run at a point the host chooses (a frame boundary), never in the middle of evaluation? |
| Evaluator | Lazy evaluation means no temporary argument lists, which is good. Per-call cost is recorded (about 31 ns, D78). Count the loads on the dispatch path. Heads resolve per call through `Symbol::index()` (D44), which keeps `{func}`, `{override}`, `{class}`, layer removal (D146) and reload safe. |
| Objects and handles | Salted handles beat pointers (D4, D19). The slot table is a flat array. Do per-object loose parameters (vectors) belong on a hot path? |
| Typed messages | "Where there is one there are many": `handle_all` broadcasts over a span, one lookup per run of a type, with no `Node` built (D66). Does a new message path keep that? |
| Call statistics | Counters next to the function record (one cache line), with no clock read unless asked, and compiled out in shipping. |
| Tasks | Frames come from a per-Scheduler pool with a frame budget, and removals wait for the sync point (D58, D67, D68). Does a change keep a task's frame in the pool and structural changes at the sync point? |
| Binary cache | Load in place: one read, fixups, ≤ 2 allocations, with the expensive work done at bake time. Never trusted from outside (D142's `text_only`). |
| Tooling (`check`, reference, write-back) | Tool path: ordinary C++ is fine. Judge it on iteration time and clarity. |

The 2026-10-30 research and experiments that produced `recipes.md` also found 19 Baker
findings. They were handed to the Baker development session to record and implement under
its own D-entries.

## Gap status

**Status, 2026-12-08: six hosts' requirements are built (D326–D337); items 62–72 below
their table are what they leave open.**

**Status, 2026-11-10: the 2026-11 review's 32 findings are closed or decided (D306–D325);
items 51–61 below its table are what remains open from it.**

**Status, 2026-10-15: gaps 1–32 are closed; 33–43, from the content-update research
(`dev/background/content-updates.md`), are decided (D138) and built in its order: D139 closed 33, D140 40, D141 41, D142 36 and 43, D143 35, D144 37, D145 38, D146 39, D147 42, D148 34. Every gap is closed.** D132 closed the
write-back batch (22–25), D133 gap 29, D134 gap 32, D135 gap 27, D136 gap 28, D137 gap 30. D127 closed gap 31 (the owner's choice in `dev/allocation-review.md`), and
D128–D131 the review's other findings: edit-mode source maps, sessions, script callables
and handlers on their owner's allocator, and the first arena block and text copies. D124 closed the hot-path batch (13–18), D125 gap 26, D126 the load-path batch
(19–21). A fresh review of the core (2026-10-14) fixed what it found that was a bug or a
measured cost (D116–D122) and recorded the rest here, for later. D117's deferral costs one
predictable branch per host `eval`, none per call. Before that, **2026-10-13, after D100:
no open gaps.** First audited 2026-10-11 at M6 step 1 (`23f4142`); the audit's reasoning
for each closed gap is in its D-entries. Sizes are GCC 13 on x86-64. Each gap names its
path class (SKILL.md, review step 1). When one is fixed, or accepted as a deviation, record
it in `dev/decisions.md` and update this file.

| Gap | Decision | When |
|---|---|---|
| 1, allocator hook | per-Context allocators (D62), an arena per load (D64, D65) | **done** |
| 2b, tag lookup | the tag run beside each array's nodes (D76, D77) | **done** |
| 2, 3, hot/cold layout, dispatch loads | functions: hot fields first in the record (D78); methods measured and accepted (D100) | **done** |
| 4, one item at a time | `handle_all` broadcast, one lookup per run of a type (D53, D66) | **done** |
| 5, per-array refcounts | one count per load (D64, D65) | **done** |
| 6, objects' vtable and parameters | parameters: the Context's allocator (D98); the vtable measured and accepted (D100) | **done** |
| 7, coroutine frames | per-Scheduler pool with a frame budget (D58, D68) | **done** |
| 8, exceptions | throwing forms removed entirely (D54) | **done** (D59) |
| 9, `Error` size | `Error` becomes a handle (D55) | **done** (D60) |
| 10, tooling in the core | accepted as a standing rule; link flags documented (D100) | **done** |
| 11, the STL in public headers | header-only vocabulary types only (D60); `BAKER_USE_EASTL` inside (D62) | **done** |
| 12, the reload history under polling | loop statistics keep their own samples (D90 Q1, D92) | **done** |

## Open gaps (the 2026-10-14 review)

Found by the review's four readers and not yet acted on. **Evidence**: *reproduced* means a
driver or test showed it; *read* means the code says so, but nothing measured it. Measure
before fixing (SKILL.md, step 5), and do not fix one without a cost that justifies its code.

| Gap | Path | Finding | Evidence, or status |
|---|---|---|---|
| 13, a C++-to-script call allocates | hot | `Context::call(object, method, args)` builds a `Vec` and then `Array::make_from`: two allocations per call, also for every `ObjectBase::handle` that falls through to a script handler. One `Array::make(n + 2)` would do. | **closed**, D124: a cached command per size, 0 allocations; D319: every count to a message's 8 fields, filled in place |
| 14, messages skip the handler bit | hot | `send()` walks the type and its bases for a script class on every method call once any `{class}` exists; the one-load `handled_names` test is only in `detail::scripted`. Moving it into `handler_for` saves the walk. Add a `bench_call` row with an unrelated class loaded. | **closed**, D124: the bit before the walk |
| 15, `Args::array` copies | hot | A `const Array&` parameter copies the node and pushes it on `kept` (two refcount atomics) even when the argument is a literal array the command already holds. | **closed**, D124: literal arrays returned as held |
| 16, debug-build argument indexing | hot (debug) | `ArgIndex::of(I)` is not forced to compile time, so MSVC's debug build, a stated target (D62), runs a loop per argument per call. | **closed**, D124: compile-time indexes |
| 17, `Slot` padding | hot | `Context::Impl::Slot` is 40 bytes; reordered it is 32, two to a cache line. | **closed**, D124: 32 bytes, asserted |
| 18, layer records ignore the Config's allocator | load | D61 says a Config's tables take its allocator; `LayerState`'s strings and `deps`, `read()`'s deps, `copy_scratch`, `reread`'s `fresh` and `promote`'s `virt` use the default one. `baker_alloc_tests` passes because nothing reaches `operator new`. | **closed**, D124: the Config's own records; the rest is D61's (gap 31) |
| 19, the lexer scans strings a byte at a time | load | `lex_string` runs an escape-aware loop where the closing quote is always the first `"`; the newline count is a second loop, written twice; a `;` comment is skipped a byte at a time. `memchr`-style scans and `std::count` would do. | **closed**, D126: find and count, 26% on text with long strings |
| 20, the shape checker searches and allocates | load | `walk()` finds a tag's shape by a linear scan of every shape, for each tagged array; `instance()` allocates a `seen` vector per governed array and searches it per field. | **closed**, D126: by index, stacks; 3.8× and 12 allocations |
| 21, freshness re-serializes macros | load (development) | `cache.cpp`'s `fresh()` prints every session define's body to text to hash it, on every check of every layer. | **closed**, D126: hashed from nodes, 2.9× |
| 22, write-back merges twice | tool | `write_into` merges the whole stack to see whether a layer above hides the value, then `commit` merges again; a `supplier` check answers the first. `source_in` is also computed twice. | **closed**, D132: a `supplier` check, no second merge; `source_in` once. `write_back` −10% instructions, −15% time |
| 23, session copies | tool | `promote` copies the session below for every leaf, and `refresh_read` copies a whole `LoadSession` on every commit even when the top layer's session has not changed. | **closed**: `refresh_read` by D129; `promote`'s copy by D132, one per promote, not per leaf |
| 24, a write's time is in no stage | tool | `write_into` and `promote` start the parse clock after the writer runs, so the write's time falls in no stage, against `finish()`'s promise that the stages tile the change. The "reread, time, mark ParseError" block is written three times; one helper would fix both. | **closed**, D132: a `write_ns` stage (the owner's choice); one `reread_stages` helper for the three sites |
| 25, quadratic leftovers | tool | `collect_leaves` searches a vector of seen tags per child; `restore` re-marks journal entries O(J·S). | **closed**, D132: `collect_leaves` uses the tag run, or a set past 32 children; `restore` looks up each scratch entry's edit |
| 26, the `''` tag | correctness | `Array::tag()` treats the empty symbol as no tag (D115), but lookup's `tag_of` and merge's `tag_of` treat `('' 1)` as tagged. Decide one meaning, then keep one function. | **closed**, D125: '' is no tag, everywhere |
| 27, latent desyncs | correctness | `merge_into`'s Overwrite branch rebuilds `dst` but not its spans (no caller combines them yet); an included file's nodes count twice toward `max_nodes`; `SourceMap::record_text` keeps the old text when a map is reused. | **closed**, D135: all three fixed, each with a test |
| 28, duplicated code | code | `Path::parse` and `Path::matches` tokenize alike; `LoadSession`'s four special members copy the same five fields; origin and pack registration is written in both the Parser and `SessionAccess`; `format_double` and its fallback normalize the decimal point twice; the arity message is built five times in baker::script; `cache.cpp`'s `nodes_at` re-derives `Array::run_bytes`. | **closed**, D136: each written once (`next_segment`, `copy_options`, `add_pack`/`add_origin`, `print_g`, `arity_message`, `Array::nodes_offset`) |
| 29, methods' status | tool | A method's `Status` and replacement are stored, but the reference prints only functions' status, and checks use only `Stub`. Print it, or drop the replacement. | **closed**, D133: printed, through one `status_text` for functions and methods |
| 30, build time | build | doctest's implementation is compiled twice (`doctest_main.cpp`, `tests/alloc/main.cpp`, about 6.5 s each at `-O3`), `alloc_counter.cpp` seven times, and `bench_call.cpp` takes 35 s (128 bound types). An OBJECT library for each, and a runtime method count in the bench, would cut them. | **closed**, D137: doctest and the counter compiled once; `bench_call`'s types in four parallel units (longest step 25 s → 7 s) |
| 31, a Config's merged trees | load | Each merge builds the Config's tree as solo arrays from the default allocator (D61, D64): about 50 blocks in `baker_alloc_tests`' Config scenario, of 215 default allocations. A Config arena for its merged root would put them on the Config's own heap and free them in one go. That changes D64's ownership, so it needs the owner's decision. | **closed**, D127: merge shares identical arrays and reuses its scratch; 9,067 allocations a merge to 8, trees stay solo |
| 32, promote and duplicate tags | correctness | A layer with two children of one tag reads, through the Config, as the later one (merge folds the duplicate in), but `promote` writes the first (`collect_leaves` keeps each tag's first child, as `find()` would). Promoting `(k 1) (k 9)` writes 1 where the Config read 9. Found writing D132's test; which meaning promote should take is the owner's call. | **closed**, D134: promote writes the stack's values, a repeated tag folded as merge folds it |
| 33, stale DLC caches in shipping | content | A shipping build trusts a cache without checking the macros it was baked with, so after a title update changes a base macro, a DLC's cache keeps the old values (measured: base 12, DLC 10, no warning). The cache records them (`before`); checking needs no I/O. `dev/background/content-updates.md` | **closed**, D139: shipping checks the recorded macros, levels and required files (no I/O) and falls back to the text, or refuses |
| 34, `.datb` and delta patching | content | A cache is a memory image of offsets: any structural edit rewrites what follows, so a one-section append changed all ten 1 MB chunks (129 KB xdelta, text 260 B). It is 5.8× the text, 15× compressed. Text updates with on-device baking, an immutable base cache, or a delta-friendly layout are the options. | **closed**, D148: source order, nothing absolute; an inserted section is a 352-byte xdelta patch (135 KB before), loads 4–15% slower |
| 35, no removal in layers | content | A layer cannot delete a key, a tagged child, or a list element: a patch cannot remove a debug flag or an exploit entry. RimWorld and Module Manager both have delete operations. | **closed**, D143: `(key #remove)` in a layer; markers never reach the merged tree; +1.1% parse instructions |
| 36, value lists across packages | content | Two layers that each add to one value list leave only the last; keyed children compose. A convention to document, or an append marker. | **closed**, D142: keyed tables are the documented convention (cookbook, content packages); D251 added `(key #append v...)` and `(key #drop v...)` for lists no key names, with `(@was ...)` pins; +0.39% parse, +1.26% check instructions (GCC) |
| 37, layer order is push order | content | No insert at a position: a title update fixing DLC data loses when the DLC is pushed after it. | **closed**, D144: `LayerOptions::below`/`above`; layers above a placed file layer are re-read |
| 38, packages loosen shapes | content | A layer that redeclares a shape with a wider range silences the base's check; the one-way rule (D80) suggests softer packs may extend, not loosen. | **closed**, D145: softer packs may narrow a harder pack's field, not loosen it; `shape::validator()` reads each layer of its stack (D166) |
| 39, script outlives its layer | content | Functions and handlers a layer's `#autorun` defined stay defined after the layer is removed. | **closed**, D146: `Context::run_autorun` restores what the last run defined before running the stack's commands |
| 40, cache names hash the raw path | content | `./dlc/x.dta` and `dlc/x.dta` name different caches, and a DLC installed elsewhere than it was baked misses its cache; with no text the layer fails. | **closed**, D140: names hash the normalized path; shipping warns why it read the text |
| 41, pack `requires` unchecked | content | Recorded, never checked: a DLC requiring an absent pack loads silently. | **closed**, D141: a located warning once the pack's file is read, and after a cache replay |
| 42, no content version | content | Nothing lets a package say which base version it needs; a cache format change refuses every shipped DLC cache. | **closed**, D147: `(version "1.2")` and `(requires (name "1.2"))`, compared part by part; cache format 5 |
| 43, untrusted caches | content | A cache from an untrusted source can point a node anywhere (D71): a PC mod loader must accept text only. Stated limit; worth a guard or a documented rule. | **closed**, D142: `LoadSession::text_only` refuses caches; the cookbook states the rule |

## The 2026-11 review (D306–D325)

A second full review, of Baker in six parts (`dev/td-review-2026-11.md`), found 31 costs and,
while they were fixed, a 32nd. Each is closed in a D-entry, or decided otherwise by the
owner; the D-entries hold the measurements.

| Finding | D-entry | Status |
|---|---|---|
| 1, a macro bomb expands before it is refused | D306 | **closed**: `ParseLimits::max_macro_nodes` |
| 2, Live's validators on every merge, in shipping too | D307 | **closed**: `checks_only` in shipping; the ID walk 2.2× |
| 3, `format` quadratic in `align` | D308 | **closed**: n log n |
| 4, the stack image loads slower than text | D309, D325 | **closed**: the cache's checksum, one read buffer, no second checksum per section |
| 5, 4 KB task frames | D310 | **closed**: size classes |
| 6, a table rebuilt by any change | D311 | **closed** for an edit elsewhere; a record's own edit stays open (51) |
| 7, crafted symbol collisions | D312 | **closed**: seeded homes |
| 8, a read above a pending edit merges | D313 | **closed**: one kept merge |
| 9, reload on the game thread | D314 | **closed**: `ReloadJob`, the stamp hook, `LiveOptions::run_async` |
| 10, an undeclared field per record per push | D315 | **closed**: one warning per shape and field |
| 11, the shape check of a push walks the tree | D316 | **closed**: scoped to the overlay |
| 12, 15, 17, 32, shape check costs | D318 | **closed**: rule paths, keyed shapes by depth, wide records, `key_of` lookups |
| 13, 16, scratch and tweak rebinding | D317 | **closed**: one-pass scratch, a tweak index |
| 14, cold sorted lookup | D320 | **closed** from 16 children up; 8 stays open (54) |
| 18, the console's budget and buffers | D322 | **closed**: 0.5 ms a poll, a 1 MB cap |
| 19, 20, tool code in shipping | D322 | **closed**: 164 KB out of a shipping Live, 12 KB out of the validator |
| 21, the image's table section | D324 | **closed**: IDs only for `(@view by_id)`, strings once, no relocation list |
| 22, `build_table` reads twice | D320 | **closed** |
| 23, 24, 26, 31, script call and task costs | D319 | **closed** |
| 25, a `float` result's conversion | D323 | **kept** by the owner: every written value reads back as the same double |
| 27, a layer check interns paths | D321 | **closed**: paths as text |
| 28, the Watcher's `std::filesystem` and `watch()` | D321 | **closed** for stamps and polls; normalization stays (55) |
| 29, a curve read from the tree | D323 | **closed**: baked at the first sample, kept by the load |
| 30, generated struct padding | D324 | **closed**: members by alignment |

Left open from it, each recorded in its D-entry:

51. **A record's own edit rebuilds its whole table (load, development).** A one-field edit
   at 10,240 rows rebuilds every row: 1.37 ms in release, 16 ms at -O0 (D311, D320).
   Keeping an unchanged parent's rows means relocating them into the new block. Lists of
   nested views are still read twice in a build.
52. **A change to every tweak is 5–20% slower (load, development).** The tweak index's pass
   costs a little more than binding every tweak when every tweak changes (D317).
53. **A push that removes a record walks the tree (tool).** The key index that finds what
   names a removed record is built by a whole walk, so such a push costs about what the
   whole check did; the ID, rules and check validators are not scoped yet (D316).
54. **A cold sorted lookup at 8 children (hot).** About 35 ns slower than a linear one;
   sorting stays opt-in, and ties linear from 16 children (D320).
55. **`watch()` normalizes through `std::filesystem` (tool).** About 10 global-heap
   allocations a file, when the stack's file list changes; on Windows a stamp no longer
   follows a symbolic link (D321).
56. **A shipping build still links `config_write.cpp` (size).** 72 KB, through a helper
   `config.cpp` shares; `view_digest` and its helpers, about 5 KB, stay in the shape
   library (D322).
57. **The shapes JSON does not report `by_id`, and a table rebuild costs 4% more
   instructions with the string pool (tool, load)** (D324).
58. **`reload()` itself runs on the caller's thread (load, development).** Only the job
   form moves the work off it; a job copies the stack it reads against (D314).
59. **A script task's 768-byte frame takes a 1 KB block (memory).** Size classes double
   from 128 bytes (D310).
60. **The stack image is copied, not loaded in place (load).** About 7–8 MB of transient
   peak on an 8 MB image; the owner kept the copies (D325).
61. **A native `float` result's conversion, 25–45 ns (hot).** Kept by the owner (D323).

The review's "note" items (`dev/td-review-2026-11.md`, Notes) were recorded, not fixed.

## Hosts' requirements, 2026-12 (D326–D337)

Five requirements hosts brought, built from their notes (`dev/requirements-0003-0005.md` for
the last three): evaluation as a function of its inputs, many Configs on many threads, events
declared in data, budgets for script a host did not write, and whole fields. Each step held
its hot path to this skill; the D-entries hold the instruction counts.

| Requirement | D-entry | What it closed |
|---|---|---|
| Same inputs, same results | D326 | **closed**: an audit of every address-, clock-, thread- and allocator-dependent path; the one break, a NaN's sign in printed text, fixed (`nan` everywhere); a corpus compared byte for byte across two allocators, two threads and two processes |
| Many Configs, one owner each | D327 | **closed**: no lock added; a tweak registry is one live Config's (a second binds none, `tweaks_refused()`); the Windows consoles' Winsock count; `reference --json` writes the Config's registry; a ThreadSanitizer test of eight owners |
| Classes declare what they handle | D328 | **closed**: `(@handles ...)` stored cold, never read by dispatch (0 instructions on every message case); check's first warning |
| Who sends | D329 | **closed**: the message registry, `Binder::sends`, `ctx.sends`, script senders in check, the second warning, reference 1.7, check JSON 1.6, the kit's `messages`; dispatch unchanged |
| A whole field: declared, merged | D330, D331 | **closed**: `(@whole)`, rules per declaring layer in the session; a stack without a rule pays one test a merge, not a key; every merge site through one helper |
| A budget for one evaluation | D332 | **closed**: `EvalLimits::steps`, nested on one counter (the call path unchanged), the error names the budget, reply 1.3 |
| Declared native costs | D333 | **closed**: `FuncRef::cost`, `Args::spend`, the check after the lookup (+1 instruction a call, the cost's load from the line already read) |
| A bound before running | D334 | **closed**: `cost_bound` and `CheckOptions::costs`, equal to what a run spends on straight-line code; tool code, not linked unless called |
| All or nothing | D335 | **closed**: `EvalLimits::atomic`, one warm journal, `Args::on_rollback`; off, one flag test on each path that changes state, none on a call |
| Whole fields in the tools | D336 | **closed**: rules from enabled layers only, through nested types; rows, folds, edits, the shape walk, `format`, mint, shapes JSON 1.9 |
| Received text within its own limits | D337 | **closed**: `ConfigOptions::received` (tight defaults) for every read of text a host hands the Config, checks and the checker included; `session().limits` live for file layers; a refused read adds at most the cap, checked on the symbol table's out-of-line add, the probe unchanged (parse +0.05%) |

Left open from them, each recorded in its D-entry:

62. **A recursive shape is whole one level deep (data).** A shape that holds itself,
   `(condition (inner condition))`, is followed once: a deeper copy is whole only inside a
   value replaced above it, never as a key of its own (D336).
63. **A rule's walker seals whole fields by their shape's own place (tool).** `RuleWalker`
   does not follow nested types, so a `(@rule ...)` can still read inside a whole field
   reached only as another field's type (D336).
64. **`config.set`, write-back and `diff` use the top of the stack's rules (tool).** Rows
   and checks use the rules below the layer in question; these three, and `explain`, read
   the top's, which differ only when an upper layer declares a rule (D336).
65. **A whole field in a view must be `(@view no)` (load).** No member holds one value of
   any shape yet; a `Node` member can come when a host asks (D330).
66. **A rule costs about 20 instructions a matched key (load, development).** With any
   `(@whole)` in the stack the merge runs its ruled instantiation: +2.65% on a stack
   merge; a replaced field costs about what merging its values did (D331).
67. **`MethodRef` has no cost and no `evaluates_once` (hot, tool).** A message charges one
   step, so `send`'s path reads no cost field; a native method charges its data with
   `Args::spend`, and one with a raw parameter reads unbounded to `cost_bound` (D333,
   D334). Left until a host asks.
68. **A typed native property is not undone by atomic evaluation (correctness).** It runs
   the host's setter and is the host's state; loose parameters are undone (D335).
69. **`config.set` reads its undo on every call (tool).** It reads the path's scratch values
   with `explain` whether or not the evaluation is atomic: at a person's pace, and no API
   says whether one is (D335).
70. **The step check costs about 5 instructions a call with no budget set (hot).** The
   default budget is a number never reached, not a state; the check after the lookup adds
   the cost's load. Zero only with `BAKER_STEP_BUDGET` off, the compile switch (D257, D333).
71. **A Context's thread-local fallback can dangle (correctness).** The first Context made
   on a thread is its fallback for a typed lookup of a command value; destroyed on another
   thread, it leaves that pointer dangling. Only a change of the fallback could cure it;
   the cookbook states the rule (D327).
72. **New names serialize on the symbol table's lock (load).** Four threads interning only
   new names get about 2 million a second between them against 3–4 million on one; finding
   a name takes no lock (D327).

## Already aligned (keep it that way)

- `Node` is 16 bytes and `Array` is a 24-byte header with its children inline, both pinned
  by `static_assert`.
- Function, variable, object-name, and class lookup go through flat per-Context tables
  indexed by `Symbol::index()` (D44). No hashing on dispatch.
- Lazy evaluation means no temporary argument lists and no allocation per call. Calls,
  methods, messages, task steps, and `get`/`set` are proven allocation-free by
  `alloc_counter` tests; `baker_alloc_tests` fails if a Context or Config reaches
  `operator new`.
- `Tweak<float>` reads compile to one relaxed load, checked by a codegen test.
- No RTTI is needed (D49), and `BAKER_SHIPPING` builds run in CI. (Exceptions are
  gone entirely: D54, D59.)
- Object references are salted handles into a flat slot table (D4, D19), not pointers.
- Every performance decision carries before/after numbers from the same machine (D47,
  D51, D52, D77, D78).
- What only tools call is its own library, `baker::tools`, which a game links only with
  the host kit (D231); what stays in the core for tools costs a game nothing it does not
  call: no tool adds a field to a hot structure, runtime state for tools compiles out under
  `BAKER_SHIPPING`, and a shipped game links 0 bytes of `check` or `find_repeats`, and 4.8
  KB of tooling with `--gc-sections` (D100). Flag a hot struct that gains a field only
  tools use, a tool the runtime starts to reference, or tool-only code added to the core.

## Closed gaps

One line each; the D-entries hold the measurements.

1. **Allocator hook (load, hot).** Every table takes its owner's allocator, and a load
   builds in one arena (D61, D62, D64, D65).
2. **Hot and cold fields (hot), functions.** `Function`'s call fields come first, about
   one cache line; docs and overload lists follow (D78). Methods: gap 2m below.
3. **Dispatch loads (hot), functions.** A single-overload call reads the thunk and
   callable from the record, without the overload list (D78): `{add 1 2}` about 31 ns,
   no allocation.
2b. **Tag lookup (hot, load).** Each array keeps its children's tags in a run of 4-byte
   keys beside its nodes (D77): `find_float` on 20 children about 9 ns warm, 138–187 ns
   cold, from 224–293.
4. **One item at a time (hot).** `handle_all` sends a typed message to a span of
   objects, one lookup per run of a type (D66): 6.7 ns an object.
5. **Per-array refcounts (load, hot).** One count per load (D64, D65).
7. **Coroutine frames (hot).** Frames come from a per-Scheduler pool with a frame
   budget; a tick with 10,000 tasks asleep costs 5–7 ns (D58, D68).
8. **Exceptions.** None anywhere; every fallible call returns `Expected` (D54, D59).
9. **`Error` size.** `Error` is an 8-byte handle; `Expected<Node>` is 24 bytes (D55,
   D60).
11. **The STL in public headers.** Public headers reach only D55's allowed standard
   headers, checked by `tools/check_headers.py`; `std_interop.hpp` and `std_script.hpp`
   are opt-in (D60, D62).
12. **The reload history under polling (load, tool).** A host polling four times a second
   filled M3b's 256-record ring with unchanged checks in a minute; loop statistics keep
   their own 14 KB table, fed only by reloads that changed a file (D90 Q1, D92).
2m. **Method entries (hot).** A type's 120-byte `MethodEntry`s are binary-searched. With 32
   methods the stride costs a cold call 1.6 D1 misses; names in their own array would save
   those and 9 instructions, invisible in timings, so accepted (D100). Reopen if a game's
   profile names `TypeRecord::method`.
6. **Objects carry a vtable and a side table (hot).** Loose parameters come from the
   Context's allocator and leave with the object (D98). The vtable costs a cold message
   about 26 instructions and 5 ns; removing it changes how every game object is declared
   and destroyed, so accepted (D100). `handle_all` takes the caller's span: Baker never
   iterates objects itself.
44. **A view read matches F finds, not beats them (load).** W1's generated reader walks a
   record once and dispatches on each child's tag hash (D279): 40.7 ns for five scalar
   fields against 37.3 ns for five finds, because each child costs its array header's load
   where a find scans the tag run. Accepted for W1: the view is the struct and the located
   errors; the per-frame path is W2's table, built once: a row read by index is 0.67 ns
   and six instructions, by a held path 24 ns, by ID 7 ns, against 97 ns for the tree's
   `try_get` and find (D296). Closed for the per-frame path; the reader stays the load
   path's.
45. **Reading text costs 1% more instructions since W1 (load).** `parse` 1,874,727 to
   1,894,330 instructions per 16 KB, `read_string` +6% wall; the only parser change is
   D278's skipped-shape record, which the texts do not exercise. Open: isolate with
   cachegrind's per-function counts (D283). W3 added one test per closed array (the alias
   count, D286): `parse` 1,897,732, +0.18% over W1 (D290).
46. **An alias costs a scan on a merge miss (load).** With any `(@aka ...)` or, since W4,
   any `(@id ...)` in the stack (D302), a keyed child the lower array lacks scans the
   lower children's metadata (D286); without one, a bool test per miss. The scan was quadratic for a wide layer whose keys were all
   new, and a cache's replay counted as aliased, which made a cached 4 MB layer's load 30x
   slower; W3 step 6 indexes the aliases once per merge on the indexed path and records the
   count in the cache (D290). The unindexed path (32 or fewer incoming keys) still scans
   the lower array per miss: linear in it, a few times. Accepted; reopen if a profile
   shows it.
47. **`try_find` on a small array reads 48% slower on the same 209 instructions (hot).**
   After W3, `try_find (array), avg` 6.47 to 9.6 ns and `find<float>, avg` +27%, while
   `try_find` over 50 to 1000 children is 10 to 37% faster and the instruction count of a
   lookup is unchanged (D290): the find loop's alignment moved. Open: measure with
   `-falign-loops` or the loop body isolated before W2 touches lookups.
48. **`children_of` scans the parents (hot).** A table's parent ranges are one entry per
   governing array, found by a linear scan over their tags (D293); 13 ns for 8 parents.
   A table with hundreds of parents wants a sorted run of tags beside the ranges. Open:
   measure on a stack with that shape before W4.
49. **The key index's entries are 24 bytes (hot).** `index_of` binary-searches `(hash,
   Symbol, row, alias)` entries, so each probe reads a line that holds one key (D293);
   7 ns by ID, 25 ns by a held path. Keys together (the hashes alone, the rest beside)
   would halve the lines a probe touches. Accepted for W2: a read holds the index; open
   if a profile names it.
50. **A transaction of the change log keeps two snapshots (tool).** With the log on, each
   transaction keeps the Config's state after it, and the next one's before is that same
   snapshot, so one `set` costs a snapshot (the layer list copied, scratch copied, D133)
   plus its records' trees, and the merged tree is rebuilt at once rather than lazily
   (D299, D300). Off, nothing. Accepted: the log is a tool's, and a game never turns it
   on; reopen if a harness drag shows it.
10. **Tooling in the core (tool).** Accepted as a standing rule (D100), then moved out:
   `baker::tools` holds what only tools call, and a minimal shipping game is 24.2 KB
   smaller with default flags, unchanged with `--gc-sections` (D231).

