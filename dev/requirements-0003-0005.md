# Requirement notes 0003 to 0005: a step budget for one evaluation, declared handlers, whole fields

**Status, 2026-12-06: built.** 0004 in D328–D329, 0003 in D332–D335, 0005 in D330, D331
and D336; step 10 wrote `CHANGELOG.md`'s Unreleased entry, reviewed the user docs and added
`baker-gaps.md` items 62–72, what the steps left open.

*Design note for three requirement notes a host brought, written from the notes alone.
0003: a budget of operations for one evaluation, and a bound on a function's cost before it
runs. 0004: classes declare the messages they handle. 0005: a field whose nested lists are
one value. Nothing here is built yet; the D-entries come with the work. §4 holds the
questions for the owner, §5 the order of work.*

Each part says what exists, with the code and the D-entries; the gap; a design; its costs,
held to `.claude/skills/gamedev-td/` (path class first); tests; and its questions.

## 1. Note 0003: a budget of operations

### 1.1 What exists

Baker has an execution budget (D257, from finding 4 of the review of D250), a switch that
compiles it out (D259), and fixes from a later review (D266).

- **What it counts.** A step is a call through `call_body` (`src/script/context.cpp`
  241–249): a native or script function, a built-in such as `if`, `set`, `do` or `+`, a
  script handler, and a message sent from script. A message sent from C++ (`handle`,
  `handle_all`) spends nothing until it reaches a script handler, whose calls count.
  Reading a variable, a property or a literal is not a call and spends nothing. Script has
  no loop that is not a call (`register_builtins`, `src/script/builtins.cpp` 291–441: `if`,
  `set`, `do`, `func`, `override`, arithmetic, comparisons, `and`, `or`, `not`), so a
  runaway recursion spends it. A task spends from the same count each tick.
- **Where and what it costs.** `if (steps-- == 0) [[unlikely]]` before the head is
  resolved, with the refill out of line (`more_steps`, `context.cpp` 523–538). D257
  measured 5 instructions a call (`call` 307 to 312) and timings within noise. It runs on
  every call whether or not a host set a budget: the default, `kUnlimitedSteps`, is a
  number that is never reached, not a separate state. `BAKER_STEP_BUDGET=0` compiles the
  check out, and then the count is D256's to the instruction (D259).
- **Determinism.** The count is exact, the same on every run and platform (D257, and
  D326's audit of evaluation as a function of its inputs).
- **Shipping.** It is not under `kShipping`. It works in a shipping build.
- **How it is set.** Per Context: `set_step_budget(n)`, `steps_left()`,
  `set_step_hook(fn, user)` (`include/baker/script.hpp` 940–959). There is no per-call
  form. A host that wants one sets the budget before the call and reads `steps_left()`
  after. What is left carries over to the next call.
- **What it gives.** At 0 the hook is asked; 0 from it, or no hook, fails the call that ran
  out with `ErrorCode::Limit`, "the step budget ran out (Context::set_step_budget)"
  (`out_of_steps`, `context.cpp` 69–71). The error is located at the command that ran out
  and carries the script stack, as every evaluation error does. It does not say the
  budget. The count stays at 0, so the scripts after it fail too until the host sets it
  again. A Scheduler's tick stops there, and the tasks after the one that ran out wait for
  the next tick (D266, `src/script/task.cpp` 338).
- **The console.** `eval_request` (`src/script/request.cpp` 130) evaluates `(ID {command})`
  and writes `baker.reply/1.2`. It takes no budget; a host sets the Context's before each
  request. (`budget_ns` is the console's per-poll time budget, D322, and unrelated.)

**What a stopped evaluation leaves.** A step-budget stop unwinds as any error does. What it
undoes and what it leaves:

| Change | On error |
|---|---|
| a `$variable` bound by `{do}` or a script call's parameters | restored (`Rebind`, `src/script/internal.hpp` 474) |
| `{set $x v}` on a variable no frame bound (a global) | kept (`Raw<Var>::store`, `src/script/object.cpp` 564) |
| `{set [p] v}` on a script object, or a native object's loose parameter (D98) | kept |
| an object `{new}` made | kept, named and owned by the Context (`object.cpp` 701) |
| `{delete x}` | applied when the host's outermost eval returns (D67): the object goes anyway |
| `{func}`, `{override}`, `{class}`, `{extend}` | kept; only `run_autorun` journals them, to restore at its next run (D146) |
| a task spawned through `{scheduler delay_task ...}` and its kin | kept, and runs at the next tick |
| `{config.set ...}` (a console binding in `baker::tools`, development only) | kept: each call is its own scratch edit (`src/tools/console.cpp` 276–292) |
| a C++ method's or native's own effects, a typed message's handler | the host's |

So of 0003's run-time half, Baker already meets: a deterministic count of calls, a `Limit`
error located at the call that ran out with its stack, a per-Context budget, shipping
builds, and a cost of 5 instructions a call (none with the switch off).

**What `check` knows.** `check` (`src/script/check.cpp`) reads a Context's registrations
and the trees and evaluates nothing. It collects every `{func}` and `{override}` (name,
arity, stub), every `{class}`/`{extend}` (its handler names) and every `{new Class name}`
(`collect`, 62–92); then it checks each call's arity and literal argument types against
natives, script functions and the methods of objects whose class it knows (`call`,
205–245; `send`, 162–187), and lists what nothing defines as demand. It builds no call
graph and computes no cost.

### 1.2 The gap

1. **The error does not say the budget.** It says where (file, line, stack), not how many
   steps the evaluation had.
2. **No per-call budget.** A host can emulate one, but must save and restore the Context's
   count around the call, and the hook does not know which it is serving.
3. **Partial state.** A stopped evaluation keeps globals, script object properties, objects,
   definitions and tasks it made, and the deletions it asked for.
4. **A native counts 1 whatever it does.** A native that walks a list of 10,000 entries, or
   evaluates a raw argument in a loop, spends one step.
5. **No static bound.**
6. **"Nothing when no budget is set."** At run time an unset budget costs what a set one
   costs. Only the compile switch makes it nothing. §1.5 argues to keep it.

Counting evaluated nodes as well as calls (the note's third kind) is §4 Q1.

### 1.3 Design

**The rule, stated.** A step is a call (as D257), plus what a native declares it costs.
Variable, property and literal reads are not steps: each is bounded by the command that
holds it, whose size the text fixes, so the steps bound the work to within the largest
command's size. The rule goes in `docs/language.md` beside the budget.

**The error.** "the step budget of 10000 ran out", the budget being what the Context or the
call was given, grants from the hook included (a cold field beside `steps`, written by
`set_step_budget`, the hook's grant and the per-call form). Same code, location and stack.

**A per-call budget.**

```cpp
struct EvalLimits {
    uint64_t steps = Context::kUnlimitedSteps;  // at most this many, and at most steps_left()
    bool atomic = false;                         // undo what the evaluation changed if it fails
};
Expected<Node> Context::eval(const Node& node, const EvalLimits& limits);
Expected<Node> Context::run(std::span<const Node> nodes, const EvalLimits& limits);
void eval_request(Context& ctx, std::string_view line, TextSink reply, const EvalLimits& limits);
```

- The call runs on the smaller of `limits.steps` and the Context's count. What it spends
  comes off the Context's count too, so a per-call budget nests inside a per-frame one.
- When the per-call budget is what ran out, the hook is not asked: a per-call limit is hard.
  When the Context's ran out first, the hook is asked as now.
- The Context's count is not left at 0 by a per-call stop: the next call runs.
- `eval_request` adds `"steps"`, what the request spent, to its reply (`baker.reply/1.3`),
  so a tool can compare an estimate with the count.

**Declared costs for natives.**

```cpp
ctx.func("path_find", &path_find).cost(40);       // spends 40 steps a call
ctx.func("sort_all", &sort_all).cost_unbounded();  // for the static bound: no bound
// In a native whose work grows with its data:
args.spend(entries.size());                        // charges the evaluation; Limit if over
```

- `FuncRef::cost(n)` and `MethodRef::cost(n)` are charged at the call, so the run-time
  count and the static bound agree. The default is 1.
- `cost_unbounded()` marks a native whose cost the bound cannot know: it walks data, calls
  back into script, or evaluates a raw argument more than once. Run time charges it 1 plus
  whatever it `spend`s.
- `Args::spend(n)` lets a native charge for data-dependent work, and fails with `Limit` like
  a call. It is the only addition a native writer needs to make a sandboxed native honest.
- The run-time check moves after the head is resolved: `if (steps < cost) [[unlikely]]
  slow(); steps -= cost;` with `cost` read from the function's hot fields (D78) or 1 for a
  message. A compare and a subtract, as the note allows.

**Atomic evaluation** (`EvalLimits::atomic`, §4 Q2). While it runs, the Context keeps a
journal in its own allocator, and on any error (a `Limit` or another) undoes it, newest
first:

- a store to a variable that no frame of this evaluation bound: the cell's old value, the
  first time it is written (a `Rebind` already restores the ones a frame bound);
- a property set on a script object, and a native object's loose parameter: the old value or
  its absence;
- an object `{new}` made: removed and destroyed;
- a `{delete}` asked for: dropped from the deferred removals;
- `{func}`, `{override}`, `{class}`, `{extend}`: restored, through the journal `run_autorun`
  already keeps (D146), generalized from "while autorun runs" to "while a journal is open";
- a task spawned: cancelled. A task cancelled inside the evaluation is cancelled at its end,
  as `{delete}` is;
- `Args::on_rollback(fn, user)`: a native registers its own undo. The console's
  `config.set` registers one that restores the path's scratch value. A host's natives that
  change Baker-owned state through public API do the same; the effects of native code on
  the host's own state stay the host's, and the docs say so.

A successful evaluation discards the journal. A non-atomic evaluation opens none.

**The static bound.**

```cpp
struct CostBound {
    bool bounded = false;
    uint64_t steps = 0;  // when bounded: no run spends more
    Error why;           // when not: the first reason, located ("'fib' calls itself, through 'fib2'")
};
CostBound cost_bound(const Context& ctx, Symbol function, const CheckOptions& options = {},
                     std::span<const Array* const> trees = {});
CostBound cost_bound(const Context& ctx, const Node& command, const CheckOptions& options = {},
                     std::span<const Array* const> trees = {});
```

It reads what `check` reads (registrations, then the trees' definitions over them) and
evaluates nothing. For each node, in steps:

| Node | Bound |
|---|---|
| a literal, `$var`, `[property]` | 0 |
| `{if c t e}` | 1 + B(c) + max(B(t), B(e)) |
| `{and ...}`, `{or ...}`, `{do ...}`, `{set ...}` | 1 + the sum of the parts |
| `{func}`, `{override}`, `{class}`, `{extend}` | 1: the body is not run |
| `{new C ...}` | 1 + the parameter values |
| `{scheduler delay_task ...}` and its kin | 1 + their evaluated arguments: the body runs in later ticks, on their own count |
| a native with only evaluated parameters | its cost + the sum of its arguments |
| a native that takes `Raw<...>` or `Args` | its cost + the sum of its arguments, if declared `evaluates_once()`; otherwise as §4 Q3 |
| a native declared `cost_unbounded()` | unbounded |
| a script function or handler | 1 + its arguments + the bound of its body, memoized |
| a call back to a function on the current path | unbounded: recursion |
| a message to an object whose class is known | 1 + its arguments + the largest of the handler and the method it can reach (as `check`'s `send`) |
| a message to a computed object (`{$x hit 3}`, `{{find} hit 3}`) | 1 + its arguments + the largest of every handler and method of that name in the Context and the trees |
| a call by a name nothing defines | unbounded ("'foo' is not defined"), as `check` lists it in demand |

- The units are the run-time count's, by construction: the walker charges what `call_body`
  charges, at the same places. A test holds the two to each other (§1.6).
- Sums saturate; a bound past 2^63 reads as unbounded, with that reason.
- The bound holds for the definitions as they stand when it is computed. A later `{func}`,
  `{extend}` or `run_autorun` can change it, and the docs say so.
- Typed messages a native sends from C++ are the native's cost: a native that calls back into
  script declares that cost or `cost_unbounded()`.
- `check` gains `CheckOptions::costs`: when set, its report lists each script function's
  bound, and `check`'s JSON a `costs` section (`baker.check/1.6`). The reference writes a
  native's declared cost (`"cost": 40`, `null` for unbounded, absent for the default;
  `baker.reference/1.7`), so a tool that declares the game's functions from the reference
  (`Context::declare`) bounds against the same costs.

Where `cost_bound` lives is §4 Q4.

### 1.4 Path classes

| Piece | Class |
|---|---|
| the step check in `call_body`, `Args::spend` | hot |
| `EvalLimits` set-up and tear-down | hot, once per host call |
| the journal | hot, but only in an atomic evaluation |
| the error text | cold (error path) |
| `cost_bound`, `costs` in check, reference fields | tool |

### 1.5 Costs

- **The call.** The pre-lookup decrement becomes a post-lookup compare and subtract. The
  cost is a `uint32_t` in `Function`'s hot fields, where `overload_count` leaves 4 bytes of
  padding before `counters` (to dump with `-fdump-record-layouts` before relying on it), so
  no new cache line. Expect ±2 instructions on `call`, `overload`, `declared`; measure with
  `tools/count_instructions.py` and `tools/bench_compare.py --bench call`, debug row too.
  Messages read no cost field: they charge 1.
- **An unset budget.** The note asks for nothing when no budget is set. A run-time "unset"
  state would need a test on every call, which is what the decrement already is, and D257
  measured the decrement inside noise. The switch (D259) is the zero. This note keeps both
  and records it as the answer, not a deviation to fix.
- **`EvalLimits`.** Two stores and a compare at the call's start, a subtract at its end; no
  allocation. The existing `eval(node)` stays the zero-overhead form.
- **The journal.** Off: one predictable test on the paths that change state (`store`,
  property set, `new`, `delete`, the defining built-ins, spawn), none on `call_body` or on
  binding parameters. On: a push to a journal vector per change, from the Context's
  allocator, reused once warm. The allocation test runs an atomic evaluation twice and
  expects nothing from the second.
- **Code size.** `cost_bound` is tool code; with `--gc-sections` a game that never calls it
  links none of it (D100). `cost()` and `spend()` are out of line.
- **Shipping.** Everything above works in shipping. `CostBound::why`'s text is built only
  when asked.

### 1.6 Tests

- The error names the budget; per-call budgets nest inside the Context's; a per-call stop
  does not ask the hook and leaves the Context's count usable; the reply's `steps`.
- Declared costs: a native of cost 40 spends 40; `spend` past the budget fails with `Limit`.
- Atomic: each row of the journal list, rolled back after a `Limit` and after an ordinary
  error; a success keeps everything; `config.set`'s undo; nothing allocated on a warm
  second run.
- The bound against the count: for every function of the determinism corpus (D326) and
  `stacks/`' scripts with a finite bound, run each and assert spent ≤ bound; for straight
  line code with no `if`, spent = bound. Recursion, a computed call, an undeclared native
  with a raw parameter, and an unknown name each give unbounded with their reason.
- `count_instructions.py` and `bench_compare.py` rows in the D-entry; the switch-off build
  still matches D256's count.

## 2. Note 0004: classes declare the messages they handle

### 2.1 What exists

- **A message is a command sent to an object**, `{object name args...}`. It reaches, in
  order: script handlers attached by `{class}`, native methods, then `get`, `set`, `type`,
  `name` (`include/baker/object.hpp` 29–32; D50).
- **Script handlers.** `{class Name (method ($params...) body...)...}` and `{extend Name
  ...}` (D113) build a `ScriptClass`, a name and a list of handlers (`internal.hpp` 124–139;
  `read_handlers`, `object.cpp` 598–620). `Name` may be a script class or a bound C++ type.
  A bit per handler name (`handled_names`, `internal.hpp` 404) makes "no script handler" one
  load on dispatch (gap 14, D124).
- **Typed messages.** A C++ aggregate with `static constexpr auto name` (D53). `on<M>(fn)`
  on a type's binder adds the typed handler and a method named `M::name` whose parameters
  are M's fields, marked as M's script face (`object.hpp` 347–375); `handle(m)` and
  `handle_all(span, m)` send it from C++ with no `Node` built (D66). The key is an
  address, `message_key<M>`; there is no registry of message types. A type that *sends* M
  is C++ code calling `handle`, and nothing records it.
- **Check.** `collect` records each `{class}`/`{extend}` in the trees and its handler names
  (`check.cpp` 68–74); `send` resolves `{object method}` for objects whose class it knows,
  against those handlers, the registered `ScriptClass`es and the native methods, and lists
  an unhandled method as demand on the class (162–187). A command whose head is `$var` or a
  command is "an object computed at run time" and skipped (215). Evaluation fails such a
  head unless it gives an object (`call_body`, `context.cpp` 264–273), so its second element,
  when a symbol, is always a message name.
- **The reference** (`baker.reference/1.6`, `src/tools/reference.cpp` 401–506): per native
  type its methods (each with `message`, the C++ message type it is the face of, or `""`),
  properties and script `handlers` (names); per script class its `handlers`. Nothing about
  who sends what.

### 2.2 The gap

Nothing declares what a class listens to, so `check` cannot tell a handler for a message
nobody sends, or a misspelled one, from an intended one. Senders are known only for script
(and only by name when the target is computed); C++ senders are not recorded at all.

### 2.3 Design

**The declaration.** A `{class}` or `{extend}` form may carry `(@handles name...)`:

```
{class Turret
   (@handles damage repair power_lost)
   (damage ($points) {set [hp] {- [hp] $points}})
   (repair ($amount) ...)
   (power_lost () ...)}
{extend Turret (@handles overheat) (overheat () ...)}
```

- Metadata by spelling (D248): `read_handlers` skips any `@` array, so `(@handles ...)` is
  never a handler. Today it would be read as a handler named `@handles`; that changes.
- A class declares if any of its forms does; its declared set is the union. A class with no
  `(@handles ...)` behaves as today and gets neither finding.
- For a bound C++ type, the typed handlers (`on<M>`) count as declared: binding one is the
  declaration. Script handlers attached to that type are checked against `(@handles ...)`
  plus those, and against its bases'.
- Dispatch is unchanged: the declaration is stored in the `ScriptClass` (a cold
  `Vec<Symbol>`), read by `check` and the reference, never by `send`.

**Who sends.** Three sources:

1. *Script.* Every command whose head is an object (a named object, one the trees `{new}`,
   `$var`, `$this`, a command) and whose second element is a symbol sends that name. The
   sender is the class whose handler holds the command, or the function, or the file.
2. *C++ message types,* registered: `ctx.add_message<M>(doc)` records M's name, its fields'
   types and a doc, and means "C++ sends this" (§4 Q6). `on<M>` registers M too, since a
   typed handler exists to be sent to.
3. *A type that sends:* `Binder<T>::sends<M>()` or `sends("name")`, optional, for "which
   types send damage". A type that sends an untyped name from C++ (`ctx.call(obj, "tick")`)
   declares it this way, and the host's own loop declares on the Context:
   `ctx.sends("tick")`.

**Check's two findings** (`CheckReport::warnings`, §4 Q5):

- "Turret handles 'damge', which its (@handles ...) does not list", at the handler.
- "Turret declares it handles 'overheat', which nothing sends: no script sends it, no C++
  message type is named so, and no type declares it sends it", at the declaration.

Both from the trees and the registered classes, as `collect` reads them now. A tool that
checks without the game declares message types from the reference (as `declare` and
`declare_type` do functions and types), so the second finding works there too.

**The reference** (`baker.reference/1.7`):

- On each type and script class, `handles`: the declared names, or `null` for a class that
  declares none; and on each type `sends`, from `Binder<T>::sends`.
- A top-level `messages` list, sorted by name: `name`, `type` (the C++ message type, or
  `""`), `fields` (as an overload's params), `doc`, and `handled_by`: each `{type, from:
  "script" | "native", declared}`.

**Check's JSON** (`baker.check/1.6`) adds `sends`: per message name, each script site that
sends it (`file`, `line`, `by`). Script senders need the trees, which the reference does
not read, so they belong to `check`.

**"What listens to `damage`"** is then `messages[name == "damage"].handled_by` in the
reference, with `sends` from check for the other direction. The host kit's `reference` and
`check` already write both; no new command is needed (§4 Q7).

### 2.4 Costs

- Run time: none. `send`, `handle`, `handle_all` and `handled_names` are untouched;
  `read_handlers` runs at `{class}`, a load-time call, and skips one array. `add_message<M>`
  is registration, out of line (D255), with M's field types from the same deduction `on<M>`
  uses.
- Memory: a `Vec<Symbol>` per class that declares, from the Context's allocator; a record
  per registered message type. Shipping keeps the names (they are dispatch names anyway);
  the `doc` is dropped in shipping as other docs are (D268).
- Tool: `check` adds one pass over each class's handlers and a map of sent names, linear in
  the trees. Measure `check`'s instruction count against main.

### 2.5 Tests

- `(@handles ...)` is not a handler, at run time and in `check`; dispatch on a class that
  declares is unchanged; `{extend}` adds to the set.
- Each finding fires at its line and stays quiet without declarations; a typed handler
  counts as declared; a name sent from script, from a registered message type, from
  `sends` and from `ctx.sends` each silence the second finding; a computed-head send
  counts.
- The reference JSON's `handles`, `sends` and `messages`; a round trip through declaring
  from the reference gives the same findings; the determinism corpus gains a class with
  declarations (D326).

## 3. Note 0005: a field whose nested lists are one value

### 3.1 What exists

- **Shapes** (`include/baker/shape.hpp` 1–40; D84, D261) declare fields with a type (`int`,
  `float`, `bool`, `symbol`, `string`, `any`, `curve`, `(list T)`, a shape's name,
  `(key_of TABLE)`, `(asset KIND)`) and metadata (`@range`, `@one_of`, `@optional`,
  `@view`, `@cxx`, `@renamed_from` ...), in `shape::Field` (54–94). A shape governs arrays
  by tag, by `(@at ...)` path, or every child at a path with `(@keyed)`.
- **Shapes are read after the merge.** `#shape` forms are recorded in the read's
  `LoadSession` as `ShapeDecl`s, each with the layer that declared it (`root`)
  (`include/baker/parse.hpp` 124–129; D261), and the binary cache keeps them, notes dropped
  under `--drop-metadata` (`src/data/cache.cpp` 93, 629). `baker::shape` parses them into a
  `Set` and checks the merged tree (`shape::validator()`). `baker::data` does not depend on
  `baker::shape`, and the merge (`src/data/merge.cpp`) knows no shape.
- **The merge, under `Overwrite`** (`merge_into`, `merge.cpp` 255–457): an incoming
  array's values (untagged children) replace the values below; its tagged children merge
  into the child below with the same tag, recursively (272–300, 396–425). A tagged child
  the array below lacks is added (378–394). Verbs: `(k #remove)` (D143), `(k #append v...)`
  and `(k #drop v...)` (D251). A Config merges its enabled layers bottom to top, then scratch
  (`Config::Impl::merged`, `src/data/config.cpp` 998–1011).
- **So an expression merges as a record.** `(cond (all a (not b)))` under `(cond (any c
  d))`: the layer's `cond` holds no values, only a tagged child, so `any` is added beside
  `all`: `(cond (all a (not b)) (any c d))`. A list whose first element is not a symbol, or
  a brace command, is a value and is replaced whole already.
- **A stack-wide switch, consulted by the merge, already exists.** `MergeScratch::aliases`
  is set from what the layers' reads counted, so a stack with no `(@aka ...)` or `(@id
  ...)` never pays for alias lookup (`merge.hpp`; `config.cpp` 1001–1003; D286, D290).
- **No free flag bit.** `Array::flags_` holds three flags and a 13-bit metadata boundary
  (`include/baker/array.hpp` 704, 824; D260); `kHasMarker` is the subtree bit the merge tests
  for verbs.
- **Every tool walks to the leaves.** `layer_effect`, `diff`, `promote`, `explain` and the
  layer check take a layer's rows from `collect_leaves` (`src/data/config_write.cpp`
  264–318), which descends into every tagged child. The fold warning (D291) fires when a
  layer's row merges into the first of several same-tagged records.
- **The shape walk descends everywhere** (`src/shape/shape.cpp` 1218–1240); an `any` field
  is not type-checked (838), but a shape governing by tag still checks any array of that tag
  beneath it.
- **Script in braces** is a `Command` node, a value to the merge, and `check` walks it as
  script. A symbol-headed list is data: `check` never demands `all` as a function.

### 3.2 The gap

The merge has no way to treat a tagged list as one value, and it cannot see the shape that
would say so. The tools, the shape walk and write-back all assume tagged children are keys.

### 3.3 Design

**The declaration.** `(@whole)` on a field (§4 Q8):

```
#shape (trigger (@at quests * triggers) (@keyed)
   (when any (@whole))
   (reward (list reward_item) (@whole)))
```

- Any field type. `(when any (@whole))` is an expression; `(reward (list reward_item)
  (@whole))` is a list of records restated whole, which also answers D291's build orders
  without a fold warning.
- `shape::Field` gains `bool whole`. A view field that is whole must be `(@view no)` for
  now, as an `any` field must be (D277); a `Node` member can come when a host asks.

**How the merge learns it.** The parser already records each `#shape` form in the session.
When it records one, it also notes each `(@whole)` field as a merge rule, read straight
from the form: the shape's tag, its `(@at ...)` path, whether it is `(@keyed)`, the field's
name. No `baker::shape` parsing is needed in `baker::data`; a test asserts that the
session's rules and `shape::Set`'s `whole` flags agree for every shape in the tests and the
stacks. The cache needs no format change: it keeps the forms, and `(@whole)` is not a note.

**Which declaration governs.** A rule declared by layer *k* governs the merge of every
layer above *k*, and scratch; never the merge of *k* or below (§4 Q9). So a layer cannot
change how the layers below it merge, and a layer that declares and writes a field in the
same file sees the field added whole, as a new key always is. Each `LayerState` keeps the
rules in force above it, built when the layer is read (load path), shared with the layer
below when it declares none (an `Rc`), and null when no layer declares any.

**In the merge.** `MergeScratch` gains `const WholeRules* whole`, null by default, and,
only when it is set, the tag of each ancestor by depth (a slot in `Level`). Where a tagged
incoming child has found its match below (`merge.cpp` 396), before the recursion:

```cpp
if (scratch.whole && scratch.whole->here(scratch, parent_tag, tag)) [[unlikely]] {
    replace_whole(dst, found, *sa, ...);  // values and tagged children from the layer;
    continue;                              // metadata still merges key by key
}
```

- `here` is a bit test on the tag's symbol index first (a field name any rule mentions),
  then, for those, a match of the rule's `@at` path or governing tag against the ancestor
  tags, as `governs` does in the shape walk.
- Replacing keeps the layer's values and tagged children and drops the ones below; metadata
  children (`(@desc)`, a `(@was ...)` pin) merge as they do under a verb. `#remove` removes
  the field. `#append` and `#drop` apply to the field's top-level children, as for any list
  (D251, D285): appending a record to a whole list of records works. Verbs deeper inside a
  whole field resolve against nothing, as in a new key.
- `#merge` (`FillMissing`, inside one read) is unchanged: it would still fill missing
  keys inside a whole field that exists. Teaching it the rules is left until a host asks.

**Every merge of layers goes through one helper** that sets the rules per layer, as it sets
`aliases`: `Config::Impl::merged`, the overlay nest (`config.cpp` 891), the merges for
`explain` and write-back (`config.cpp` 1299; `config_write.cpp` 738, 770–772), the layer
check (`config_check.cpp` 441, 492, 504, 632), and `check()`'s fold walk, which uses the
public `merge()` today (`check.cpp` 339–351). The public `baker::merge(base, over, policy)`
stays shape-free.

**The tools.**

| Tool | A whole field |
|---|---|
| `collect_leaves` (`layer_effect`, `diff`, `promote`, `explain`, the layer check) | a leaf: its row's values are its children, one node each (`RowValues`, D285), and the walk does not enter it |
| the fold warning (D291) | never fires inside one |
| `promote` | writes the field whole |
| `config.set`, write-back | set the field whole; a path inside one is refused: "'when' is one value ((@whole)): set it whole" |
| the shape walk | checks the field by its type, does not descend for shapes governing by tag, and records no undeclared field inside it |
| `format` | nothing to change: it lays every array out alike (`include/baker/tools/format.hpp` 40–57); a test pins that an expression's layout is a list's. `--baker-mint-ids` mints no ID inside one |
| record identity | no alias or ID lookup inside a whole field: it is replaced, not matched |
| tables and views | `(@view no)` (above) |
| a host's read | unchanged: `find("when")` gives the array as written, and its children are the nodes |

**The pack rule.** A softer pack's redeclaration of a harder pack's field may not add or
drop `(@whole)`: it is a warning, and the harder declaration stands (D145's rule, applied
to the merge rules as to the check).

### 3.4 Costs

| Piece | Class | Cost |
|---|---|---|
| reading a `#shape` | load | one pass over its fields for `@whole`, only on `#shape` forms |
| the rules in force per layer | load | built at read, shared, null when none |
| a merge, no rules | load | one predictable null test per matched keyed child; no ancestor tags kept |
| a merge, with rules | load | a bit test per matched keyed child; a short path match for field names a rule mentions; a replace is cheaper than the recursion it skips |
| reads, lookups, tweaks, tables | hot | none: the merged tree is what it was, just right |
| tools | tool | a rule test per leaf; `collect_leaves` stops earlier inside whole fields |

Measure `tools/count_instructions.py`'s merge and parse cases against main with no rules
(the note's constraint: within noise) and with one rule, and a merge of `stacks/` with a
`(@whole)` field.

### 3.5 Tests

- The merge: an expression restated as another replaces it; a list of records restated in a
  new order reads in that order with no fold warning; metadata below still merges; `#remove`,
  `#append`, `#drop` on a whole field; an undeclared field with the same shape of data merges
  by tag as before.
- Governance: a rule declared by layer 2 does not change how layer 2 merges onto layer 1 but
  governs layer 3; scratch; a softer pack adding `(@whole)` warns and changes nothing; a
  cached layer and the stack image give the same tree as text.
- The tools: `layer_effect`, `diff`, `promote`, `explain` show the field as one row; a
  `config.set` inside it is refused; the shape walk does not check an expression's arrays
  against a tag-governed shape; the session's rules agree with `shape::Set`.
- `baker_alloc_tests` and the determinism corpus with a whole field.

## 4. Open questions for the owner

Each is one decision; the recommended option is first.

**Note 0003**

- **Q1. What is a step?**
  - *A call, plus a native's declared cost* (recommended): today's rule, which the
    note allows Baker to define; reads stay free.
  - *Every evaluated node:* closer to work done, but a decrement on every variable and
    literal read, which the note's "at most a compare and a decrement per counted
    operation" would then put on the commonest path.
- **Q2. Does a stopped evaluation undo what it changed?**
  - *Opt-in, `EvalLimits::atomic`* (recommended): the note's guarantee for the hosts that
    need it; nothing on the path for those that do not.
  - *Always, for any evaluation with a per-call budget:* simpler to state; every budgeted
    console request pays for a journal.
  - *Never; document what is left:* no code; the host keeps a separate Context per sandbox
    and throws it away, which does not undo a shared Config's edits.
- **Q3. What does the bound assume of a native that takes raw arguments and declares
  nothing?**
  - *Unbounded unless declared `evaluates_once()`* (recommended): sound, since such a
    native can evaluate an argument in a loop; Baker's own built-ins declare it.
  - *Each argument once, cost 1:* every script gets a number, which may be wrong.
  - *Unbounded for every undeclared native:* strictest for a sandbox; most scripts read
    unbounded until a host annotates every native.
- **Q4. Where does `cost_bound` live?**
  - *Beside `check`, in `baker::script`* (recommended): a mod loader in a shipping game
    can bound a script before running it; `--gc-sections` drops it otherwise.
  - *In `baker::tools`:* the core stays smaller without flags; a shipping game that bounds
    mods links the tool library.

**Note 0004**

- **Q5. How severe are the two findings?**
  - *Warnings* (recommended): as an undeclared shape field is (D315); a dead
    subscription is not a broken program, and `warnings_refuse` can still refuse it.
  - *An undeclared handler is an error, a message nobody sends a warning:* the class
    opted into a contract and broke it.
  - *Both errors:* strictest; a declared message waiting for its sender fails `check`.
- **Q6. How does C++ say what it sends?**
  - *A registry of message types, `ctx.add_message<M>()` (and `on<M>`), plus optional
    `Binder<T>::sends<M>()` and `ctx.sends("name")`* (recommended): the reference can list
    messages with their fields, and "which types send" where declared.
  - *Only `Binder<T>::sends` and `ctx.sends`:* no registry; untyped and typed alike.
  - *Infer: a name some type handles with `on<M>` counts as sent:* no new API; a message
    only script classes handle is never known to be sent.
- **Q7. Does "what listens to X" get a command?**
  - *No; the reference's `messages` and check's `sends` answer it* (recommended): tools
    already read both JSON documents.
  - *A host-kit command, `baker messages NAME`:* one line for a person at a shell.

**Note 0005**

- **Q8. How is a whole field written?**
  - *`(@whole)` metadata on any field type* (recommended): composes with `(list shape)`,
    so a list of records restated whole is checked element by element.
  - *A new field type, such as `(when expr)`:* reads well for expressions; cannot be a
    typed list of records.
  - *Both:* two spellings of one rule.
- **Q9. Which layers does a declaration govern?**
  - *The layers above the one that declares it, and scratch* (recommended): a layer never
    changes how the layers below it merge, as the note requires.
  - *Every merge in the stack, whoever declares it:* simplest, one rule set per stack; a
    mod's `#shape` re-merges the base, against the note.
  - *Only declarations in the stack's base layer:* simplest to reason about; a pack cannot
    add a whole field for its own new shapes.

### The owner's answers (2026-12-05)

- **Q1:** a call, plus a native's declared cost; reads stay free.
- **Q2:** opt-in, `EvalLimits::atomic`.
- **Q3:** a native taking raw arguments is unbounded unless it declares `evaluates_once()`
  or a cost.
- **Q4:** `cost_bound` beside `check`, in `baker::script`.
- **Q5:** both findings are warnings.
- **Q6:** a registry of message types (`add_message<M>()`, also filled by `on<M>`), plus
  optional `Binder<T>::sends<M>()` and `ctx.sends("name")`.
- **Q7:** a host-kit command, `messages NAME`, beside the JSON: what handles and what sends
  one message, as text or `--baker-json`. It joins step 2.
- **Q8:** `(@whole)` metadata on any field type.
- **Q9:** a declaration governs the layers above the one that declares it, and scratch.

## 5. Order of work and size

Each step is one branch, committed green, with its D-entry and numbers. Sizes are rough:
small is a day or less, medium a few days.

| Step | Note | What | Size |
|---|---|---|---|
| 1 | 0004 | `(@handles ...)` in `{class}`/`{extend}`, stored, skipped by dispatch; check's first finding | small |
| 2 | 0004 | message registry, `sends`; script senders in check; the second finding; reference 1.7 and check JSON 1.6; the kit's `messages NAME` | medium |
| 3 | 0003 | the error names the budget; `EvalLimits::steps` on `eval`, `run`, `eval_request`; reply 1.3 | small |
| 4 | 0003 | declared native costs and `Args::spend`, the check after the lookup; instruction counts | small |
| 5 | 0003 | `cost_bound`, `costs` in check, costs in the reference; the bound-against-count test | medium |
| 6 | 0003 | atomic evaluation: the journal, `on_rollback`, `config.set`'s undo | medium |
| 7 | 0005 | `(@whole)` in shapes and the session's rules; the pack rule; views refuse it | small |
| 8 | 0005 | the merge, per-layer rules, the one helper at every merge site; instruction counts | medium |
| 9 | 0005 | the tools: leaves, folds, promote, write-back and `config.set`, the shape walk, format and mint tests | medium |
| 10 | all | docs (`language.md`, `cookbook.md`, the JSON docs), changelog, `baker-gaps.md` | small |

0004 goes first: it is the smallest and has no hot path. 0003's steps 3–5 give the note's
run-time half and the estimate; 6 is the largest and waits for Q2. 0005's step 8 changes
the merge and is measured hardest.

## 6. Answers to the notes

- **0003.** Most of the run-time half exists: a deterministic step a call, located `Limit`
  errors with the script stack, a per-Context budget, shipping builds, 5 instructions a
  call and none with `BAKER_STEP_BUDGET` off. Coming: the budget in the error, a per-call
  budget, declared native costs, an opt-in atomic evaluation, and a static bound in the
  same steps. An unset budget at run time costs what a set one does; the zero is the
  compile switch. Steps count calls, not nodes. Natives that loop or call back into script
  must declare a cost or `spend`, or the bound is not a bound.
- **0004.** Buildable as asked with no dispatch cost. C++ senders must be declared: Baker
  sees script's sends, but a C++ `handle<M>` call leaves no record, so a host registers its
  message types (or the types that send them). Script senders appear in `check`'s output,
  handlers in the reference.
- **0005.** Buildable as asked. The merge never saw a shape; the rule reaches it through
  the session's `#shape` forms, layer by layer, so a stack without `(@whole)` pays a null
  test per matched key. Brace script is already one value. A whole field in a generated view
  must be `(@view no)` for now.
