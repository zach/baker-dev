# Decisions

Deviations from and clarifications of `dev/spec.md`, with the reasoning. Short entries,
newest last. Background documents live in `dev/background/`.

---

## D1. `#merge` fills missing keys; Config layers override

*Spec §4, Appendix A.*

The spec calls the slide's merge example — `(a (b 1))` merged with `(a (b 2) (c 2))`
giving `(a (b 1) (c 2))` — a typo, and asks for last-write-wins. Re-reading Appendix A,
the slide is consistent with how the original was used: the *app-level* file `#merge`s
`default.dta`, so the app file is loaded first and defaults are merged *into* it. With
that direction, first-write-wins is exactly what lets the app file override. Community
format notes describe `#merge` the same way.

So we have both, explicitly:

- **`#merge` directive in a data file:** fill-missing. Existing keys keep their value,
  missing keys are inserted, subarrays present on both sides recurse. Faithful to DTA, so
  files written for the original behave the same.
- **`Config` layers (`push_layer`, `load`/`merge` shorthands):** last-write-wins. Layers
  merge bottom to top and higher layers override leaves.

One merge routine with a policy flag, not two implementations. The source carries a
comment pointing here so the next person who checks the slide knows why.

## D3. No Harmonix files in the repository or CI

*Spec §8, M1.*

Genuine Harmonix `.dta` files are Harmonix copyright, which conflicts with keeping the
repository cleanly MIT. We vendor none and CI fetches none.

- CI's corpus test runs over **original fixtures** in `tests/corpus/`, hand-written to
  exercise the same syntax real files use (quoted symbols, macros, `#ifdef`, `#merge`,
  commands, properties, odd comments, hex ints, etc.).
- `tools/parse_corpus` (M1) points the parser at any local checkout, e.g. of
  `mariteaux/milo-script-library`, for a manual 100% parse check. The M1 "real corpus at
  100%" gate is satisfied by running it locally and recording the result here.
- The fuzzer is seeded from the original fixtures.

## D4. `Object` nodes hold a salted handle, never a pointer

*Spec §1 table vs. §5; `background/halo-tags-vs-dataarray.md` §6.*

The §1 table says `Object*`; §5 says a 32-bit salted handle. The handle wins. In
`baker::data`, `Type::Object` is an opaque 32-bit handle (16 index + 16 salt) that copies,
compares, prints, and round-trips but cannot be resolved; `baker::data` knows nothing
about `Context`. `baker::script` owns the per-`Context` object table and does strong
(`get`) and weak (`try_get`) resolution.

## D5. Handler cache: rewrite slot 0 in place

*Spec §5, "Handler caching"; §2 layout targets.*

The array header has no room for a cached handler plus generation. As in the original,
first execution rewrites the command's slot 0 from `Symbol` to `Func`, pointing at the
handler record (which keeps the name, so printing, write-back, and error messages are
unchanged). The registry generation is stored in the node's 3 spare padding bytes (24
bits); a mismatch re-resolves. Node and header sizes are unchanged.

Consequence to keep in mind: execution mutates the array. That conflicts with
"multi-thread-read-after-freeze" for *script* arrays executed concurrently, and with
macros sharing arrays across sites (harmless: the rewrite is idempotent and
name-preserving). If either bites, or the M4 benchmark shows the cache doesn't pay, drop
it and record that here.

## D6. Tags are Symbols only

*Spec §3.*

`find` matches only arrays whose first node is a `Symbol`. Lookup stays a pointer
comparison, and "same tag" means the same thing everywhere: lookup, merge, sorted mode,
provenance, write-back, and shapes. Accepting String tags too would make merges silently
duplicate entries whenever a key was spelled one way in the base and the other in an
override. Real data overwhelmingly keys by symbol; string-first arrays are mostly ordered
display lists and plain string lists.

Keys that aren't bare symbols use the quoted form, `'bacon and eggs'`. The spec's menu
example is corrected accordingly. To catch the mistake this invites, a *failed* lookup
checks for a String-tagged child with the same text and suggests the quoted-symbol
spelling in the error. That check is on the error path only.

## D7. Background documents

The spec's `reading-a-studio.md` was supplied as `harness-lens-on-development.md`; it is
stored under the spec's name. All six companion documents are in `dev/background/`.

## D8. Known extension point: epoch-cached pure commands

*From `background/seexpr-vs-baker.md` §8.* A command whose inputs are all tweaks is
constant until reload and could be memoized on the reload epoch if its functions were
marked pure. Not built — it adds a purity annotation and an evaluation cache for a
workload Baker doesn't have. Recorded so it isn't reinvented by accident.

## D9. M0 build layout

- Three CMake targets: `baker_data` (`baker::data`), `baker_script` (`baker::script`,
  links `baker::data` PUBLIC), and the interface umbrella `baker` (`baker::baker`).
  `BAKER_BUILD_SCRIPT=OFF` builds the data layer alone; CI has a job that does exactly
  that, so a reverse dependency fails the build.
- Build switches: `BAKER_BUILD_SCRIPT`, `BAKER_BUILD_TESTS`, `BAKER_ATOMIC_REFCOUNT`,
  `BAKER_SHIPPING`, `BAKER_NO_EXCEPTIONS`, `BAKER_SANITIZE` (`address,undefined` etc.).
  Feature switches become compile definitions on the library targets.
- doctest 2.4.11 vendored under `third_party/doctest/` (MIT), recorded in
  `THIRD_PARTY.md`.

## D10. Lexical details the spec leaves open

*Spec §1. M1.*

- **Whitespace** is every byte <= 0x20, so stray control characters never break a file.
  A UTF-8 byte order mark at the start of a file is skipped.
- **Comments:** `;` to end of line, and `/* ... */`, which starts only at the beginning of
  a token (so `a/*b` is one symbol). An unterminated block comment is an error.
- **Strings** have exactly two escapes, `\n` and `\q` (double quote), as in DTA. Every
  other backslash is literal, so Windows paths need no doubling. Strings may span lines.
- **Quoted symbols** `'like this'` have no escapes and may span lines. They are never
  macro-expanded, which makes them the way to write a symbol that collides with a macro.
- *Numeric ranges below were widened by D18.*
- **Integers:** decimal must fit int32, or it is an error. `0x` hex may use all 32 bits
  and keeps its bit pattern (`0xFFFFFFFF` is -1), because hex is how flags and colors are
  written. A leading `+` or `-` is allowed on both.
- **Floats** must fit a float (`1e39` is an error). `inf` and `nan` are symbols.
- An atom that is not a number (`1e`, `0xZZ`, `1.2.3`, `12abc`) is a symbol, not an error.

## D11. Directive details

*Spec §1. M1.*

- Paths after `#include` / `#merge` may be bare or `"quoted"`; real files use bare paths.
  They resolve against the including file's directory, then `LoadSession::include_dirs`.
- Two directives beyond the spec, both from the DTA format: `#include_opt` (missing file is
  not an error) and `#autorun {cmd}`, whose commands are collected in
  `LoadSession::autorun` for the host or `baker::script` to run.
- `#define NAME (body)` defines a macro, but only if the `(` is on the same line as the
  name; otherwise `#define NAME` is a flag and the array that follows is ordinary data.
  Macros and flags share one table, so `#ifdef` sees both.
- `[NAME ...]` defines a macro only at a file's own top level; deeper, `[...]` is a
  Property. Consequently a Property can never sit at the top level of a parsed tree (it
  would print back as a macro definition); splicing one there is an error.
- Conditionals are token-level and may span brackets; they must close in the file that
  opened them. Unknown directives are errors, except inside a skipped branch.
- Include cycles, include depth (32), included-file count (4096), nesting depth (256,
  counting arrays spliced from macros), and total nodes per read (2^26) are all bounded by
  `ParseLimits`, so an exponential macro or a self-include fails cleanly.

## D12. Array header layout

*Spec §2.* The 24 bytes are: refcount 4, size 4, file Symbol 8, line 4, height 2, flags
2. `height` (1 + tallest child array) exists so the parser can bound nesting even through
shared macro arrays, which in turn bounds every recursive walk (destruction, printing,
equality, merge). `flags` is reserved for M2's sorted-lookup mode.

## D13. Values the printer cannot spell

*Spec §1, round-trip.* A parsed tree always round-trips (fuzzed). Trees built in C++ can
hold values DTA text has no spelling for; the printer does its best and documents them:

- a symbol that needs quoting and also contains `'`;
- a string containing a literal backslash followed by `n` or `q`;
- NaN or infinite floats (printed as `nan` / `inf`, which read back as symbols);
- Object handles (printed as a quoted symbol `'<object 3:17>'`);
- a Property node at a root's top level (D11).

The printer also never starts a file with UTF-8 BOM bytes (it adds a leading space): the
reader skips a BOM there. The fuzzer found that case.

## D14. Type errors from a bare Node have no location yet

*Spec §2.* A Node does not know which array holds it, so `Node::as_int()` on a leaf
reports the value and types but no file or line. (A mismatched *array* node reports its
own location.) M2's array-level accessors (`find_int` and friends) add file, line, and
array path. This is also how the float/int rule reads: an int always reads as a float; a
float reads as an int only when integral and in range, so `12.75` as an int is an error
while `12.0` is 12. That reconciles §2's "coerce freely" with its own error example.

## D15. `#merge` details

*D1, spec §4.* Fill-missing merge matches arrays by symbol tag only (D6). Non-array nodes
in the merged file are ignored; arrays whose first node is not a symbol are appended. Merged
arrays are rebuilt, never mutated in place, because macro expansion may share them. The
overwrite policy for Config layers arrives in M3.

## D16. Symbol table locking

*Spec §2.* Interning takes a mutex, so files may be parsed on several threads. Parse
throughput is about 115 MB/s on the generated benchmark (Release, gcc 13, one thread),
well above the 40 MB/s target, so there is no reason yet for a lock-free table.

## D17. M1 results

- **Corpus.** Per D3 there is no Harmonix corpus here. The hand-written corpus in
  `tests/corpus/` parses and round-trips at 100%, and so does every prefix of every
  file. The real-corpus gate is run locally with
  `baker_parse_corpus --roundtrip <checkout>`; first run 2026-10-13, recorded in D101.
- **Fuzzing.** `baker_parse_fuzzer` (libFuzzer, ASan+UBSan, seeded from the corpus) checks
  that every input either fails with a located error or parses and round-trips. It found
  two bugs, both in BOM handling (`tests/fuzz_regressions/`), and then ran clean for 1.2M
  execs (the M1 gate). A 10M-exec run (spec §8) then finished clean: 10,000,000 execs in
  17 minutes, 940 edges covered, a 950-input corpus grown from the seeds, no failures.
  CI fuzzes for two minutes per push.
- **No-exceptions build** compiles with `-fno-exceptions` and runs the full suite; CI has
  a job for it.
- **Size.** `baker::data` is about 1,920 counted lines after M1. The parser and
  preprocessor are about 640 of those, `Node` about 260.

## D18. Numbers are stored at 64 bits

*Deviates from spec §1 ("Int/Float are deliberately 32-bit ... do not widen the storage").
Decided 2026-10-11 after the core-types research (`background/core-types-references.md`).*

Int is stored as `int64_t` and Float as `double`. The spec's reason for 32 bits was node
size, but on the 64-bit targets Baker requires the payload is 8 bytes anyway because it
holds pointers, so widening costs nothing; `sizeof(Node)` is still 16. Every reference
value type examined stores scalars at 64 bits (Lua 5.4, Luau, Godot's Variant, UE5's
doubles for world positions), and 32-bit floats represent integers exactly only to
±2^24 and positions to roughly ±32 km.

- **Reads:** `as_int()` returns `int64_t` and `as_float()` returns `double`. `as<T>()`
  reads any arithmetic type, with a range check for narrower types (`as<int32_t>()`,
  `as<uint8_t>()`, `as<float>()`). An int reads as a float (rounded beyond 2^53); a float
  reads as an int only if integral and in range (D14 otherwise unchanged).
- **Construction:** any integer or floating-point type converts to a Node, so `long`,
  `int64_t` and `unsigned` no longer collide.
- **Literals:** decimal integers must fit int64. A hex literal denotes its unsigned
  value, so `0xFFFFFFFF` is 4294967295 (no longer -1), and hex above
  `0x7FFFFFFFFFFFFFFF` is an out-of-range error rather than a silent negative. Floats
  must be finite doubles; literals that overflow or underflow to zero (`1e309`,
  `1e-400`) are errors, subnormals are fine.
- **Parsing** uses vendored fast_float everywhere, not `std::from_chars`. libc++ only
  gained double `from_chars` in LLVM 20, and Apple only ships it for iOS/macOS 26
  deployment targets (verified against libc++'s `availability.h`), so the previous code did
  not compile for Android NDK r28 and earlier or for older Apple targets. Using one parser
  everywhere also makes edge cases (subnormals, out-of-range) identical on every platform.
- **Printing** uses `std::to_chars` (shortest round-trip) except on Apple, where libc++
  gates double `to_chars` behind newer deployment targets; there a portable formatter
  picks the shortest `%g` that reads back exactly and normalizes the locale's decimal
  point. Both are tested to round-trip 20,000 random doubles. CI gains a libc++ job.

## D19. Object handles are 64-bit

*Deviates from spec §5 (16-bit index + 16-bit salt). Refines D4.*

`ObjectHandle` is a 32-bit table index plus a 32-bit salt, the layout of Unreal's
`FWeakObjectPtr` (`ObjectIndex` + `ObjectSerialNumber`). 65,536 live objects per context
is too few for current games, and EnTT's and flecs' defaults are far larger. The handle
still fits the Node's 8-byte payload, so this costs nothing; baker::script (M5) is its
first user.

## D20. Refcounts are atomic by default

*Deviates from spec §2 (non-atomic by default, atomic as an option).*

`BAKER_ATOMIC_REFCOUNT` now defaults to ON. Copying a Node that holds a String or Array
writes its refcount, so the spec's "multi-thread read after freeze" model was only safe if
readers never copied a Node, an easy rule to break. Unreal made the same call: UE5's
`TSharedPtr` defaults to `ESPMode::ThreadSafe`. The evidence offered for non-atomic counts
in job-system engines turned out to be unverifiable (`background/core-types-references.md`).

Cost: no measurable difference on the parse benchmark (about 145–170 MB/s either way,
within run-to-run noise). M2's lookup benchmarks will measure copy-heavy paths. The
setting is always passed as a PUBLIC compile definition, because translation units that
disagree would violate the ODR; `-DBAKER_ATOMIC_REFCOUNT=OFF` remains for
single-threaded programs and has its own CI job.

## D21. The Expected<T> choice is made once, by the library's build

`Expected<T>` is `std::expected` in C++23 and Baker's shim in C++20. Compiled functions
like `try_read_file` return it, and the Itanium ABI does not mangle return types, so a
C++20 library linked into a C++23 program (or the reverse) would have linked silently
with two different layouts. CMake now checks once, at configure time, whether the
library's build has `std::expected`, and exports `BAKER_STD_EXPECTED=0/1` with the
target. A consumer that cannot match gets a compile-time `#error`; a C++23 consumer of a
C++20 build simply uses the shim too. Builds without CMake fall back to detecting it per
translation unit, and must then compile everything at one standard.

## D22. Portability fixes from the core-types review

- **No `std::filesystem` in the library.** Baker never opens files itself (the
  `LoadSession` reader does), so include paths are joined and normalized lexically, in
  about 40 lines; both `/` and `\` separate. This drops a dependency that console and VFS
  users avoid. The tools and tests still use it.
- **MSVC no-exceptions** builds now actually disable exceptions (`/EHs-c-`,
  `_HAS_EXCEPTIONS=0`) and have a CI job. Exceptions-off is the norm in shipping game
  builds (EASTL defaults to it; see the references).
- **Android:** clang defaults to C++17, so `ndk-build` users must add `-std=c++20`
  themselves; CMake users get it from the target. Noted in the README.

## D23. Symbols stay case-sensitive

*Decided 2026-10-11.* Unreal's `FName` compares case-insensitively and keeps the first
spelling for display. Baker keeps DTA's case-sensitive identity instead: "first spelling
wins" would let the printer change a symbol's case depending on load order, which breaks
round-tripping and minimal write-back diffs (M3). To catch `Health` versus `health`
mistakes anyway, a failed lookup suggests a case variant of the name when one exists (M2,
alongside D6's quoted-symbol hint), and `check` warns when data mixes case variants of a
name (M4).

## D24. Results after D18–D23

Re-verified on 2026-10-11 with every configuration passing locally:
- gcc 13 and clang 18 at C++20 and C++23;
- clang 18 with **libc++ 18**, which is what failed before D18;
- data-only, no-exceptions, plain refcounts, ASan+UBSan, TSan, and shipping builds;
- a build with the Apple formatting fallback forced on.

The fuzzer ran 2M execs clean on the new number handling, reaching 1,325 edges.
`baker::data` is now 2,063 counted lines; vendored fast_float is third-party and not
counted.

## D25. Lookup API shape

*Spec §3, M2.*

- **`find(tag)` returns `const Array&`**, not a pointer, so chains read
  `menu.find("eggs").find_float("price")` rather than the spec's `->`. The talk's
  `FindArray` returned a pointer because it had no exceptions; ours throws on a miss, so a
  pointer that is never null would only invite needless checks.
- **`try_find(tag)` returns a nullable `const Array*`**, the spec's "optional-ish" form,
  rather than `Expected`: it is the zero-cost "is it there?" question and allocates
  nothing. Every *typed* lookup (`find_int`, `find<T>`, `get<T>`, ...) has a `try_` twin
  returning `Expected<T>` with a located error, as the spec asks. `try_get(path)` follows
  `try_find`.
- **`find_int` returns `int64_t` and `find_float` returns `double`**, as `as_int` and
  `as_float` do since D18. `find<int32_t>`, `find<float>` and the like narrow with a range
  check.
- **Fallback overloads return the fallback only when the key is absent.** A present value
  of the wrong type is still an error: silently using the default because a designer wrote
  `(price "12")` is the failure located errors exist to prevent. Because they can throw,
  the fallback forms are compiled out under `BAKER_NO_EXCEPTIONS`; the twin is
  `try_find(tag, fallback)` / `try_get(path, fallback)`, which returns `Expected<T>` with
  the same semantics. (`try_find<T>(tag).value_or(x)` is the "default on any failure"
  form, if that is really wanted.)
- **`find_str` reads String nodes only**, like `as_str`. Symbols and strings stay distinct
  types everywhere (D6).
- **Error paths.** A lookup along a `Path` reports the full path walked, matching the
  spec's example exactly. A chain of `find()` calls reports only the tag of the array the
  failing call was made on: arrays have no parent links (they are shared by macros, and the
  header has no room), and a returned handle carrying its ancestry would dangle as soon as
  someone stored it. The file and line, which locate the value precisely, are always
  present.
- **Commands and Vars.** Typed lookups are where M4's implicit evaluation will happen. In
  M2 a Command or Var value is a clean error saying it needs `baker::script`, which is also
  the spec's required behavior for a data-only build. Raw access (`find`, `at`,
  `Convert<Node>`) never evaluates.

## D26. `Convert<T>` is a class template, and reads one way for now

*Spec §5 ("an ADL-findable customization point").*

`Convert<T>` is specialized, like `std::hash` or `fmt::formatter`, rather than found by
ADL. A converter for a type you do not own (`glm::vec3`) then needs no names added to
someone else's namespace. The interface is `static bool from(const Values&, T&)` plus an
optional `name` for error messages; returning `bool` keeps converters short and
exception-free, and the library builds the located error itself. The reverse direction
(`T` to `Node`) arrives with M3/M4, which are the first to need it.

`Values` is the run of nodes a lookup found: the values after a tag. Scalars read the
first value and ignore the rest, which the inline-metadata syntax requires:
`(width 2 (range 0 10) (step 1))` must read as 2. `Values::read(i, out)` reads one element;
for compound types an element that is an array reads as its contents, so one `Convert<Vec2>`
handles `(size 1920 1080)`, `(points (1 2) (3 4))` as `std::vector<Vec2>`, and
`renderer.points.1`. Scalars never descend, so an array element is never silently read as
its first number. Built in: all arithmetic types (range-checked), `bool`, `Symbol`,
`std::string_view`, `std::string`, `Node`, `std::vector<T>`, `std::array<T, N>`.

## D27. Path syntax

*Spec §4 (`cfg.get<float>("renderer.clear_color.0")`).*

`Path` is shared by `Array::get` and M3's `Config::get`. Segments are separated by `.` or
`/` (errors print paths with `/`, as in the spec's example, so a path copied out of an
error message works); `'quoted'` segments hold any character but `'`; an all-digit
segment is an index. A name selects the child array with that tag and continues with its
values; an index selects the n-th value (0 is the first value after the tag, so
`clear_color.0` is the red channel), continuing inside it if it is an array. A name applied
to a leaf finds nothing (absent, not a type error). Malformed text (`a..b`, a trailing
separator, an unterminated quote) makes an invalid `Path`, and looking one up is a Syntax
error even with a fallback.

Parsing interns every name, about 150 ns for a four-segment path. Hold a `Path` in a
static or member for hot lookups (18 ns for the same four segments).

## D28. Sorted mode reorders the array

*Spec §3 ("`sort_for_lookup()` marks an array as sorted by tag").*

The header has two spare bytes, not room for a side index, so sorting reorders the
children in place: everything that is not a tagged array moves to the front in its
original order (so a tag in slot 0 stays in slot 0), and tagged arrays follow, stably
sorted by symbol hash and then text. That order depends only on the text, so printing a
sorted array is deterministic across runs, and the stable sort keeps duplicate tags in
order, so `find` still returns the first. `find` then does a `partition_point` (no extra
storage). `set()` clears the flag; re-tagging a child in place is not detected and is
documented. Measured crossover is about 50 children: at 20, linear is faster (spec §3's
"linear is the right default" holds); at 200, sorted is 3x faster; at 1000, 6x.

## D29. Empty arrays carry one placeholder node

*Spec §2 ("one allocation per array, ... sized exactly").*

`find`'s scan reads each child array's first node. To skip the per-child size check, an
empty array's allocation holds one `Int 0` node past its (zero) size, which is never
visible and never destroyed. That turns the scan into two branches per child instead of
six and took the worst case of `find_float` on 20 children from 27 ns to 16 ns (gcc 13).
The cost is 16 bytes per empty array, which are rare in real data. The M8 binary cache
must keep the invariant.

## D30. M2 results

*Recorded 2026-10-11, Release, gcc 13 / clang 18, one thread, this container.*

| Benchmark (20-child array, interned keys) | gcc 13 | clang 18 | Target |
|---|---|---|---|
| `find_float`, average over the 20 keys | 9.6 ns | 7.2 ns | ≤ 25 ns |
| `find_float`, 20th key (worst case) | 16.5 ns | 11.0 ns | ≤ 25 ns |
| `try_find_float`, worst case | 15.8 ns | 11.5 ns | |
| `find_float("key19")`, interning every call | 31 ns | 26 ns | |
| `get<int>(Path)`, 4 segments, held `Path` | 18.8 ns | 18.2 ns | |
| `get<int>("...")`, parsed every call | 149 ns | 147 ns | |

Spec §7's target is met with margin. Calling with a string literal interns on every call
(a hash and a mutex), which roughly doubles the cost; a hot loop should hold a `Symbol`,
and M3's `Tweak<T>` makes the question moot for config. Successful lookups make no
allocations, enforced by a test with a counting `operator new` (`tests/support/`).
Parse throughput is unchanged at about 127 MB/s.

- **Errors** carry the key, expected and actual types, file, line, and path; failed name
  lookups suggest the quoted-symbol spelling (D6) or a case variant (D23).
- **Fuzzing.** A second libFuzzer target, `baker_lookup_fuzzer`, takes a path and DTA
  text and checks that every typed lookup either succeeds or fails with a located error,
  that a path prints back as itself, and that sorted and linear `find` agree on every array
  in the tree. It ran 2.2M execs clean under ASan+UBSan locally; CI runs it for a minute
  per push, and a unit test runs the same properties over the corpus.
- **Builds.** Passing locally with warnings as errors: gcc 13 and clang 18 at C++20 and
  C++23, clang with libc++, data-only, ASan+UBSan, TSan, plain refcounts, shipping, and
  no-exceptions (gcc and clang). The parse fuzzer re-ran 1.36M execs clean after the
  empty-array change. MSVC is covered only by CI. Under TSan the allocation-count test
  reports itself skipped, because TSan's runtime owns `operator new`.
- **Size.** `baker::data` is 2,718 counted lines, up 387 from M1. Lookup, paths, sorted
  mode, and their error messages are about 250 of those; the built-in converters most of
  the rest.

## D31. How Config layers merge

*Spec §4, D1, M3.*

Within a tagged array, the *values* are every node after the tag that is not itself a
tagged array (numbers, strings, commands, untagged arrays like `(1 2)`), and the
*children* are the tagged arrays. Overwrite merging: if the incoming array has any values,
they replace the existing values as a list; children merge by tag, recursively; missing
children are appended. So `(width 3)` over `(width 2 (range 0 10))` gives
`(width 3 (range 0 10))`, and `(clear_color 1 0)` over `(clear_color 0.1 0.1 0.12)` gives
`(clear_color 1 0)`, not a positional mix. Duplicate tags match the first occurrence, as
`find` does. Repeated tags therefore behave as a list only within one layer, so an override
that must reach the third `phase` needs keyed phases (`phase_3`).

`#merge` (fill-missing, D15) and layers (overwrite) are one routine, `detail::merge_into`,
with a policy flag; `baker::merge()` exposes it. Merging never mutates: changed arrays are
rebuilt, unchanged ones are shared, and a rebuilt array takes the file and line of whichever
side supplied its values.

## D32. Provenance comes from the layer trees

*Spec §4 ("Provenance").*

Arrays have no room to record a layer, and merging rebuilds them. Instead, `source(path)`
asks the layers themselves, top down: the value comes from the topmost layer whose own tree
has values at that path, which is exactly the overwrite rule above. That layer's array gives
the file and line, even when the value was pulled in by `#include` or `#merge` within the
layer. A path that names a pure container reports the topmost layer that has it. Live edits
report layer `"live"`. Anonymous layers from `load()`/`merge()` are named by their path.

## D33. Edit mode is a side table of spans

*Spec §1 ("Edit-mode parsing and write-back").*

`LoadSession::source_map` turns a parse into an edit-mode parse. The `SourceMap` keeps each
file's text and, per array, the byte span of the array and of every node in it, plus the
macro name when a node was spliced in from a macro. The spec's "trivia" (comments and
whitespace) is not stored separately: it is the text between spans, and write-back
splices tokens into the original text, so it is kept by construction. Nodes and arrays are
unchanged; a gameplay parse records nothing and pays one null check per node. Spans are
carried through `#include` and through `#merge`'s rebuilt arrays. The map holds a `Ref` to
every array it describes, so an address cannot be reused while it is a key. The parse
fuzzer now also checks that every span lies in the text and every literal scalar token
re-reads as its node.

## D34. Write-back

*Spec §1, §4.*

- **Live edits.** `cfg.set(path, value)` and `Tweak::set` put the value in a `"live"` layer
  above all others, so it shows in `source()` and `unsaved()` until it is saved. Without a
  Config, `Tweak::set` just changes the value.
- **`write_back(path)`** finds the layer that supplies the value beneath the live layer
  (D32), walks that layer's tree, and replaces only the value tokens. Each one must be a
  literal in a file. Unchanged values keep their original text, so `3` is not rewritten as
  `3.0`. If the number of values changes, the old ones must be adjacent. Floats are written
  as their shortest decimal (`0.7f` as `0.7`).
- **Refusals** are `ErrorCode::Refused` with the file and line of what would have had to
  change: a value spliced from a macro (naming the macro), an array assembled by `#merge`
  without spans, a layer with no file (an overlay), a layer not read in edit mode, or a file
  whose text on disk differs from what was read ("reload before writing back"). It never
  guesses.
- **`write_back_to(path, layer)`** is the explicit "different layer" call. If the key is
  missing in that layer's file it is added, as `(width 4)` inside the deepest existing
  ancestor, or as a new top-level form at the end of the file.
- After writing, the layer and those above it are re-read, and the live edit is dropped
  only if the files now produce the same value. Writing below a layer that overrides the
  value keeps the live edit, so the running value does not jump.
- The library writes through a replaceable `Writer` (default: `fopen`), as it reads through
  the session's `Reader`.

## D35. Reload compares content, and re-reads from the lowest change up

*Spec §4 ("Hot reload").*

Each file layer records every file its parse read *or looked for* (include candidates
included), with a hash of the content. `reload()` re-reads them through the session's
reader; any difference, appearance, or disappearance marks the layer changed. No clocks or
file-system metadata are involved, so it works the same over a socket-backed reader. The
lowest changed layer and every layer above it are re-parsed, because layers see the macros
of the layers below. That is per-layer, not strictly per-file, but correct. A reload is all
or nothing: a parse error returns a located error and the previous trees stay. `remove_layer`
re-reads the layers above for the same reason, so a removed layer's macros leave no trace.

## D36. Reload callbacks are per group

*Spec §4 ("Migrate or punt").*

`on_reload(group, rebuild, migrate = {})` fires only when the subtree at `group` changed
(compared structurally), which makes the spec's convention ("a group is the unit that gets
refreshed and notified together") operational. Without `migrate` the outcome is a punt and
`rebuild` runs: no code beyond the rebuild itself. A `migrate` returning `Reload::Migrated`
skips the rebuild. Layer pushes, pops and removals, reloads, and live edits all fire the same
callbacks, after tweaks have been rebound and their `on_change` callbacks run.

## D37. Tweak details

*Spec §4 (`Tweak<T>`).*

- The registry is an intrusive doubly linked list behind a spinlock (`std::atomic_flag`),
  and the global one is `constinit`, so registration works from any static initializer,
  in any order, without allocating (tested with the counting `operator new`). The parsed
  path and the `on_change` list are created on first use, because MSVC's debug library
  allocates even for an empty `std::vector` or `std::string`; CI's MSVC job caught that.
- A `Config` attaches to `ConfigOptions::tweaks` (the global registry by default) and
  rebinds every tweak on each change; a tweak registered later binds at once.
- `T` is stored in a `std::atomic<T>` only when that is always lock-free (`float`, `int`,
  small PODs). Anything else (`std::string`, `std::array<float, 3>`) is read with `get()`,
  valid until the next reload, under the single-threaded-mutation rule. A codegen test
  compiles a `Tweak<float>` read at `-O2` with GCC and Clang and checks the assembly: one
  load and no call, plus a GOT load under PIC.
- Declare tweaks at namespace scope. A function-local static adds a guard check per read.
- A value that does not convert keeps the default and is reported through
  `set_warning_handler` with a located error. An absent path is never reported: unbound is
  normal.
- Metadata from data wins (`range`, `step`, `desc`, `kind`, `group`), `note` is data-only,
  `kind` is inferred as `color` for 3 or 4 numbers ranged 0..1, and `group` defaults to the
  path without its last segment.
- Every `TweakMeta` member has its own initializer: clang 18's
  `-Wmissing-field-initializers` otherwise warns on the spec's own one-liner
  `{.range = {0, 10}, .step = 1, .desc = "Box width"}`.

## D38. freeze() marks the end of the initial load

*Spec §6 (`BAKER_SHIPPING`: "reload and layer mutation no-ops after initial load").*

"After initial load" needs a moment to happen at, so `Config::freeze()` is it, in every
build: afterwards reload, layer changes, and live edits are refused. It is useful outside
shipping too, for anything that wants the config immutable. Under `BAKER_SHIPPING`,
`reload()` is always inert, live edits and write-back are refused, and `dev_only` tweaks
ignore the data. `ConfigOptions::live_layers` is the spec's "explicitly enabled layer path":
it lets layers change after `freeze()`, for live-ops overlays in a shipped game.

## D39. M3 results

*Recorded 2026-10-11.*

- **Done-when criteria**, each a test: `examples/one_line_tweak` (built and run by CTest);
  the codegen check of a `Tweak<float>` read; a reload that rewrites a file on disk and
  observes the new value (an included file too, and a broken edit that changes nothing);
  pushing then removing a layer giving a structurally equal tree and every tweak's value
  back; `source()` naming layer, file, and line for values from several layers, a merged
  file, an overlay, and a live edit; a shipping-only test (CI's shipping job) that reload is
  inert and a `dev_only` tweak keeps its default; write-back producing a one-line diff with
  the note and comments intact, and refusing a macro-sourced value with its file and line.
- **Property test.** Every value in the corpus's layered config (`config_app.dta`, which
  `#include`s `macros.dta` and `#merge`s `config_default.dta`) is set live and written back:
  10 are written as exactly one changed line in the right file and read back; 4 are refused,
  each a macro (`TRUE`, `kDefaultVolume`, `kMaxPlayers`) named with file and line.
- **Fuzzing.** The parse fuzzer, now also checking edit-mode spans, ran 1.5M execs clean
  under ASan+UBSan.
- **Size.** `baker::data` is 4,002 counted lines, up 1,284 in M3. The largest parts are
  `config.cpp` 571 (write-back about 200; layers, reload, provenance, live edits the rest),
  `tweak.hpp`/`tweak.cpp` 347, `config.hpp` 125, and `merge.cpp` 82.

## D41. Spec amendment: telemetry stamps, personal and experiment layers, snapshots, readiness

*Amends spec §4, §10 (new M3b; M9 and M10 changed). Requested by the project owner,
2026-10-11.*

Four additions, folded into the spec text and the milestone table:

1. **Reload telemetry** is split out of M10's loop telemetry. The per-stage stamps (detect,
   parse, merge, bind, notify), `set_clock`, `note_saved`, `mark_visible`, and
   `reload_stats()` move to **M3b**, because they instrument code that exists now. M10
   keeps the aggregation (`loop_stats()`: rolling medians, worst cases, change-failure
   counts) and the edit journal.
2. **Personal and experiment layers** (`push_local_layer`, `toggle_layer` /
   `set_layer_enabled`, `diff`) go in **M3b**.
3. **Snapshot and restore** go in **M3b**.
4. **The readiness run** becomes part of `examples/harness-imgui` in **M9**, with a
   done-when that CI runs it headless.

M3b comes before M4 because all three Config features build on M3 while it is fresh, and
M4 onward does not touch them. Choices made while specifying, where the request left room:

- **The library never learns the user name itself.** `ConfigOptions::user` is supplied by
  the host, consistent with owning no I/O or environment access. "Auto-loaded" means one
  call (`push_local_layer(dir)`) whose missing file is an empty layer that `reload()` picks
  up later. Ignoring `local.*.dta` is a repository-template and cookbook convention; the
  library cannot enforce "never checked in".
- **A disabled layer stays in the stack** (same position, same trees, same source maps),
  so re-enabling is instant and exact. It is skipped by provenance and by write-back's
  supplier search, so `source()` and `write_back()` describe what is actually in effect.
- **`diff` compares the two layers' own trees**, not merged results with and without each.
  That is what "the values two layers disagree on" names, and it works for disabled layers.
- **The clock stays the host's** (spec §4): without `set_clock`, stages are not stamped.
- **Snapshots serialize to DTA** with file layers' trees embedded, so a QA repro saved next
  to an input recording reproduces the values even after the data files change. In
  memory, a snapshot shares trees by reference and costs nothing to take.
- **Toggling and restoring are layer changes**: refused after `freeze()` unless
  `live_layers`, and every one fires the reload callbacks and records a telemetry entry.

The request mentions "the two Baker-shaped rows of the environment slice". That term is
not defined in the spec or the background documents. M9's done-when therefore names what
the run shows instead: edit-to-see time with Baker's share measured, and a tuned value
written back as a one-line diff. If the slice is defined elsewhere, it should be added to
`dev/background/` and M9 should cite it.

## D42. M3b, as specified by the readiness brief (supersedes D41)

*Amends spec §1, §4, §10. Requested by the project owner, 2026-10-11, as a detailed brief
replacing the earlier request D41 recorded. The brief is kept as
`dev/background/m3b-environment-readiness.md`.*

A studio's readiness gate has four data-layer tests: edit-to-see time measured with
Baker's share visible; values tuned in play saved as minimal diffs; experiments that do not
block each other, with A/B comparison; and a return to an exact configuration state. M3b
exposes what Config already holds for each: reload stages, the layer stack, provenance,
and edit-mode spans. The spec now carries the brief's four changes: reload telemetry
(§4 "Reload telemetry"), personal, experiment, and scratch layers with `layer_effect`,
`diff`, and `promote`, snapshots, and the headless test `tests/readiness_loop.cpp` in M3b.
The three readiness panels for `harness-imgui` go in M9.

What changed from D41's version: `set_clock`/`note_saved`/`reload_stats()` became
`set_time_source`, `ReloadRequest::origin_ns`, and `last_reload()`/`each_reload()`, with six
stages instead of five and a default steady-clock source. `ConfigOptions::user` and
`push_local_layer` became a convention (`push_layer("local", ..., {.optional = true})`).
Snapshots no longer serialize to DTA in M3b (an open question below). M9's headless
`--readiness` run is replaced by the M3b test plus the three panels. `mark_visible` and
`loop_stats()` stay in M10.

The brief's decisions, recorded as asked:

1. **Timing uses an injectable `TimeSource`**, defaulting to `steady_clock`. That keeps
   "the library owns no clock" (the host can replace it) while working with no setup.
2. **Tool edits go to a reserved in-memory `scratch` layer** rather than mutating tweaks
   directly. M3's `"live"` layer (D34) is that layer; M3b renames it and adds toggling,
   `clear_scratch`, and the `set` fast path.
3. **Write-back of a scratch-sourced value targets the highest enabled non-scratch layer
   that supplies the path**, refining spec §1's refusal of overlay-sourced values. M3
   already does this for the live layer (D34).
4. **`write_back_to` and `promote` may insert entries, but only as the last child of an
   ancestor array literally present in the target file.** M3's `write_back_to` inserts
   inline before the closing bracket; M3b changes it to a new line indented like the
   previous sibling, and creates an optional layer's absent file.
5. **Every write-back first checks that the file is unchanged on disk since it was
   loaded.** M3 compares the full text held for edit mode, which is exact; M3b keeps that
   and records a content hash for snapshots, which do not hold the text.

A reconciliation with a decision already made:

- **Shipping and layer pushes.** "Layer mutation is inert under `BAKER_SHIPPING`" is read
  as D38 already defines it: layers can be pushed during the initial load (before
  `freeze()`), and `ConfigOptions::live_layers` remains the explicit live-ops path.
  Toggles, `set`, write-back, and `promote` are inert in shipping, as the brief says.

Open questions, raised before building (spec §11) and answered by the project owner:

- **`layer_effect`** re-merges without the layer on demand; it is measured on the corpus
  during M3b rather than maintained incrementally.
- **Reload history** is a runtime setting, `set_reload_history(n)`, default 256 records,
  allocated on the first record.
- **Snapshots stay in memory** in M3b; serializing them to `.dta` is deferred.
- **The `local` layer convention** goes in `docs/cookbook.md` and is used by the M9
  harness.
- **Scratch lookups are two-tier.** `get()` consults scratch before the merged tree, so
  `set()` stays allocation-free; `root()` is documented as not including scratch edits made
  since the last full merge.
- **The `#include`/`#merge` refusal covers insertion only**: write-back will not insert
  into an ancestor array that is not written in the target file, but still replaces a
  literal token wherever it lives, as M3 does.
- **`set` keeps its multi-value forms** (span and typed overloads) beside
  `set(path, Node)`.


## D43. M3b implementation notes and results

*Recorded 2026-10-11.* Choices made while building D42, where the brief left room:

- **"An existing scalar path" means one already in scratch.** The first `set` of a path
  creates its scratch entry and allocates; every later `set` of that scalar changes the
  entry in place and allocates nothing, which is the case a slider or console repeats.
  The fast path updates only the tweaks bound to that path (or to one of its elements),
  does not advance the epoch, and records no `ReloadRecord`; tool edits would flood the
  history otherwise.
- **The stages tile the change.** `end_ns` is the end of the last stage, not a further
  clock read, so `scan + read + parse + merge + bind + notify == end - start` and a
  dashboard can stack them. File reads happen inside the parser (includes are found while
  parsing), so `read_ns` is the time spent in the reader and `parse_ns` the rest.
- **Triggers.** `reload` by default (or the request's), `layer` for pushes, pops, removals,
  toggles, and `clear_scratch`, `restore`, and `write_back` for write-back and `promote`,
  which re-read the files they wrote and time that.
- **Callbacks on restore** follow D36: a group's callback fires once if its subtree differs
  from before the restore, and not at all if it does not.
- **Disabled layers** keep contributing their macros to the layers above, which were parsed
  with them; toggling re-merges trees and reads no files. Removing a layer still re-reads
  the layers above (D35).
- **Write-back reports.** `write_back` and `write_back_to` return a `WriteReport` or a
  single located refusal; `promote` returns every refusal in `WriteReport::refused` and
  writes nothing then. Written lines are read from the re-read layer, so they are exact even
  when several entries landed in one file.
- **Insertion** puts the entry on a new line indented like the previous sibling when the
  ancestor spans lines (after the rest of that sibling's line, so a trailing comment stays
  with it), on the same line when the ancestor is written on one line, and as a new top-level
  form at the end of the file for the root. The text is the pretty-printer's.
- **Creating an optional layer's file** needs its directory. The default writer creates
  missing parent directories (`mkdir` / `_mkdir`), the one place the library creates
  directories; it still uses no `std::filesystem` (D22). A host writer is unaffected.
- **Effect and diff values** of several nodes are an untagged array, `(1920 1080)`, and
  paths are dotted with quoting where needed, so `get<T>(entry.path)` takes them. `promote`
  accepts `scratch` as its source; nothing is ever written to scratch.
- **Snapshots** share every layer's trees, source maps, and recorded file contents, and copy
  scratch's arrays, which are small and change in place.
- **On-demand `layer_effect`** (D42) measured on the corpus stack (`config_app.dta` and its
  includes, plus a 200-entry experiment layer), Release, gcc 13: 41 µs for the base layer,
  65 µs for the experiment, 49 µs for `diff` between them. Tooling-fast; no incremental
  upkeep needed.

Results:

- Every acceptance item in the brief is a test (`tests/data/test_m3b.cpp`), as is the
  headless readiness loop (`tests/readiness_loop.cpp`). They include zero allocations for a
  repeated `set` and for tweak reads, and an equal allocation count for reloads with and
  without the history ring.
- **Matrix.** All twelve local configurations pass (gcc and clang at C++20 and C++23,
  libc++, data-only, ASan+UBSan, TSan, the plain reference-count build, shipping, and
  no-exceptions on gcc and clang). Two fixes were needed: helpers used only by non-shipping
  code are marked `[[maybe_unused]]`, for clang's `-Wunneeded-internal-declaration` and
  gcc's unused-function warning in the shipping build. MSVC is covered by CI. Its debug STL
  allocates more per container copy, so the snapshot test compares a 2-entry and a
  500-entry config instead of bounding the count.
- **Size.** `baker::data` is 4,747 counted lines (core 4,759), up 745 in M3b.

## D44. Functions and variables live in per-Context tables (supersedes D5)

*Spec §5, "Handler caching"; M4 plan Q1, answered 2026-10-11.*

Every symbol carries a dense 32-bit index (`Symbol::index()`), stored in padding
`SymbolEntry` already had, so symbols cost no more memory. Each Context keeps two tables
indexed by it:

- **Functions.** A flat array of function records. Resolving a command's head is a load of
  the symbol's index, a bounds check, and a load: 1.2 ns against 4.8 ns for a hash map
  (`bench/bench_call.cpp`).
- **Variables.** Value cells in pages of 1,024, allocated when a variable in that range is
  first used. Reading `$x` is the index, the page, and the cell: 7–8 ns through
  `try_eval`, almost all of it the call itself. A `VarRef` holds the cell's address.

D5's in-node cache is not built. It saved a lookup that now costs about a nanosecond, and
it had three costs this avoids:

- it modified the tree on first run, which conflicts with sharing trees between threads
  and with macros sharing arrays;
- a second Context would keep re-resolving the first one's cached handler;
- `diff`, `layer_effect` and structural equality would see a `Func` node where the file
  has a symbol.

Evaluation never modifies a tree, so separate Contexts can run the same trees at once.
The cost is memory proportional to the highest symbol index used, per Context: 8 bytes
per symbol for functions, and 16 KB per page of variables.

## D45. Typed lookups evaluate, in the thread's current Context

*Spec §5, "Evaluation semantics"; M4 plan Q2.*

`find_int`, `get<T>` and the other typed lookups evaluate a Command or Var value, as §5
says. `baker::data` stays independent of `baker::script` through one hook:
`detail::set_evaluator`, installed by the first Context constructed.

- **Only on the slow path.** A lookup converts the raw values first. Only if that fails,
  and some value is a Command or Var, does it evaluate them and convert again. Config
  lookups cost what they did. Only the values themselves are evaluated, not arrays nested
  inside them.
- **Raw reads stay raw.** `find`, `at`, `Convert<Node>` and `find<Node>` never evaluate.
- **Errors.** A value that evaluates to the wrong type is reported as what it evaluated
  to: `'name' is symbol, not int`. Without `baker::script`, the M2 message stands.
- **Which Context.** The calling thread's current Context:
  - the innermost `Context::Scope`;
  - else the Context running the current `try_eval`;
  - else the first Context created on the thread, which stays current until destroyed.

  With none, the lookup fails cleanly: "needs a current baker::Context on this thread".

Inside a native function, `Args::get<T>(i)` evaluates its argument; `args.raw(i)` does
not. A `Node` parameter is evaluated; `Raw<Node>` is the unevaluated one.

## D46. M4 scope: script functions and the built-in vocabulary

*Spec §10 M4, M5; M4 plan Q3 and Q4.*

- **Script functions.** `{func}`, `{override}`, and their `(status ...)` and `(doc ...)`
  metadata are built in M4 rather than M5, because M4's "a script stub replaced by a native
  registration" needs one. `{class}` and `{new}` stay in M5.
- **Built-ins.** Every Context registers a control set and a calculator core, through the
  same `func` as user code:
  - control: `if`, `set`, `do`, `func`, `override`;
  - arithmetic: `+ - * / %`;
  - comparison: `== != < <= > >=`;
  - logic: `and or not`.

  They are in `docs/script-reference.md`.
  - Ints stay ints and wrap on overflow (no undefined behavior). `/` always gives a float,
    and `%` by zero is an error.
  - `==` compares numbers by value (`1` equals `1.0`) and anything else by structure.
  - `and` and `or` stop at the first argument that decides the result.

## D47. M4 implementation notes and results

*Recorded 2026-10-11.* Choices made where the spec left room:

- **`Args` counts from 0 after the function name**, so `args.get<int>(0)` is the first
  argument. Error messages count from 1 ("argument 1 of 'not'").
- **Overload sets evaluate every argument once, then choose.** Choosing by runtime type
  needs the values, and evaluating twice would repeat side effects. So a function taking
  `Raw` parameters cannot be overloaded (a registration error). `Args` in an overload sees
  the evaluated values. A function with one signature passes its arguments through
  unevaluated, which keeps the common call path lazy and fast.
- **Ambiguity is checked at registration** as "same arity and same parameter types". This
  is stricter than real ambiguity, but resolution is first match, so nothing reachable is
  lost.
- **Unset variables are errors**, `$x is not set`, rather than reading as 0: silently
  using a default is what located errors exist to prevent (D25). `{do ($a) ...}` binds
  `$a` unset; `($a value)` binds a value. Bindings are sequential.
- **Script functions** evaluate their arguments in the caller's bindings, then bind the
  parameters, then run the body, which returns its last value.
- **Collisions** follow §5:
  - A native registration replaces a script definition, with a notice that compares the
    arities.
  - `{func}` over a native name is an error naming `{override}`.
  - `{override}` replaces the native, with a notice.

  Notices go to a sink, stderr by default (`set_notice_sink`).
- **Tiers.** `Tier` has Native and Script only. Macros are expanded by the reader before
  anything runs, so no function record is ever a macro.
- **Safety.** Deep recursion is a `Limit` error, not a stack overflow.
  - The limit is 1,000 nested calls, or `set_stack_budget` bytes of stack below the
    outermost call (default 256 KB), whichever comes first. A call count alone was not
    enough: MSVC debug frames overflowed Windows' 1 MB stack before 1,000 calls (CI caught
    it).
  - In the 256 KB budget, release builds nest about 440 calls and gcc debug builds about
    290.
  - An exception thrown by a native function comes back from `try_eval` as its error, and
    the dynamic scope is restored on every exit path.
- **Small frames.** The evaluator's frames nest once per script call, so they hold no
  error-message temporaries: errors are built in out-of-line cold functions, and a bound
  function's arguments are read into one shared result. That took `call()` from 720 bytes
  of stack to 128, and also made calls faster.
- **`check`** reads a Context's signatures and the `{func}` definitions in the trees it is
  given. It is a free function: the spec's "opt-in via a Config flag" waits for `#require`
  and shapes (M8b), where checking at load has a natural home.
  - It also checks `Raw<Var>` slots ({set x 1} is reported), because a literal there is
    knowably wrong.
  - Object dispatch, unknown methods and the one-way rule arrive with M5 and M8b.
- **Not yet.** Evaluating `[...]` property nodes and object commands (`{{nearest} hit}`)
  are errors until M5.
- **The reference** is `docs/script-reference.md`, generated from a default Context.
  - `tests/script/test_check.cpp` fails when it drifts.
  - Running the script tests with `BAKER_UPDATE_REFERENCE=1` rewrites it.

Results:

- **Done-when items.** Each is a test in `tests/script/`, and the calculator example
  (`examples/calculator`) runs under ctest:
  - `if` and `set` are table entries, and the evaluator source names no function;
  - the untaken branch of `if` is never evaluated;
  - the reference drift test;
  - `check` finds a wrong-arity call without evaluating;
  - a stub replaced by a native function runs unchanged call sites;
  - the demand report lists unresolved heads with every call site.

  Allocation tests show zero allocations for native calls, overload sets, variables,
  `if`, `do` and `set` after warm-up.
- **Benchmark** (`bench/bench_call.cpp`, Release, gcc 13, this container). All rows make
  zero allocations.

  | Call | Time |
  |---|---:|
  | `{add 1 2}`, 2 int args | **25.6 ns** (target 40) |
  | Overload set `{+ 1 2}` | 43 ns |
  | Promoted `{+ 1.5 2}` | 48 ns |
  | `{add $x 1}` | 32 ns |
  | `{if 1 2 3}` | 30 ns |
  | Script `{add1 1}` | 77 ns |
- **Matrix.** All twelve local configurations pass. One fix was needed: a converter used
  only by exception-only tests tripped clang's unused-variable warning in the
  no-exceptions build.
- **MSVC (CI).**
  - C4702 (unreachable code) flagged an `if constexpr` with no `else` in a header
    template.
  - The recursion test overflowed the stack in debug builds; see Safety.
- **Size.** `baker::data` is 4,807 counted lines (+48, the hook and the symbol index).
  `baker::script` is 1,396. The core total is 6,203 of 8,000, up 1,444 in M4, under the
  plan's 1,600–1,750 estimate. That leaves 1,797 lines for M5–M8 and M10's core
  instrumentation. As the plan said, this is likely to run out around M8, and each
  milestone will flag it.

## D49. Objects: table, handles, binding, and lifetime

*Spec §5 ("Objects"); M5 plan, Q1 answered 2026-10-11.*

- **Lifetime.**
  - `ctx.add(obj[, name])` adds an object.
  - `ObjectBase` (the base of every `Object<T>`) keeps its Context and handle, and its
    destructor removes it.
  - A Context destroyed first leaves its objects unregistered: they can join another.
  - A copy of an object is in no Context.
  - Objects created by `{new}` are owned by the Context and deleted with it or by
    `{delete}`.
- **Handles** (D4, D19).
  - A slot holds the object, its name, and a salt that starts at 1 and increments when the
    slot is freed, so a handle to a removed object resolves to nothing.
  - `try_resolve` / `try_get<T>` are the weak forms and return null. `get<T>` is the
    strong form: it throws "the Person object was removed", or "the object is a Hero, not
    a Person".
- **Names.**
  - A named object is found through a per-Context table indexed by `Symbol::index()`, like
    functions (D44).
  - Functions take precedence at dispatch.
  - Naming an object after a function, or after a live object, is refused.
- **Inheritance through the second template argument.** `Object<T, Base>` gives every
  object one `ObjectBase`, so a base type's method thunks can downcast from it safely.
  - `T`'s table starts as a copy of `Base`'s, so dispatch never walks a chain.
  - A method `T` binds replaces the inherited one of the same name.
  - `b.inherits<B>()`, the spec's spelling, is accepted and checked, but the template
    argument already did it.
- **No RTTI.**
  - Each type's `TypeRecord` is a function-local static, built thread-safely on first use
    from `T::bind`.
  - Its default name is `T`'s unqualified name, read from the compiler's signature of a
    template function (`__PRETTY_FUNCTION__` / `__FUNCSIG__`). `b.name()` overrides it.
  - `try_get<T>` compares records along the flattened ancestor list.
- **Methods reuse M4's binding.** A member function pointer, or a callable taking `T&`
  first, is wrapped into a function whose first parameter is the object, which takes no
  argument (`ParamKind::Implicit`, as `Context&` does). So methods get signature
  deduction, `Raw<T>`, optional and rest parameters, overloads, docs, and status.
- **Method tables** are static per type, sorted by symbol identity for binary search.
  Properties are a short list searched linearly.

## D50. Script handlers, `$this`, properties, and parameters

*Spec §5; the talk's `DataClass`; M5 plan Q2 and Q3.*

- **`{class Name (method ($params...) body...) (method body...) ...}`.**
  - If `Name` is a bound type, the handlers apply to its objects and to objects derived
    from it.
  - Otherwise it is a script class, for `{new}`.
  - Classes are matched to types by name when a command is sent, so a class may be defined
    before the type is first added.
  - Defining a class again replaces its handlers, as reloading a script would.
- **Dispatch order.**
  1. Script handlers, most derived type first. This lets data override or extend a C++
     type without a rebuild.
  2. Native methods.
  3. The methods every object has: `get`, `set`, `type`, `name`.

  A handler's arguments are evaluated in the caller's scope, then `$this` and the
  parameters are bound by the same dynamic scope as `do`.
- **Properties and parameters.**
  - `{obj get k}` and `{obj set k v}` reach a bound property first, then the object's loose
    parameters (the talk's "Perl dictionary"). Parameters are allocated on first `set`.
  - `[k]` reads `$this`'s; `[a b]` reads `b` from `a`, where `a` is an object or an array
    of tagged values.
  - `{set [k] v}` assigns one: `Raw<Var>` is now "a place", a variable or a property.
- **`{new Class [name] (param value)...}`** creates a script-class instance, or a
  default-constructible bound type, as `rec.create` allows.
- **`{delete obj}`** also accepts a bare name.
- **`[...]` at a file's top level is still a macro (D11).** A property expression must be
  inside a command or array.
- **Object commands evaluate slot 0** when it is a command or variable; a value that is
  not an object is an error.
- **Not in M5.**
  - Script classes do not derive from one another.
  - A redefinition of a class while one of its handlers runs is not guarded against.

## D51. M5 results

*Recorded 2026-10-11.*

- **Done-when items.** `tests/script/test_object.cpp` covers each of them:
  - the talk's `Person::grow` runs from script (`{bob grow 10}`), through the same dispatch
    from C++ (`ctx.call(bob, "grow", 1.5)`), and directly;
  - C++ calls a handler defined only in script (`ctx.call(bob, "miss")`);
  - script handlers take precedence over native methods.

  The tests also cover inheritance, stale handles and slot reuse, slot-0 evaluation,
  located errors naming type and method, parameters and property paths, script classes
  with `new`/`delete`, and a Context dying before its objects.
- **Allocations.** A native method call, `get`, and `set` allocate nothing after warm-up.
- **Tooling.**
  - The reference gains a Types section: methods with signatures and docs, properties,
    base types, attached script handlers, and script classes.
  - `check` checks the arity and literal types of methods sent to named objects and to
    objects the tree creates, and reports their unknown methods in the demand report as
    "'fly' on Person". `CheckReport::Demand` gains `on`.
- **Performance.** On this container, against the M4 build measured on the same machine:
  - `{add 1 2}` is 31 ns for both (target 40).
  - `{bob grow 0}`, a native method returning a float, takes 84 ns.
  - Two regressions were found and fixed:
    - routing every call through the method-capable `invoke_set` added about 65
      instructions, so the single-overload function path is inline again;
    - converting a float result to its shortest decimal took about 150 ns through
      `snprintf`. `float_to_decimal_double` now has an arithmetic fast path, which agreed
      with the text search on 2.9 million floats, and keeps the search as a fallback.
- **Matrix.** All twelve local configurations pass. ASan initially failed the recursion
  tests: its fake stack keeps address-taken locals on the heap, so measuring the stack
  budget (D47) from a local's address saw nonsense. The budget now reads the frame
  address (`__builtin_frame_address`, `_AddressOfReturnAddress` on MSVC).
- **Size.** The core is 7,142 lines, up 939 in M5: `baker::script`
  +917, `baker::data` +22. That is about 160 lines over the plan's estimate of 780. The
  overrun is mostly property paths, `{new}` for native types, and the reference and
  `check` additions.

## D52. The script call stack

*Spec §5 ("Debugging"); M6 plan, step 1. No open question bears on it.*

- **Frames.** `Impl::call` keeps a `CallFrame` (the command, a parent pointer) in the
  frame it already had for the depth count, and `Impl::top` points at the innermost one.
  That is two stores in and one out per call, with no allocation. `ctx.top_frame()` exposes
  the list read-only, for a debugger to walk.
- **Errors carry the stack.** `Error` gains `stack`, a vector of `StackEntry` (function,
  the object's name for a method, file, line), innermost first. It is filled once, on the
  error path only:
  - where the evaluator makes an error (`fail`);
  - where an error first passes a call (`locate`, which every propagating error already
    went through).

  An error that already has a stack keeps it as it unwinds further. A call that failed
  before it started (an unknown function, an arity error, too deep) is not on its own
  stack; its error is located at it.
- **Exceptions.** The plan was to catch `baker::Exception` around each native thunk.
  Measured, a `try` there added about 10 ns to every native call, so it is not done.
  Instead, `baker::data` has a stack-recorder hook (as it has an evaluator hook, D45), and
  the `Exception` constructor calls it. An exception thrown from a native function records
  the frames it is thrown through, at the throw, and costs nothing until then.
- **Rendering.**
  - `to_string(error)` stays one line.
  - `describe(error)` adds `  in {bob attack}  (boss.dta:4)` per frame.
  - `Exception::what()` and the default notice sink use `describe`.
  - `script_backtrace()` renders the live frames of `Context::current()`.
  - `ctx.backtrace()` returns them as `StackEntry`s.
- **Cost.** `{add 1 2}` went from 30 to 34 ns on this container (target 40). About half
  of that is the two stores and the restore, and half is the larger frame. A nested
  evaluation inside a native function shares the Context's list, so its error records the
  outer calls too.

## D53. M6: messages, statistics, and tracing answers

*M6 plan Q1–Q3, answered by the project owner 2026-10-11 after the `acton-review` lens
was written.*

- **Q1, messages.** `obj.handle(msg)` returns `Expected<Node>`, and an unhandled message
  is a `NotFound` error. `obj.handles<M>()` is a cheap check that allocates nothing.
  - **New:** `handle_all(Span<ObjectBase*>, msg)` broadcasts one message.
    It groups the objects by type, so the table search and the "is there a script
    override?" check happen once per type, not once per object ("where there is one,
    there are many"; no last-minute decisions).
- **Q2, statistics.** Non-shipping builds always count calls, with one increment beside
  the function record. Timing is off until `ctx.set_profiling(true)`. All of it compiles
  out under `BAKER_SHIPPING`.
- **Q3, tracing.** Compiled out under `BAKER_SHIPPING`. The API still compiles and does
  nothing.

M6's remaining steps (messages, statistics, tracing) wait for the hygiene work in D54–D56
(`dev/m5b-plan.md`), so they are built on the new API from the start.

## D54. No exceptions, and no `try_` prefix

*Deviates from spec §6 ("every throwing API has a non-throwing twin", `BAKER_NO_EXCEPTIONS`).
Decided by the project owner 2026-10-11.*

- **The throwing forms are removed.** Every fallible API returns `Expected<T>`. This
  removes:
  - `baker::Exception`;
  - `detail::raise`;
  - the `BAKER_EXCEPTIONS` and `BAKER_NO_EXCEPTIONS` switches and the CI job for them;
  - D52's stack-recorder hook, which existed only for exceptions.

  The library builds with exceptions disabled (`-fno-exceptions`, `/EHs-c-`) in every CI
  job. A game that uses exceptions elsewhere can still link it.
- **The `try_` prefix goes too.** With one form there is nothing to tell apart, and the
  one-line API reads better: `ctx.eval`, `ctx.func`, `ctx.add`, `arr.find<T>`, and so on.
  It is one mechanical rename across the API, tests, examples, and docs. `[[nodiscard]]`
  on every `Expected` keeps a failure from being dropped silently.
- **Native functions report failure by returning `Expected`,** as they already could. A
  C++ exception escaping a native function is now the host's bug; Baker does not catch
  it.
- **Why.** A console codebase builds with exceptions off. A library that offers throwing
  forms invites them into game code, and that is the entanglement the TD guards against
  (`acton-review`, "Why the line is held"). Having one form also halves the API.

## D55. Public headers are free of the standard library

*Deviates from spec §6's silence on the subject (it requires only no iostream). Decided by
the project owner 2026-10-11 (gap 11 of `acton-review`).*

- **Public headers may include:**
  - the language-support headers: `<cstddef>`, `<cstdint>`, `<type_traits>`, `<new>`,
    `<bit>`, `<atomic>`, `<initializer_list>`, `<compare>`, `<concepts>`, `<utility>`, and
    `<limits>`;
  - the header-only, non-allocating standard vocabulary types: `<string_view>`, `<span>`,
    and `<optional>`;
  - `<expected>` where D21 chose it.

  That rules out every container, `std::string`, `std::function`, `std::shared_ptr` and
  `unique_ptr`, `<memory>`, `<functional>`, `<algorithm>`, and `<tuple>`. (The owner first
  chose Baker-owned vocabulary types, then decided the same day that the std ones are fine:
  they do not allocate, and reimplementing them buys nothing.)
- **`Error` becomes a handle.** It is an owning pointer to an error record (code, message,
  location, path, stack) allocated through the allocator (D56) on the error path only.
  `Expected<Node>` shrinks from about 120 bytes to 24, which also closes gap 9.
- **Callbacks** are a function pointer plus `void*`, as `NoticeSink` already is. No
  `std::function`.
- **Inside `src/`,** containers go through one internal alias layer (`src/common/containers.hpp`)
  that maps to the STL by default, or to EASTL with `BAKER_USE_EASTL=ON`, always with
  Baker's allocator (D56). This follows the owner's rule: where reimplementing an STL
  class would otherwise be needed, at least allow EASTL instead
  (<https://github.com/electronicarts/EASTL>). Naked `std::` containers in `src/` are
  not allowed.
- **Checked in CI:** a test compiles each public header alone and fails if it reaches any
  standard header outside the allowed list. It checks the preprocessor's dependency
  output, not by eye. An EASTL job builds with `BAKER_USE_EASTL=ON`.
  EASTL is fetched for that job only and is not vendored.

## D56. Per-Context allocators, and an arena per load

*Gap 1 of `acton-review`. Decided by the project owner 2026-10-11.*

- **The interface** is a plain struct of function pointers:
  `struct Allocator { void* (*alloc)(void* user, size_t size, size_t align); void (*free)(void* user, void* p, size_t size); void* user; };`.
  No virtual calls, and no STL.
- **Who takes one.** Each `Context` and each `Config` takes one at construction. Every
  allocation it makes goes through it: tables, script state, error records, and the trees
  it loads. Process-wide state (the symbol table) uses a default allocator the host can
  set once, before first use. By default, every allocator is `operator new`.
- **Trees live in an arena per load.** Each load (a file, a `Config` layer, an `eval`
  string) allocates its tree from arena blocks taken from the owner's allocator, and the
  load frees them as a whole.
  - There is no per-array free and no refcount inside a tree. The tree has one owner,
    which also closes gap 5 and lines up with M8's load-in-place.
  - Arrays built after load (`set`, macro expansion, script-built values) go to the
    owner's scratch arena, which is collected at points the host chooses.
- **Open, for the plan:** how values that outlive their load (a Node held in a variable,
  a snapshot, D42) keep their tree alive. Candidates: a per-load refcount, with one count
  per load rather than per array, or an explicit copy into the scratch arena.

## D57. Hot and cold layout fixes wait for M8

*Gaps 2, 2b, and 3 of `acton-review`. Decided by the project owner 2026-10-11.*

The following are done together with the binary cache, while the tree layout is being
redesigned anyway:
- splitting method and function records into hot and cold parts;
- moving the thunk and callable pointer into the dispatch table;
- storing a run of contiguous tags beside a tree's children.

M8's plan carries them, along with cold-cache benchmark rows (a working set larger than
L2) to measure them.

## D58. Task frames come from a pool with a frame budget

*Gap 7 of `acton-review`, for the M7 plan. Decided by the project owner 2026-10-11.*

- M7's coroutine promise type defines `operator new`, which draws from a per-Scheduler
  pool of fixed-size blocks, taken from the Context's allocator (D56).
- The frame budget is the block size. A frame's size is known only when it is allocated,
  so an oversized frame fails at spawn: `get_return_object_on_allocation_failure` turns
  it into an error naming the task. It never falls back to the heap.
- The Scheduler steps tasks in a batch. Structural changes made during a step (`{new}`,
  `{delete}`, registration) are queued and applied at a named sync point.

## D59. M5b step 1 results: exceptions and `try_` removed

*Recorded 2026-10-11. Implements D54.*

- **What is gone:**
  - `Exception`, `detail::raise`, and every throwing form;
  - `BAKER_EXCEPTIONS` and `BAKER_NO_EXCEPTIONS`, and both "no exceptions" CI jobs;
  - D52's stack-recorder hook.

  Every target builds with `-fno-exceptions` (`/EHs-c-` with `_HAS_EXCEPTIONS=0` on MSVC):
  the library, tests, examples, tools, and benchmarks. doctest runs in its no-exceptions
  mode, so a failed `REQUIRE` ends the test binary.
- **What `try_` means now.** It marks only weak lookups, which return null or an empty
  optional and build no error:
  - `Node::try_int`/`try_float`/`try_sym`/`try_str`/`try_array`;
  - `Array::try_at`, `try_find(tag)`, and `try_get(path)`;
  - `Context::try_resolve` and `try_get<T>(object)`.

  Everything that returns `Expected` lost the prefix: `read_file`, `eval`, `func`, `add`,
  `call`, `find<T>`, `find_float`, `get<T>`, `push_layer`, `reload`, `set`, `write_back`,
  and the rest.
- **Strong accessors return `Expected`.** `Node::as_int()` and the other `as_X()` and
  `as<T>()` accessors return `Expected<X>`, with the same located message as before.
  `as_array()` returns `Expected<const Array*>`. `Context::get<T>(object)` returns
  `Expected<T*>`. `Array::at(i)` and the reference-returning `Array::find(tag)` and
  `get(path)` are gone: `try_at`, `try_find`, and `try_get` cover them.
- **Renamed internally:** the private `Context::add(Symbol, Overload)` became
  `add_overload`, so `add` is only the public object form.
- **Tests.** About 700 lines of tests were written against the throwing forms. They were
  converted, not dropped:
  - `tests/support/ok.hpp` adds `ok(expected)`, which returns the value or fails the test
    with `describe(error)`, script stack included;
  - assertion counts match the previous build within the merged duplicates (673 against
    674 script assertions, and 75,959 against 75,963 data assertions).

  Five `CHECK_THROWS` checks would have compiled to nothing without exceptions. They now
  check the returned error.
- **A latent issue surfaced.** One test called `set` and `write_back` in the shipping
  build, where both are refused. The throwing form had hidden it. The test now expects
  the refusal under `BAKER_SHIPPING`.
- **Performance, on this container:**
  - `{add 1 2}` is 32–34 ns, unchanged (target 40, zero allocations).
  - **`-fno-exceptions` itself slows lookup.** HEAD's own benchmark, built with
    `BAKER_NO_EXCEPTIONS=ON`, reads `try_find_float` on a 20-child array at about 17 ns
    on average and 29 ns for the last key. With exceptions on, the same build reads 17 and
    24 ns. The new library matches the no-exceptions numbers exactly (17.3 and 28.9 ns
    with that benchmark file). The cause was not investigated: D57's M8 layout work
    rewrites this path.
  - **The rewritten `bench_lookup.cpp` reads about 3 ns slower than HEAD's file** against
    the same library (20–21 ns average, 31–32 ns last), because of inlining in the
    benchmark's own translation unit, not the library.
  - The §7 target (≤ 25 ns, read as the average) is met either way. The last-key row
    missed 25 ns at HEAD too.
- **Size.** The core is 6,933 lines, down 329 (D54 estimated −150).

## D60. M5b step 2 results: public headers without the standard library

*Recorded 2026-10-11. Implements D55, except for its allocator-related parts (step 3).*

- **The rule holds and is enforced.**
  - Public headers reach only D55's allowed headers. `tools/check_headers.py` (CTest
    `baker_header_allowlist`) walks each header's include closure and fails on anything
    else.
  - A CMake object library compiles every public header on its own.
  - The count went 81 → 59 → 53 → 51 → 24 → 17 → 0 over sub-steps 2a–2f.
  - The allow-list also admits the trivial C headers `<cstdlib>`, `<cstring>`,
    `<cassert>`, and `<climits>`, and `<version>`.
- **The cost to a game file.** A translation unit that only reads a `Tweak<float>`
  preprocesses to 35,005 lines instead of 81,222 (the allowed headers alone are 31,434),
  and compiles at `-O2` in about 0.5 s instead of 1.35 s.
- **Opt-in interop headers.** Headers named `std_*.hpp` are exempt by name, and nothing
  else in Baker includes them:
  - `<baker/std_interop.hpp>` (data): `std::hash<Symbol>`, `Convert<>` for
    `std::string`/`vector`/`array`, `string_out()`, `to_string()` for nodes, arrays,
    paths, and stack entries, `to_dta()`, and `strings(List<Symbol>)`;
  - `<baker/std_script.hpp>` (script): `to_string(CheckReport)`, `reference(ctx)`, and
    `script_backtrace()` returning strings. It is separate so that `baker::data` never
    includes a script header.
- **New small types.** Each is a minimal piece of what the STL would provide, and each
  is tested:
  - `TextOut` (`text.hpp`): a function pointer and a context. All text Baker produces is
    written through it: `write(node)`, `write_dta`, `Path::write`, the check report, the
    reference, the backtrace, and file readers.
  - `Callback<Sig>` (`callback.hpp`): an owning, copyable callable for stored host code
    (`on_reload`, `on_change`, readers, writers, warnings). A capture-free lambda or a
    function is stored by pointer with no allocation.
  - `List<T>` (`list.hpp`): a fixed-size owning array for results (`layers()`,
    `unsaved()`, `layer_effect`, `diff`, `WriteReport`, `CheckReport`, `backtrace()`).
  - `detail::NodeBuffer`: 8 nodes inline, heap beyond; it backs `ValueList` and evaluated
    lookups.
  - `detail::Shared`: an intrusive refcounted holder for a function's callable. `get()` is
    one load, as `shared_ptr::get()` was.
- **API changes,** all mechanical for a caller:
  - `Error` is a handle with accessors (`e.message()`, `e.file()`, ...). `to_string(e)`
    and `describe(e)` return null-terminated views cached in the error. `Expected<Node>`
    is 24 bytes.
  - `LoadSession` is opaque: `add_include_dir()` and `autorun()`. Readers have the
    signature `bool(std::string_view path, TextOut out)`.
  - `SourceMap::spans()` and `text()` return `std::optional` views.
  - `Path` holds up to 16 segments inline; deeper is invalid, and an invalid path keeps
    the first 64 characters of its text. `to_string(path)` moves to interop.
  - `Source::layer`, layer names in results, and the paths in `LayerEffectEntry`/
    `DiffEntry` are `Symbol`s.
  - `TweakBase::values(ValueList&)` fills instead of returning a vector.
  - `ObjectBase::type_name()` replaces reading the type record. `TypeRecord` is defined
    only in `src/`, and `Binder` reaches it through out-of-line functions.
  - Parameter descriptions are `static constexpr` tables, and a signature's types are a
    `TypeList` rather than a `std::tuple`.
  - `script_backtrace(TextOut)` allocates nothing: line numbers are formatted on the
    stack.
- **Performance, on this container:**
  - `{add 1 2}` 33–34 ns, `{add1 1}` 108–112 ns, and `{bob grow 0}` 86–89 ns; all
    unchanged, with zero allocations.
  - `find_float` on 20 children: 19–20 ns average.
  - Parsing a path string in `get<T>("...")` dropped from about 200 ns to 147 ns,
    because `Path` no longer allocates.
  - 2c's apparent 3–4 ns slowdown of prebuilt-path lookups disappeared in 2d with no
    related change, so it was code layout, not `Path`.
- **Process.** Two slips were caught after a commit, and the local matrix gained
  configurations so neither recurs:
  - shipping-only test code broke in 2a;
  - a GCC `-O3` maybe-uninitialized false positive appeared in 2e.

  The matrix is now debug, release, C++23, shipping, ASan+UBSan, Clang, data-only, and
  plain refcounts.
- **Size.** The core is 7,633 lines, up 700 in step 2. The plan estimated +150, without
  counting the new small types, opaque implementations, or interop headers. With step 1's
  −329, M5b so far is +371 against the plan's +450 for all four steps. Steps 3–4 remain.

## D61. M5b step 3 design: who allocates from which allocator

*Recorded 2026-10-11, before step 3's code. Settles the handoff's open point (which
allocator the header types use) and the rules step 3 follows. Implements D55's alias layer
and the first half of D56.*

- **The rule.** What an owner keeps comes from the owner's allocator. What it hands back,
  and what has no owner, comes from the process-wide default allocator.
  - **The owner's allocator** (`Context(alloc)`, `Config(options, alloc)`): the `Impl`
    itself, every table and record it keeps (functions, variable pages, object slots,
    classes; layers, sources, edits, tweak bindings), and their containers.
  - **The default allocator:**
    - the header types `List`, `Callback`, `detail::NodeBuffer`, and `detail::Shared`;
    - `Error` records;
    - snapshots and other results handed to the host;
    - temporaries that die before the call returns;
    - process-wide state: the symbol table, `TypeRecord`s, and the global tweak registry;
    - host-made objects with no owner: `LoadSession`, `SourceMap`, a `Tweak`'s side data;
    - trees (`Array`, `String`), until step 4 gives each load an arena.
- **Why the default allocator for the header types.** They are built where no owner is in
  reach: a `List` is returned, a `Callback` is made by the host before it is passed in, a
  `NodeBuffer` spills during evaluation. Asking for an owner would add a pointer to each
  and a choice at every copy (whose allocator does the copy use?). Results also outlive
  their owner: a host may keep a `List` or an `Error` after the `Context` is gone, so they
  must not depend on the owner's allocator living that long. The headers call two
  out-of-line functions, `detail::default_alloc` and `detail::default_free`, so they still
  include nothing new.
- **The interface** is D56's struct, in `<baker/allocator.hpp>`. An allocator must not
  return null. If one does, Baker aborts, as `operator new` failing did with exceptions
  off. `free` receives the size that was allocated.
- **The default allocator** is `operator new` unless the host calls
  `set_default_allocator()` before Baker first allocates. After that it returns false and
  changes nothing, because blocks already handed out must be freed where they came from.
- **Lifetime.** An owner's allocator must outlive the owner and anything copied out of it
  (a `ConfigSnapshot`). Copies keep their source's allocator, as both the STL and EASTL
  do, so no copy ever frees into the wrong heap.
- **Attribution is by table, not by every byte.** The owner passes its allocator to its
  tables and to the records it creates. A container that is built elsewhere and moved
  into a record (a temporary, a parsed name) keeps the allocator it was built with,
  usually the default. Plumbing the owner into every nested string would mean an
  allocator argument at every construction, for no change in what reaches the heap.
- **The alias layer** is `src/common/containers.hpp`. `Vec<T>`, `Str`, and `HashMap<K, V>`
  are the STL's by default, or EASTL's with `BAKER_USE_EASTL=ON`. Each holds a pointer to
  a Baker `Allocator`, which is the default allocator unless the owner passes its own.
  `Str` is a thin class over the backend string, because EASTL's string does not convert
  to `std::string_view`. Naked `std::` containers and `std::string` are gone from `src/`,
  along with `std::to_string`, `make_unique`/`make_shared`, and the `std_*.hpp` interop
  headers.
- **Tested** in its own test binary, whose `main` installs a counting default allocator
  before anything else runs. A `Context` and a `Config`, each given its own counting
  allocator, are built, loaded, evaluated, reloaded, and destroyed. Global `operator new`
  sees no allocation, each owner's allocator sees some, and each is balanced at the end.

## D62. M5b step 3 results: allocators and the container alias layer

*Recorded 2026-10-11. Implements D61, D55's alias layer, and D56's allocators. Arenas are
step 4.*

- **The API.**
  - `<baker/allocator.hpp>` has `Allocator`, `default_allocator()`, and
    `set_default_allocator()`, which returns false once Baker has allocated.
  - `Context(alloc)` and `Config(options, alloc)` each take one, defaulting to the
    default allocator.
  - `{new T}` objects come from the Context's allocator. A type record now carries a
    destroy function beside `create`, because only the type knows its size.
- **What moved off `operator new`:**
  - **Onto the owner's allocator:** the Context and Config `Impl`s and every table in
    them, function records, script classes, variable pages, `{new}` objects, snapshots,
    and each layer's shared session and source map.
  - **Onto the default allocator:**
    - `List`, `Callback`, `NodeBuffer`, `Shared`, and `Array`/`String` trees;
    - `Error` records, sessions, source maps, a `Tweak`'s side data, and loose object
      parameters;
    - the symbol table, whose blocks and slots are now raw default-allocator memory, and
      `TypeRecord`s.
- **The alias layer.** `src/common/containers.hpp` has `Vec`, `Str`, `HashMap`, `Own`
  (for `unique_ptr`), and `Rc` (for `shared_ptr`).
  - `src/` names no STL container, `std::string`, smart pointer, or `std::to_string`.
    It no longer includes the `std_*.hpp` interop headers; `detail::text_of`,
    `dta_of`, `str_out`, and `decimal` replace them inside.
  - `std::stable_sort` (`sort_for_lookup`) became a bottom-up merge sort, because its
    buffer comes from `operator new`.
  - EASTL needs pointer ranges, not `std::span` iterators, without its
    std-iterator-category switch. Four call sites changed.
- **EASTL.** `BAKER_USE_EASTL=ON` fetches EASTL 3.27.01 at a pinned commit with
  FetchContent. EASTL in turn fetches EABase. A host that already has an `EASTL` target
  uses its own. Neither is vendored; `THIRD_PARTY.md` lists them.
  - EASTL is private to the two libraries. Public headers are unchanged, so a host
    built either way sees the same API.
  - The STL and EASTL builds run the same assertions, with the same results (75,978 data,
    674 script, 11 allocator).
  - There is a CI job (`eastl`) and a local-matrix entry for it.
  - It is not built on MSVC in CI.
- **The test** is `baker_alloc_tests`. Its `main` installs a malloc default allocator
  before anything runs. In a separate file, because doctest's implementation brings in
  `<windows.h>`, whose `TextOut` macro renames `baker::TextOut`.
  - A Config pushes, reads, sets, snapshots, reloads, restores, and removes layers with a
    bound tweak. A Context registers a native, adds an object, defines a function and a
    class, runs `{new}` and `{delete}`, and fails a call.
  - In both, global `operator new` sees 0 allocations. The owner's allocator sees 14
    (Config) and 100 (Context), and is balanced after destruction.
- **Performance,** on this container, against `b60a411` built alongside. The hot paths
  allocate nothing, as before.

  Calls were measured at one sitting, three runs each, alternating builds:

  | Row | before | after |
  |---|---:|---:|
  | `{add 1 2}` | 31–32 ns | 31–35 ns |
  | `{+ 1 2}`, an overload set | 46–48 ns | 47–48 ns |
  | `{+ 1.5 2}`, promoted | 51–54 ns | 48–49 ns |
  | `{add $x 1}` | 35–38 ns | 35–36 ns |
  | `{add1 1}`, a script function | 70–72 ns | 71–74 ns |
  | `{bob grow 0}` | 53 ns | 53–56 ns |

  The lookup rows came from an earlier sitting:

  | Row | before | after |
  |---|---:|---:|
  | `find_float`, 20 children, avg | 10.6–12.1 ns | 11.5–13.4 ns |
  | `find_float`, last | 15–17 ns | 18–20 ns |
  | `try_find`, 50 children, linear | 14–15 ns | 19–21 ns |

  - **Cachegrind shows the same work per call:**
    - `{add 1 2}`: 360 instructions before and after;
    - `{add $x 1}`: 499 and 499;
    - `{add1 1}`: 991 and 990;
    - `{+ 1 2}`: 590 and 598;
    - `{+ 1.5 2}`: 769 and 774.
  - **One real regression was found and fixed.** With variable pages behind `Own<Page>`,
    GCC copied a cell's tag bytes with four byte stores instead of one. The load that
    followed stalled on store forwarding, and `{add $x 1}` lost 4–6 ns at the same
    instruction count. Pages are plain pointers again, and the code matches the old
    code.
  - **MSVC's CI found a second regression.** The overload-set path held its spill
    buffer in a `Vec<Node>`. MSVC's debug library allocates even for an empty
    `std::vector`, so every overload-set call allocated through the default allocator,
    and two zero-allocation tests failed. It is a stack array again, with a guard for the
    rare call of more than eight arguments. `NodeBuffer` would also have worked, but it
    cost 70 instructions a call. A `Vec` constructed on a hot path is a finding for this
    reason, even when it stays empty.
  - **The lookup rows are layout, not work.** `try_find` is inline in the benchmark's own
    file and unchanged. A separate driver linked against each library measures linear
    `try_find` on 50 children at 20 ns for both, with equal instruction counts and the
    same spacing between child arrays. This is the same code-layout effect D59 and D60
    saw.
  - The §7 targets hold: `{add 1 2}` ≤ 40 ns, and `find_float` ≤ 25 ns on average.
- **Size.** The core is 7,792 lines, up 159 in step 3 against a plan of +200.
- **Found on the way: `TextOut` collides with Win32.** `<windows.h>` defines `TextOut` as
  `TextOutA`/`TextOutW`. A Windows host that includes it before a Baker header calls
  functions that do not exist in the library, and fails to link. Step 2 introduced the
  name. Renaming it is a public API change, so it waits for the owner.

## D63. No compatibility layers; `TextOut` becomes `TextSink`

*Decided by the project owner 2026-10-11.*

- **The rule.** Breaking changes are allowed and encouraged. Baker keeps no
  backward-compatibility layers, deprecated aliases, or unused legacy code paths. An API
  change updates every caller in the repository and deletes the old form. `CLAUDE.md`
  states the rule for every session.
  - Script-level `Status::Deprecated` stays: it lets script authors mark their own
    functions, and is not a compatibility layer in Baker's API.
  - A search of the code found no other compatibility layer to remove.
- **`TextOut` is renamed `TextSink`** with no alias, which settles D62's open question.
  `<windows.h>` defines `TextOut` as a macro, so a Windows host that included it before a
  Baker header failed to link. `TextSink` matches `NoticeSink`. Functions that return
  one keep their names (`str_out`, `string_out`).

## D64. M5b step 4 design: one refcount per load

*Recorded 2026-10-11, before step 4's code. Answers D56's open point (how a value that
outlives its load keeps its tree alive), choosing D56's named fallback.*

- **Where sharing comes from.** Trees are not owned by one load today. Three kinds of
  holder share subtrees across loads, and each must keep working:
  - **trees built from trees:** a merged config tree reuses subtrees of every layer, and
    a macro body read by one file is spliced into the arrays of every later file in the
    session;
  - **holders of values:** a Context's variables and function bodies, a tweak's bound
    values, a snapshot's layers, a source map's keys;
  - **the host:** a `Ref<Array>` from `read_file` or `Config::root()`, or a `Node` from
    `eval`.

  So "a tree has one owner" (D56) does not describe the data. What can be true is that
  each array has one *allocation owner*, the load it was read in, which frees it with
  everything else of that load.
- **The owner is found from the array.** An `Array` or `String` header keeps 32 bits
  where its refcount was: the offset back to the start of its block. A block starts with
  a pointer to its arena, and an arena starts with its refcount. So retaining an array
  retains its arena, one more dependent load than today, usually in a line the block
  shares. Headers stay 24 and 8 bytes.
- **References inside a load are not counted.** A node stored in an arena does not count
  its own arena, which would never reach zero otherwise. A node that points into another
  arena counts it once per arena, not once per node: the arena keeps a short list of the
  arenas it depends on, released when it is freed. Freeing an arena runs no node
  destructors; it releases its dependencies and frees its blocks.
- **A one-off array is an arena of one.** `Array::make`, `make_from`, and `make_copy`
  without an arena build a solo block: its header, the array, and a count. A solo array
  owns its children as today: each child counts its target, and freeing the block
  releases them. Script-built values, `set` values, merge results, and host-built arrays
  are solo. That is one allocation per array, the same as now.
  - **This deviates from D56,** which put arrays built after load into an owner's scratch
    arena. A scratch arena only grows unless something copies its live values out, which
    is a collector. Solo blocks cost what arrays cost today, and nothing measured asks
    for more. Revisit if call statistics (M6) show script-built arrays in a profile.
- **Loads use arenas.** `read_string` and `read_file` build the whole tree, includes and
  macro bodies too, in one arena. Blocks grow from 4 KB, doubling to 1 MB, and an array
  larger than half a block gets a block of its own. The arena comes from the session's
  allocator, which a Config or Context sets to its own, so the alloc test (D61) now
  covers trees.
- **What changes for a caller.**
  - `Array::ref_count()` reports the owner's count. For a solo array that is the array's
    own count, as before.
  - `Array::set` on an arena array records a dependency if the new node points into
    another arena. The node it replaces stays alive until the arena is freed, because
    arena nodes are not counted.
  - Holding any node of a load holds the whole load. A Context that keeps one function
    defined by a large `eval` keeps that text's tree. That is the price of not counting
    per array, and the reason D56's per-array frees go away.
- **What a TD gets.** A parse makes one allocation per block rather than one per array,
  and teardown frees blocks without visiting nodes, closing gap 5's cost. Node copies
  outside a tree still touch a counter, the load's rather than the array's. Threads that
  copy nodes of one load all touch one line, where today they touch many. Most reads
  (`find`, `get`, tweaks) copy no node.
- **Measured before and after:** `bench_parse` (MB/s), the allocation count of a parse,
  teardown of a large tree, and the call rows, where an array-valued node is copied.

## D65. M5b step 4 results: an arena per load

*Recorded 2026-10-11. Implements D64. M5b is done, and `dev/m5b-plan.md` is deleted.*

- **What was built.**
  - **Owners.** An `Array` or `String` header keeps a 32-bit offset to its block where its
    count was. A block starts with its owner, and the owner holds the count. Headers stay
    24 and 8 bytes. `ref_count()` reports the owner's count.
  - **Solo blocks.** Arrays and strings built outside a load are solo blocks, an owner of
    one, from the default allocator. They own their children as before.
  - **Arenas.** `read_string`, `read_file`, includes, macro bodies, and `#merge` results
    build one arena per top-level read, from `LoadSession::allocator`. A Config and a
    Context set that to their own allocator.
    - A node stored in an arena counts nothing if it points into the same arena. If it
      points elsewhere, the arena counts that owner once.
    - Freeing releases those owners and frees the blocks, without visiting a node.
    - Until the load is returned, the arena's own count changes without atomics, because
      no other thread can see it.
    - `Array::set` on an arena array counts a foreign node's owner atomically.
  - `bench_parse` reports allocations and the time to free the tree. `bench_call` gains
    two rows that copy an array-valued variable.
- **Found on the way.** A `#merge` inside a load made solo arrays that pointed into the
  arena being built. The arena then adopted them, so each counted the other and neither
  was ever freed. ASan's leak check caught it. `#merge` now builds in the load's arena,
  and a test checks that a load with `#merge` has a count of 1.
- **Tests:**
  - `test_arena.cpp`:
    - a 4,001-object parse makes 18 allocations, and freeing its tree makes none;
    - a node outlives its load and holds all of it;
    - a macro body from an earlier load keeps that load alive after the session drops it;
    - `set` counts a foreign arena once;
    - `#merge` makes no self-dependency;
    - host-built arrays keep solo counts.
  - `baker_alloc_tests` checks that 50 reloads of a changing file keep the Config's live
    bytes flat, and that everything is freed after.
  - The alloc test (D61) now covers trees, which come from the owner's allocator: 19
    allocations for the Config scenario and 110 for the Context.
- **Performance,** against `d7feb82` built alongside, with the same benchmark files:

  | Row | before | after |
  |---|---:|---:|
  | parse, 4.2 MB | 110–122 MB/s | 127–129 MB/s |
  | allocations in that parse | 248,393 | 40 |
  | freeing that tree | 9.1–9.7 ms | < 0.01 ms |
  | `$loaded` (copy an array from a load) | 16.5–16.7 ns | 16.0–17.6 ns |
  | `$solo` (copy a host-built array) | 16.1–17.4 ns | 17.2–19.4 ns |
  | `{add 1 2}` | 27.6–31.4 ns | 26.8–28.8 ns |
  | `{add1 1}` | 66.5–69.6 ns | 64.9–65.3 ns |

  - The other call rows are unchanged within noise.
  - Copying an array-valued node now loads its block's owner pointer before the count.
    At most that costs about 1 ns, on the solo row.
  - Parse gained less than the allocation count suggests: lexing dominates, and glibc's
    malloc was fast for these small blocks. The memory a TD cares about, a few large
    blocks per load from the owner's allocator, is the real change.
- **Not done, by decision (D64):** arrays built after a load are solo, not in a scratch
  arena. The binary cache (M8) can load a whole tree into one arena block.
- **Size.** The core is 8,059 lines, up 267 in step 4 against a plan of +250. M5b as a
  whole is +797 against a plan of ~+450. Steps 2 and 3 added small types and the alias
  layer that the plan did not count (D60, D62).

## D66. M6 results: typed messages, call statistics, and the trace hook

*Recorded 2026-10-11. Implements spec §5's typed messages and debugging aids, with D53's
answers. The call stack was step 1 (D52). M6 is done, and `dev/m6-plan.md` is deleted.*

- **Typed messages.**
  - **What a message is.** An aggregate with `static constexpr auto name`.
    - Its fields are counted by a brace-initialization probe, at most 8; a ninth is a
      compile error.
    - They are read by structured binding.
    - Its identity is the address of `detail::message_key<M>`, an inline variable: no
      RTTI and no string compare. Across a DLL boundary on Windows each module would have
      its own address, so a host that sends messages across DLLs must define them in one.
  - **`b.on<M>(handler)`** records a typed entry and binds a method named `M::name` whose
    parameters are `M`'s fields, so `{bob hit 20}`, `check`, and the reference see an
    ordinary method. The reference marks it with the message type.
  - **`obj.handle(msg)`** returns `Expected<Node>` and follows D50's order:
    1. a script handler for the name, ruled out with one load from a per-Context bitmap of
       the names `{class}` handles;
    2. the typed entry, found by binary search over a few keys and called through one
       pointer, with no `Node` built;
    3. a method of that name, through the Context.

    Otherwise it returns a `NotFound` error naming the type and message. `handles<M>()`
    allocates nothing.
  - **Inheritance.** Entries are copied when a type's table is built, and a derived type's
    entry replaces its base's, for the C++ path and the script face alike.
  - **`handle_all(span, msg)`** looks the handler up once for each run of one type,
    without sorting or allocating. A span sorted by type pays one search per type, which
    is D53's "grouped by type" without a buffer. It skips objects that do not handle the
    message, returns how many did, and stops at the first error.
- **Call statistics.**
  - **What is counted.** Each function and each `{class}` handler keeps `calls`,
    `total_ns`, and `self_ns` in place. Native methods are not counted (their tables are
    shared between Contexts, D49).
  - **When.** Outside shipping, calls are always counted: one flag test and one increment
    per call, 4 instructions by cachegrind.
  - **Timing** waits for `set_profiling(true)` and reads a `TimeSource`, now in
    `<baker/clock.hpp>`. Self time subtracts what callees took.
  - **Reading.** `stats()` sorts by self time, then calls. `reset_stats()` clears the
    counters, and `hardening_candidates(threshold)` lists the script entries at or above
    the threshold. Reading allocates; counting and timing do not, which a test checks.
- **Tracing.** `trace(true)` reports each call to a sink on entry (with depth) and on exit
  (with its result or error). The default sink prints indented lines to stderr:
  ```
  {twice {add 1 2}}  (demo.dta:1)
    {add 1 2}  (demo.dta:1)
    -> 3
    {add $a $a}  (<eval>:1)
    -> 6
  -> 6
  ```
- **Shipping.** Counting, timing, and tracing are removed by `if constexpr`. `stats()` and
  `hardening_candidates()` are empty, and the switches do nothing; the tests check this
  in the shipping job.
- **Performance,** on this container, against `b4a8166` (messages, before statistics):

  | Row | before | after |
  |---|---:|---:|
  | `{add 1 2}` | 27.7–29.6 ns | 26.3–27.7 ns |
  | `{add1 1}` | 62.0–67.8 ns | 62.4–66.1 ns |
  | `{add 1 2}` with profiling on | – | 95–101 ns |
  | `{add 1 2}` tracing to an empty sink | – | 34–36 ns |
  | `bob.handle(HitMsg{1})` (target 15 ns, 0 allocations) | – | 8.2–9.3 ns |
  | `handle_all`, 64 objects | – | 424–437 ns (6.7 ns each) |
  | `ctx.call(bob, "grow", 1.5f)`, for comparison | – | 142–148 ns, 2 allocations |

  Two `steady_clock` reads cost about 70 ns here, which is why D53 put timing behind a
  switch.
- **Done-when criteria (spec §10):**
  - the message benchmark meets §7;
  - an error four frames deep renders its stack (D52's tests);
  - statistics add no allocations and compile out under shipping.
- **Size.** The core is 8,439 of 10,000 lines. M6 after step 1 added about 380 against
  the plan's ~390 for the same parts.

## D67. M7: tasks, first answers

*M7 plan (`dev/m7-plan.md`) Q1–Q7, answered by the project owner 2026-10-12.*

- **Q1, time.** `Scheduler::tick(dt)` advances a `double` in units the host chooses. There
  is one timeline per Scheduler; a game with game time and UI time makes two.
- **Q2, script variables.** A script task captures by value, when it is made, every bound
  `$variable` its body names, except globals. Each step re-binds them, and the task's own
  `{set}`s persist in its copy. This closes the original's open problem ("variable
  preservation", Appendix A) without explicit `(preserve ...)`.
- **Q3, the sync point.**
  - Deferred to the end of the tick (or `ctx.sync()`): spawning (a task starts at the next
    tick), `{delete}` and `remove`, and `cancel`, except a task cancelling itself.
  - Not deferred: `{new}` and registration.
  - This narrows D58's list, which also named `{new}` and registration: deferring `{new}`
    would stop a script from using an object it just made.
- **Q4, tasks and their object.** A task made with `$this` bound captures it, and is
  cancelled when that object is removed, as in the original.
- **Q5, waits.** `{wait cond}`, `{wait_for t}`, and `{wait_tick}` work only as a
  `thread_task`'s own top-level commands. The evaluator does not become resumable.
- **Q6, `interp_task`.** The spec's form: `{scheduler interp_task $var from to body...}`
  steps `$var` from `from` to `to` over `to - from` of the Scheduler's units, so `$frame`
  counts one per unit. A step runs `body` each tick with the value at that time, and the
  last step runs at exactly `to`. A decreasing range counts down over `from - to` units.
- **Q7, pool defaults.** A 4 KB frame budget by default, so debug builds (MSVC's
  especially) fit without tuning, at four times the memory per live task. Chunks of 64
  blocks, and no cap on live tasks unless `max_tasks` sets one. The first step still
  measures real frames on GCC, Clang, and MSVC and records the numbers.

## D68. M7 results: tasks

*Recorded 2026-10-12. Implements spec §5's tasks with D58's pool and D67's answers. M7 is
done, and `dev/m7-plan.md` is deleted.*

- **The C++ side** is `<baker/task.hpp>`: `Task`, `Scheduler`, `TaskHandle`, and the
  awaitables `delay(t)`, `until(predicate)`, and `next_tick()`.
  - **Frames come from the Scheduler's pool, never the heap.** The pool hands out blocks
    of the frame budget (4 KB by default), in chunks of 64 taken from the Context's
    allocator.
  - **Two guards make that a compile error.** A coroutine must take a `Scheduler&` or a
    `Context&` among its parameters, which a member coroutine's object does not hide.
    The promise's only constructor and its only `operator new` both require one, because
    Clang 18 falls back to the global `operator new` past the latter alone.
  - **Refusals.** A frame over the budget, or a spawn past `max_tasks`, is a `Limit` error
    naming the task and both sizes. A task made for another Scheduler is refused.
- **The Scheduler.**
  - **Waiting.** `tick(dt)` advances a `double` in the host's units. `delay` waiters sit
    in a heap keyed by wake time, `until` waiters are polled, and `next_tick` waiters are
    listed. A wake time within 1e-9 (relative) of now counts as due, so ten ticks of 0.1
    reach 1.0.
  - **Order.** A tick's batch runs by (wake time, spawn order). It is checked for order
    before it is sorted, because a batch of next-tick waiters usually comes back in
    order; sorting every tick cost 9 ns per task.
  - **Deferral.** A spawned task starts at the next tick, and a cancel made inside a tick
    waits for its end (D67).
  - **The default Scheduler** is made with the Context and added as the object
    `scheduler`. `Scheduler` is an `Object<Scheduler>`, so a host's extra Schedulers
    answer the same commands under their own names.
- **The script side.** `delay_task`, `interp_task` (the spec's form), and `thread_task`,
  with `{wait cond}`, `{wait_for t}`, and `{wait_tick}` as a thread's own commands. Each
  script task is a coroutine from the same pool.
  - **Captures.** Up to 16 bound variables are captured by value, kept in the frame, so
    making a task allocates nothing. Globals are left out.
  - **Steps** rebind the captures and keep the task's own `{set}`s. A task made with
    `$this` ends with that object.
  - **Errors** go to the notice sink with `{thread_task}` (or the kind) on the stack.
  - **Misplaced waits.** `{wait}` anywhere else is a `Refused` error.
- **The sync point (D67).** `{delete}` and `ctx.remove()` during any Scheduler's tick wait
  for the end of the tick. The outermost tick applies them, and `ctx.sync()` applies them
  on demand. Later tasks in the batch still reach the object. Destroying an object still
  removes it at once, because its memory is going away.
- **Deviation from the plan:** no per-body scan cache. Scanning a body for `$variables`
  takes part of the 230 ns that making a script task costs, and a cache keyed by array
  address would have to hold each array alive to stay correct. Revisit if call
  statistics show it.
- **Found on the way.**
  - `spawn` built its error prefix (`"task 'name'"`) on every call, which allocated for
    any named task. The script allocation test caught it; the prefix is now built only on
    error paths, and the C++ test now spawns named tasks.
  - A test meant to overflow the budget used an 8 KB local array that Clang's optimizer
    removed from the frame. The array is now written before a suspend and read after it.
- **Frames measured** (`SchedulerStats::largest_frame`), on GCC 13 release and debug and
  on Clang 18 debug alike:
  - a C++ task with a counter loop: 64 bytes;
  - a script task: 768 bytes, mostly its 16 capture slots.

  The 4 KB default leaves room for larger C++ tasks and for debug builds. MSVC's sizes are
  not measured: CI could not run (see below).
- **Performance,** on this container (`bench/bench_tasks.cpp`, new):

  | Row | Result | Target |
  |---|---:|---:|
  | `tick` with 10,000 tasks asleep, none due | 5–7 ns | < 100 ns |
  | resuming a task on `next_tick`, per task | 12.5–13 ns | ≤ 20 ns |
  | spawn and run to completion, per task | 26 ns, 0 allocations | 0 allocations |
  | a `thread_task` step: `{add 1 2}`, then `{wait_tick}` | 66–76 ns | – |
  | `{add 1 2}` evaluated directly, for comparison | 30–31 ns | – |
  | making a `delay_task` that captures two variables | 230 ns | – |

  The call rows (`{add 1 2}`, `{add1 1}`, `{bob grow 0}`, `handle(HitMsg)`) match `main`
  within noise, so making the default Scheduler with every Context costs calls nothing.
- **Tests:**
  - `test_tasks.cpp` (C++) and `test_script_tasks.cpp` (script) cover timing, order,
    locals and captures across suspends, cancellation, the budget, `max_tasks`, `$this`,
    waits, errors, the sync point, and zero allocations once warm;
  - `baker_alloc_tests` runs C++ and script tasks on a Context with a counting allocator:
    no global `operator new`, and 154 allocations through its allocator, all freed.
- **CI.** From the M7a push on, every CI job failed within seconds without a runner
  (`runner_id` 0, no logs). That is an Actions account or service problem, not a build
  failure. MSVC, libc++, TSan, and the fuzzers have not run on M7. The local matrix
  (debug, release, C++23, shipping, ASan+UBSan, Clang, data-only, plain refcounts, EASTL)
  passed before every commit.
  - *Update, 2026-10-12:* the cause was the repository being private. Once it was made
    public, CI ran again. MSVC reported one warning, an unused pack parameter in
    `task_home` (C4100), fatal under `-WX`; `[[maybe_unused]]` fixed it (`6064270`). All
    16 jobs then passed.
- **Size.** The core is 9,126 of 10,000 lines, up 687 in M7 against the plan's ~530. The
  script side and its tests of the sync point took the difference. That leaves 874 lines
  for M8 (~400) and M10's core instrumentation; M8's plan must say what M10 gives up if it
  overruns, or ask to raise the budget.

## D70. M8: the binary cache, answers

*M8 plan (`dev/m8-plan.md`) Q1–Q4, answered by the project owner 2026-10-12, each as
recommended.*

- **Q1, D57's layout work.** Measure first.
  - Cold-cache rows (a working set larger than L2) come before any layout change.
  - The cache lays children beside their parent, which may cure gap 2b by itself; the
    tag run is built only if the cold rows still show child loads dominating.
  - The dispatch split (hot and cold records, the thunk in the table) is M8's last step,
    measured cold and warm.

  This narrows D57, which committed to all three.
- **Q2, staleness.**
  - What it checks: the header records every file the load read with a content hash,
    and the session's defines.
  - Who checks: `cache_fresh` and `read_cached`. Shipping trusts the cache.
- **Q3, writers.** A `baker_bake` tool (in `tools/`, outside the core) for build steps, and
  `read_cached`, which rewrites a stale cache in development.
- **Q4, Config.** `ConfigOptions::cache_dir`: outside edit mode, file layers load through
  `read_cached`, and reload rewrites the caches of changed files. Edit mode reads text.

## D71. M8.1: the cache writer and the in-place load

*Results of M8.1 (`dev/m8-plan.md` §1–2).* `include/baker/cache.hpp`: `write_cache` (to a
path or a `TextSink`), `read_cache` (a path, through a session), and `read_cache_bytes`.

- **The file is the arena block.** `Arena::create_holding` makes the arena, a block
  header, and the file one allocation. Each array's and string's block offset is written
  as `kBlockHeader` plus its offset in the file, so the loaded tree has the owner model of
  a parsed one (D64): one count, freed as one block, and `Array::set` on it adds
  dependencies as usual.
- **Layout.** A 72-byte header, then the arrays breadth first from the root (siblings
  together, so a lookup's child loads are adjacent), then the strings, then the symbol
  section: an 8-byte slot per symbol and the names. Arrays and strings the tree shares
  (macro expansions, D1) are written once and stay shared. The `aux` bits are written as
  zero.
- **Load.** Check the header, hash the file, intern each name into its slot, then one
  linear pass over the arrays: a node's offset becomes a pointer, and a symbol index (a
  symbol, a variable, an array's file) the slot's Symbol. Strings need no fixup. The
  slots live in the file, so the fixup pass needs no table: **one allocation**, against
  the spec's two (§7 counted one for the fixup pass).
- **Checks, and a deviation.** The pass checks every offset against its region, every
  symbol index against the count, and every node type. With the hash (a four-lane
  multiply-rotate checksum, about 8 GB/s), a damaged, truncated, or foreign file is an
  error. But a cache is build output, not input: a forged file with a valid hash can still
  point a node into the middle of another array. The parser's promise that nothing in a
  file can crash the reader holds for text, which comes from untrusted sources; the
  header comment says so.
- **Not in a cache:** the session's `#autorun` commands, which are not part of the tree.
  M8.2 decides whether `read_cached` keeps them.
- **An arena allocates nothing beyond itself.** Its list of dependencies was a `Vec`,
  which MSVC's debug library allocates even when empty (D62; CI caught the second
  allocation). It is now a raw array grown from the arena's allocator on the first
  dependency, so every load, text or cache, saves that allocation there.
- **Allocations on the path.** `read_cache(path, session)` opens the file from a stack
  copy of the path (a heap copy only beyond 511 bytes) and reads it unbuffered straight
  into the arena. A custom reader costs a temporary copy.
- **Tests.** Every corpus file, and every input the fuzz harness parses, loads from a
  cache structurally equal to its text load, with the same files, lines, heights, sorted
  flags, and sharing; damaged files fail with errors; the load is one allocation and the
  teardown none.

**Benchmarks** (`bench_cache`, release, this machine, best of 10; the generated text of
`bench_parse`, whose tree is about 4.3 bytes per byte of text):

| | 1.2 MB text, 5.3 MB tree | 4.2 MB text, 18.0 MB tree |
|---|---:|---:|
| text parse | 10.3 ms | 34.0 ms |
| `read_cache` from a file, warm symbols | **1.90 ms, 1 allocation** | 7.58 ms, 1 allocation |
| `read_cache_bytes`, warm symbols | 1.73 ms | 6.94 ms |
| `read_cache`, cold symbols (a fresh process) | 6.56 ms | 24.2 ms |
| freeing the tree | 0.001 ms | 0.001 ms |
| `write_cache` | 24.2 ms | 138 ms |

- §7's target, a 5 MB tree in ≤ 10 ms with ≤ 2 allocations, is met warm (1.9 ms) and in a
  fresh process (6.6 ms, which includes the process's first touch of its heap and the
  symbol table's growth).
- Of the 18 MB load, hashing is 2.6 ms and a copy of the file 1.8 ms (measured alone).
- `write_cache` is offline work (a hash map per array, string, and symbol) and not
  timed against a target; it matters for M8.2's `read_cached`, which writes after a parse.
- `bench_parse` and `bench_lookup` against the previous commit: unchanged within noise
  (parse 110–117 MB/s before, 114–119 after; lookup rows within ±1.5 ns).

## D72. M8.2: a cache load replays the session

*Answered by the project owner 2026-10-12, as recommended.* A text load can change its
`LoadSession` as well as return a tree: its `#define`, `#undef`, and macros stay for later
files, and its `#autorun` commands are collected. The cache records those effects
(defines and macros added or removed, and the autorun commands) and loading it applies
them, so a cache load leaves the session as the text load did.

## D73. M8.2: staleness, replay, `read_cached`, the `Cipher`, `baker_bake`

*Results of M8.2 (`dev/m8-plan.md` §3–4, D70, D72).*

- **Recording a load.** `LoadSession::record_for_cache`, when set, makes each top-level
  read record every file it read (path, size, content hash), every include candidate it
  looked for and missed, the defines and macros it began with, and where its `#autorun`
  commands start. Unset (the default), a read only clears two empty tables.
- **The record is an array in the blob.** `write_cache(root, path, &session)` builds one
  more array, `meta` (format in `cache.cpp`): `(files ...)`, `(before ...)`, and the
  load's effects, `(define ...)`, `(undefine ...)`, `(autorun ...)`. It is written beside
  the tree, so the writer, the fixup pass, and the checks needed nothing new, and a
  macro body the tree shares is written once. The header's four section fields became
  one offset; the header is 64 bytes.
- **`cache_fresh(cache, session)`** loads the cache and re-reads every recorded file
  through the session's reader: a changed file, or a missed one that now exists, makes it
  stale, as does any difference in the session's defines or macro bodies (compared by the
  hash of each body's text). A cache written without a recorded load is never fresh.
- **Replay (D72).** `read_cache` and `read_cache_bytes` apply the recorded effects to
  their session. A replayed macro body is an array of the cache's block, so the session
  keeps that block alive, as it keeps a text load's arena.
- **`read_cached(text, cache, session)`.** In development: the cache if it is fresh,
  otherwise the text, recorded, and a new cache written; failing to write it is not an
  error. Under `BAKER_SHIPPING`: the cache if it loads, else the text, and nothing is
  written. Reads go through the session's reader, but caches are written with `fopen`:
  a host with its own file system writes through `write_cache(root, TextSink, ...)`.
- **`Cipher`** (spec §9): two functions over the bytes after the header, in place, and a
  user pointer, set as `LoadSession::cipher`. The hash covers the enciphered bytes, so
  damage is found before deciphering; an enciphered cache read without a cipher is an
  error. No implementation ships; the header keeps the anecdote.
- **`baker_bake [-D NAME]... [-I DIR]... IN.dta OUT.datb`** (`tools/`, outside the core)
  writes a recorded cache; a ctest bakes a corpus file.
- **Not recorded:** the session's include directories and reader. A different directory
  list that finds a different file is caught only through the missed candidates the load
  recorded.

**Benchmarks** (`bench_cache`, release, this machine):

| | 1.2 MB text, 5.3 MB tree | 4.2 MB text, 18.0 MB tree |
|---|---:|---:|
| `read_cached`, fresh cache (load, re-hash the text) | **2.15 ms** | 8.46 ms |
| `cache_fresh` alone | 2.22 ms | 9.05 ms |
| `read_cached`, no cache (parse, record, write) | 41.6 ms | 164 ms |
| text parse alone | 9.6–12.5 ms | 33–38 ms |
| `read_cache`, cold symbols, three fresh processes | 5.5–5.8 ms | 19–27 ms |

- The cold row was one process per run, and one run in M8.2's first measurement read
  18 ms where the previous commit read 5.9; repeated, both read 5.8–6.1 ms. The bench now
  runs three processes.
- `write_cache` dominates a miss (about 26 ms of 41 for the 5 MB tree): hash maps of
  every array, string, and symbol. It runs once per changed file in development.
- `bench_parse` against the previous commit: 119–126 MB/s before and after (noise).

## D74. M8.3: Config's `cache_dir`

*Results of M8.3 (`dev/m8-plan.md` §5, D70 Q4).*

- **`ConfigOptions::cache_dir`** (copied by the Config): outside edit mode, each file
  layer loads through `<cache_dir>/<hash of its path, hex>.datb`. A fresh cache gives the
  tree and replays the layer's defines on the session the layers above see; otherwise the
  text is parsed, recorded, and a new cache written through the Config's writer
  (`set_writer`), so a host's own file system gets it too. A cache that cannot be written
  is not an error. Under `BAKER_SHIPPING` a layer trusts its cache, and writes none.
- **Reload needed no new code.** The layer's reader still records every file read, now
  except the cache itself: on a fresh cache, the freshness check's re-reads are the
  layer's dependencies; on a miss, the parse's. A changed file makes `reload()` re-read
  the layer through `read_cached`'s path, which finds the cache stale and rewrites it.
  The record lists the main file first (it was last), so a layer's `file` names it either
  way.
- **The directory must exist;** the Config does not create it.
- **Shipping gets its caches from a development build's Config:** a build step pushes the
  same layers, with the same paths and `cache_dir`, and the directory ships. `baker_bake`
  would bake each file alone, without the macros the layers below give it.
- **Edit mode reads text,** as before: write-back needs source maps.
- The freshness check behind a fresh cache moved into `detail::read_fresh_cache`, which
  `read_cached` and Config share, so neither loads a cache twice.

**Benchmarks** (`bench_cache`, release, `push_layer` of the generated file into a new
Config, best of 5):

| | 1.2 MB text, 5.3 MB tree | 4.2 MB text, 18.0 MB tree |
|---|---:|---:|
| layer from text | 30.2 ms | 492 ms |
| layer, `cache_dir`, fresh cache | **24.0 ms** | 329 ms |
| layer, `cache_dir`, no cache (parse, write, writer) | 82.8 ms | 690 ms |

- **What these show is Config's merge, not the cache.** The cache takes the parse out
  (about 10 ms of 30, and 160 ms of 490), but merging the layer into the Config dominates,
  and on this flat tree (11,000 and 37,000 top-level keys) it grows faster than linearly:
  about 22 ms, then about 320 ms, for 3.4 times the keys. That predates M8, and a game's
  config is rarely one flat table of 37,000 keys, but it is the next cost on this path.
  It is recorded here and goes to the owner rather than into M8.

## D75. Merge indexes large layers

*Answered by the project owner 2026-10-12 ("fix now", as recommended), after D74 found
Config's merge quadratic on flat layers; results here.*

- `merge_into` found each incoming key by scanning the existing ones: O(n²) for a flat
  layer of n keys. Past 32 incoming keys it now builds a table from each tag to its first
  existing child, once per call, and adds new keys as it appends them. Smaller merges, which
  is nearly every array of a real config, scan as before. The table is made only when
  used (an empty table allocates under MSVC's debug library, D62).
- A test merges 300 keys, duplicate tags included, at once (indexed) and 20 at a time
  (scanning), under both policies, and compares.

**Benchmarks** (`bench_cache`'s Config rows against the previous commit, release, best of 5):

| | before | after |
|---|---:|---:|
| 5.3 MB tree: layer from text | 30.4 ms | **13.1 ms** |
| 5.3 MB tree: layer, fresh cache | 24.4 ms | **6.7 ms** |
| 5.3 MB tree: layer, no cache (parse, write) | 101 ms | 55 ms |
| 18 MB tree: layer from text | 450 ms | **45 ms** |
| 18 MB tree: layer, fresh cache | 361 ms | 50 ms |
| 18 MB tree: layer, no cache | 683 ms | 275 ms |

- On the 18 MB tree a fresh cache (50 ms) is no faster than text (45 ms): its freshness
  check re-reads and hashes the 4.2 MB of text, and its 37,000-key merge into a table
  costs more than the cache saves. Shipping skips the check.
- `bench_parse`: 126 MB/s before and after (`#merge` takes the same path).

## D76. M8.4, step 1: cold lookup rows

*D57's measurement, as D70 (Q1) ordered it: cold rows before any layout change.*

`bench_lookup` gains cold rows: 50,000 objects of 20 tagged children (75.7 MB of tree),
visited in a shuffled order with a random key, from a text-loaded tree and from a
cache-loaded one (release, this machine, best of 7 runs of 2M calls):

| | warm (one object) | cold, text-loaded | cold, cache-loaded |
|---|---:|---:|---:|
| `find_float`, avg | 14.2 ns | 298–305 ns | 263–282 ns |

- **The cache's layout cures little:** 5–12% cold. A parse already allocates each array's
  children next to one another in its arena, so breadth-first order changes little.
- **Child loads dominate.** In a throwaway experiment over the same objects, reading only
  the parent's 20 nodes cost 56–81 ns, and the parent plus the one child a key names,
  23–25 ns (independent iterations overlap). The rest of `find_float`'s 260–300 ns is the
  linear scan loading each child's first node, one cache line per probe, to compare tags.
- **So the tag run is built (D70's condition holds):** each array keeps its children's
  tags beside its nodes, and the scan reads 4-byte keys from the parent's own memory. Its
  design note and results are the next entry.

## D77. M8.4, step 2: the tag run

*D70 (Q1) said to build it if the cold rows showed child loads dominating; D76 showed
they do. The owner chose its rule for re-tagged children, 2026-10-12, as recommended:
the same rule as sorted mode.*

- **Layout.** Each array is its 24-byte header, then a run of one 32-bit key per node
  (padded to 8), then its nodes. A key is 32 bits of the tag's Symbol pointer
  (`(p >> 3) | 1`), so making one loads nothing; 0 means the node is not an array with
  a symbol first. `try_find` scans the run and loads only the child a key matches, then
  confirms the child's tag, since two symbols can share a key. Misses are exact.
- **The run before the nodes, not after.** It was first placed after the nodes. That cut
  instructions and simulated misses but made the text-loaded cold row *slower* (325–393
  ns against 232–307): a lookup is a chain of dependent misses (header for `size_`, then
  the run, the node, the child), and a run after the nodes adds a link. Placed after the
  header, the run's address needs no load and shares the header's line. The price is
  that a node's address now depends on `size_`.
- **Keys from the Symbol's index, first tried,** cost a load from the symbol table per
  lookup: the 4-segment Path row went from 13.6 ns to 20 ns. Pointer-derived keys
  removed it.
- **A four-at-a-time scan, also tried,** halved the 200- and 1000-child scans but cost
  small arrays 3 ns and the cold rows 50 ns; the simple loop stays.
- **Kept by** `finish()` (every way of building an array: `make`, `make_from`,
  `make_copy`, a load's arena), `set()`, and `sort_for_lookup()`. A cache stores the run
  as its own symbol indexes, which the fixup pass turns into keys.
- **The rule (D77's question).** A child's tag is captured when it is placed. After a child
  is re-tagged in place, its parent's lookups may find it under neither tag until the
  parent sets it again. A parse, a merge, and a cache never re-tag in place; a test pins
  the rule.

**Benchmarks** (release, this machine, against the previous commit, two runs each):

| | before | after |
|---|---:|---:|
| `try_find`, 20 children, avg | 11.2–11.8 ns | **6.6–6.7 ns** |
| `find_float`, avg / last | 13.6 / 22.2–23.1 ns | **9.2–9.4 / 12.1–12.3 ns** |
| `find<float>`, avg | 13.0–13.2 ns | 10.7–11.1 ns |
| `find_float`, cold, text-loaded | 224–293 ns | **149–187 ns** |
| `find_float`, cold, cache-loaded | 262–280 ns | **138–154 ns** |
| `try_find`, 1000 children, linear | 367–392 ns | 292–313 ns |
| `get<int>(Path)`, 4 segments | 18.4–19.0 ns | 20.5–21.7 ns |
| `try_find`, 1000 children, sorted | 58–61 ns | 70–76 ns |
| tree size, 1.2 MB of text | 5.3 MB | 6.2 MB (+17%) |
| `read_cache`, that tree | 1.89 ms | 2.16–2.29 ms |

- **Where it costs, counted** with cachegrind in a small driver: a 4-segment path takes
  325 instructions (253 before) and a 1000-child sorted search 399 (360): computing a
  node's address from `size_` on each access, and a binary search is a chain of such
  accesses. Cold lookups take 140 instructions and 6.4 L1 read misses, against 183 and
  14.8.
- Parse speed is unchanged (123–125 MB/s), with 43 allocations instead of 40 (larger
  blocks fill sooner). `bench_call` and the Config rows are unchanged within noise.

## D78. M8.4, step 3: the dispatch split

*D57's last item, narrowed by D70 (Q1) to what measurement supports.*

- **Cold rows first.** `bench_call` gains two: one of 20,000 native functions, and one of
  2,000 named objects, each called in a shuffled order.
- **`Function`'s hot fields come first:** its name, then the single overload's thunk,
  callable, and arity, the overload count, and the call counters, about one cache line.
  The docs, status, overload list, and source location follow. A call with one overload
  reads only these; `refresh()` copies them from the overload list after each change (a
  script `{func}` and `add_overload`). An overload set still goes through the list.
- **Not in the name table, as D57 proposed.** Entries there would be indexed by every
  Symbol in the process (seven times the table's memory, and every Context pays it), and
  the counters a running call points at would move when the table grew. In the record,
  they cost the one load of the record, which a call made anyway.
- **Methods are not split.** The cold object row stays within about 22 ns of the warm one,
  and finding the object, not the method table, is most of it. Nothing measured asks for
  it; it waits for a workload that does.

**Measurements** (release, this machine). A small driver making 200,000 cold calls of
`{fN 1 2}`, counted with cachegrind, per call:

| | instructions | D1 misses |
|---|---:|---:|
| before the tag run (`675eb12`) | 323 | 8.00 |
| the tag run (D77, `e4b641e`) | 328 | 8.25 |
| the split (this step) | 331 | 6.74 |

Timed in the same driver, three runs each (best of 15 per run): 103–110 ns before the
tag run, 112–129 ns with it, 100–127 ns with the split. `bench_call`, against the tag
run's commit: cold natives 118–130 ns before, 103–117 ns after; cold objects and every
warm row unchanged within noise (`{add 1 2}` 31.0–32.9 ns).

- **A correction to D77:** the tag run costs a cold script call about 10 ns (larger
  command arrays, and a node address that waits on `size_`). D77's `bench_call` rows were
  all warm; this step's cold rows found it, and the split recovers most of it.

## D79. M8 results

*M8 (spec §10): binary cache: write, load, fixups, staleness detection, `Cipher` hook.
Done when the cache-load benchmark meets §7 and cache and text loads produce
structurally equal trees.*

- **§7, a 5 MB tree in ≤ 10 ms with ≤ 2 allocations: met.** With the tag run (D77) the
  generated tree for 1.2 MB of text is 6.2 MB. It loads warm in 2.3–2.5 ms with one
  allocation, and in a fresh process in 7.7 and 8.0 ms, with one run at 13.8 ms. That run
  was on a busier machine (parse read 110 MB/s, against 125 the same day). Scaled to
  5 MB, the fresh-process load is about 6–6.5 ms.
- **Structural equality: met.** Every corpus file and every input the fuzz harness parses
  round-trips through a cache with the same files, lines, heights, sorted flags, sharing,
  and tag runs (`test_cache.cpp`, `fuzz/parse_harness.cpp`).
- **Staleness, `Cipher`, and the rest.** Staleness is checked by content hashes and the
  defines (D73), a cache load replays its session effects (D72), and Config has
  `cache_dir` (D74). The `Cipher` hook is in, with no implementation shipped; the
  anecdote is in `cache.hpp`.
- **D57's layout work, measured first (D70):** cold rows for lookup and calls (D76, D78),
  the tag run (D77), and the dispatch split for functions (D78). Methods were not split:
  nothing measured asks for it.
- **Found on the way:** Config's merge was quadratic on flat layers (D75, fixed: an 18 MB
  layer from text in 45 ms, not 450), and the arena's empty `Vec` allocated under MSVC
  (D71).
- **The core** is 9,850 lines, against the plan's ~9,690.
  `baker_bake` is in `tools/`, outside the core.
- `dev/m8-plan.md` is deleted; its answers are D70 and D72.
- **Naming.** Commits called M8's steps M8a–M8d; this file calls them M8.1–M8.4, because
  the spec's milestone M8b is `baker::shape`, which is next.

## D80. M8b: shapes and packs, answers

*`dev/m8b-plan.md` Q1–Q4, answered by the project owner 2026-10-12, each as recommended.*

- **Q1, what a shape governs:** every array tagged with the shape's name, anywhere in the
  tree; `(at path)` in the declaration narrows it to arrays under a path.
- **Q2, "reported at load":** Config runs a validator after each merge (a callback
  baker::data defines and baker::shape provides), so pushes, reloads, and restores report
  violations, located, through the Config's warning sink. baker::data knows nothing of
  shapes.
- **Q3, the name:** what spec §1 calls a pack's *layer* is its **level**:
  `(pack name (level game))`, `session.set_pack_levels({"engine", "game", "task"})`. A
  Config's layers are its stack of files, and `Tier` already names a function's
  implementation. This deviates from the spec's wording.
- **Q4, the one-way rule's warnings:** macro uses, found while parsing, are warnings on
  the `LoadSession` (`session.warnings()`), which Config forwards to its warning sink;
  calls to a softer pack's function are a third list in `CheckReport`.

## D81. M8b, step 1: `#require`

*Results of `dev/m8b-plan.md` §1.*

- `#require path` resolves like `#include` and splices the file the first time a session
  sees it; afterwards, from any file and any later top-level read through that session,
  it is a no-op that does not read the file again. The set is the session's, copied with
  it. `#include` of a required file still splices it.
- Resolution stops at the first candidate path the session has required, before reading
  anything; otherwise the first candidate that exists is read and joins the set.
- **Caches (D72).** A recorded load's record gains `(required ...)`, the files required
  when it began, and `(require ...)`, the ones it required. A cache is stale for a session
  whose required set differs from the first (a `#require` would splice differently), and
  loading one adds the second to the session.
- **Tests:** a pack required from three included files is read once, and its macro serves
  all three (the plan's third criterion); later reads, copies, and fresh sessions; a
  missing file; a cache round trip and its staleness.
- `bench_parse`: 121–126 MB/s, unchanged. The core is 9,886 lines.

## D82. M8b, step 2: packs and the one-way rule for macros

*Results of `dev/m8b-plan.md` §2 (D80).*

- **Declaration.** A file whose first form is `(pack name (level L) (requires ...))` is a
  pack: the session records it (`packs()`, `pack_of(file)`; name, level, its rank among
  `set_pack_levels({...})`, file, requires) and the tree leaves the form out. Directives
  may come before it; a later `(pack ...)` is ordinary data. A pack without a level, or
  with one not in the session's list, is an error at load. Other children (`owners`,
  `for`, `stage`) are accepted and kept for M10.
- **Attribution.** Each macro and flag a pack's file defines is attributed to that pack
  (redefined outside a pack, it loses the attribution). Macros defined before the
  declaration belong to no pack.
- **The one-way rule, for macros.** Expanding, in a pack's file, a macro that a softer
  pack defined is a warning in `session.warnings()`, once per file and macro, with file
  and line. Softer using harder, and files that declare no pack, pass silently. Config
  forwards a layer's warnings to its warning handler.
- **Caches (D72).** A recorded load's record adds the session's pack levels (a cache is
  stale for other levels), the packs it declared, and the pack of each macro it defined;
  a cache load replays both, so later text loads still warn about a cached pack's macros.
- **Tests:** the plan's fourth criterion for macros (a game pack using a task pack's
  macro warns, once, located; task using engine does not), level errors, first-form only,
  cache replay and staleness, and Config's forwarding.
- `bench_parse`: 128–131 MB/s (121–126 before; noise). The core is 10,064 lines, about 70
  more than the plan's estimate for this part.

## D83. M8b, step 3: the one-way rule for calls

*Results of `dev/m8b-plan.md` §2, its last bullet (D80, Q4).*

- `check(tree, ctx, report, &session)` takes, optionally, the session that loaded the
  tree. With it, a call in a pack's file to a script function defined in a softer pack's
  file is a warning in the new `CheckReport::warnings`, once per pack and function, at the
  first call. The callee's file is its `{func}` in the checked tree, else the file the
  Context recorded when the function was defined. Native functions belong to no pack.
- `write(report)` prints warnings after errors, prefixed `warning: `.
- `script.hpp` includes `parse.hpp` for `LoadSession`.
- **Tests:** the plan's fourth criterion (a game-level pack calling a task-level function
  is warned, once, located; the task pack calling the engine pack is not), and the same
  for a function the Context already registered; nothing without the session or from a
  file that declares no pack.
- No hot path changes: `check` is a tool. The core is 10,095 lines.

## D84. M8b, step 4: shapes are declared in `(shapes ...)`

*Answered by the project owner 2026-10-12, as recommended; with the design note for
`baker::shape` (`dev/m8b-plan.md` §3, D80).*

- **The deviation.** Spec §6 writes `(shape boss_phase (field ...) ...)` at the top level.
  Config merges layers by tag, so every such form would be tagged `shape`, and a second
  layer's `(shape other ...)` would merge into the first's, its name overwriting
  `boss_phase` as a value. Shapes are declared instead in one container, each tagged by
  its own name:

  ```
  (shapes
    (boss_phase (at bosses * phases)
      (enter_at float (range 0 1) (kind percent) (desc "HP fraction that starts it"))
      (attacks  (list symbol))
      (cadence  float (range 0.2 5) (optional))))
  ```

  Layers merge it like any data: a later layer adds a shape, adds a field, or retunes one
  field's range.
- **The library.** `baker_shape` (`include/baker/shape.hpp`, `src/shape/`), namespace
  `baker::shape`, depends only on baker::data, built unless `BAKER_BUILD_SHAPE=OFF`, and
  counted apart from the core against spec §6's 600 lines.
  - `Set`: the shapes read from trees' `(shapes ...)`; a later declaration of a field
    replaces an earlier one. Malformed declarations are located errors.
  - A field: a name, a type (`int`, `float`, `bool`, `symbol`, `string`, `any`, `(list T)`,
    or a shape's name), `range`, `step`, `kind`, `desc`, `note`, and `optional`.
  - **What a shape governs (D80 Q1):** every array tagged with its name; `(at ...)` narrows
    it to those whose ancestors' tags, from the root, are the given ones (`*` matches any).
  - `check(tree, set, report)`: a field of the wrong type or out of range, or a required
    field missing, is an error; a field the shape does not declare is a warning (spec §6).
    Commands and variables are not checked: their values are unknown until run. Each
    finding names the file, line, and path.
  - Enumeration: `set.shapes()`, each shape with its fields and their metadata.
- **"At load" (D80 Q2).** Config gains `set_validator(...)`, called after every merge
  with the merged root and the warning handler; `baker::shape::validator()` returns one
  that reads the root's `(shapes ...)` and checks the root against them.

## D85. M8b, step 4: `baker::shape`

*Results of `dev/m8b-plan.md` §3 (D80, D84).*

- **The library** is `baker_shape` (`include/baker/shape.hpp`, `src/shape/shape.cpp`):
  400 lines, outside the core, which `tools/count_lines.py` now reports separately. It links
  baker::data only; the data-only build builds it too.
- **What D84 described, built**, with two settlements:
  - A field declared again (by `Set::add` of another tree) keeps the metadata the new
    declaration does not restate, as Config's merge of two layers would.
  - `bool` is what `Convert<bool>` reads: numbers, not the symbol `TRUE` (DTA defines
    `TRUE` as a macro for 1).
- **Matching by tag (D80 Q1) does not reach keyed children.** In `(bosses (dragon ...)
  (golem ...))` the children are tagged by their names, so no shape governs them; the
  data must write `(boss (name dragon) ...)`. Recorded as a limitation, for the owner to
  revisit if real data asks.
- **Config.** `cfg.set_validator(baker::shape::validator())` checks every merge: each
  push, pop, toggle, reload, and restore reports errors and warnings, located, through the
  warning handler. The load itself never fails on a shape.
- **Tests** (`tests/shape/`): corpus-style boss data and a patch layer loaded through
  Config. An out-of-range value and a missing field are reported with file, line, and
  path; an extra field warns. The patch retunes a range and declares the field, and one
  error remains (the plan's first two criteria). Also types, lists, nested and listed
  shapes, commands and `any` passing, malformed declarations, unknown shapes, enumeration
  with metadata, and copies.
- **Cost**, measured in a small driver: checking 50,000 instances (3.2 MB of text)
  takes 6.5 ms. Shapes cost nothing unless a validator is set or `check` is called; the
  Config change is one null test per merge.

## D86. M8b results

*M8b (spec §10): `baker::shape` (shape declarations, shape-aware `check`, the
enumeration API) and `#require`.*

- **1. A shape violation in corpus-style data is reported at load, with file and line:
  met.** Config's validator (D85) reports an out-of-range value at `bosses.dta:23` and a
  missing field at `bosses.dta:30`, each with its path, on the push that loads the file.
- **2. Extra fields warn without failing: met.** The golem's `taunts` is a warning, and
  the layer loads.
- **3. A pack required from three files defines its macros once: met** (D81): it is read
  once, and its macro serves all three.
- **4. A game-level pack referencing a task-level function warns: met** (D83), as does
  one expanding a task-level macro (D82).
- **Deviations:** *level* for the spec's pack *layer* (D80), and `(shapes (name ...))`
  for the spec's `(shape name ...)` (D84). Matching by tag does not reach keyed children
  (D85).
- **Sizes:** the core is 10,103 lines (the plan estimated about 10,060), and
  `baker::shape` 400 (outside the core).
- `dev/m8b-plan.md` is deleted; its answers are D80 and D84.

## D87. M9: the docs and examples, answers

*`dev/m9-plan.md` Q1–Q4, answered by the project owner 2026-10-12, each as recommended.*

- **Q1, `harness-imgui`:** Dear ImGui fetched at a pinned release (as EASTL is), GLFW and
  OpenGL 3 for the window, behind `BAKER_BUILD_HARNESS` (off by default). The panels are
  plain functions over a `Config`, `TweakRegistry`, and `Context`, so CI runs them
  headless: ImGui with no backend, a few frames, and assertions on what changed.
- **Q2, `remote-console`:** portable, with BSD sockets and a small Winsock shim, built and
  tested on every CI platform; the test connects over loopback, sends three commands, and
  checks the replies.
- **Q3, the README:** short. The pitch, the five-minute path to a working tweak, one
  paragraph per feature with links, the build table, and the measured numbers; the long
  feature list moves into `docs/language.md` and the cookbook.
- **Q4, doc tests:** the README's five-minute path is also a CTest program
  (`examples/quickstart`), and a script checks that the README's code block matches it
  line for line.

## D88. A tweak's value stops before its metadata

*Found writing `examples/harness-imgui` (M9); answered by the project owner 2026-10-12:
fix it in M9.*

- **The gap.** A tweak bound to every value after its tag, metadata included. A scalar
  read only the first, so `(width 2 (range 0 10))` worked, but a value of several
  numbers did not: `(tint 0.9 0.5 0.2 (range 0 1))` gave a `Tweak<std::array<float, 3>>`
  five values, which did not convert, so it warned and kept its default. The inference
  that a 3- or 4-number value ranged 0..1 is a color could never apply to a range written
  in the data.
- **The rule.** A tweak's value ends before the trailing arrays tagged with the keys a
  tweak reads as metadata: `range`, `step`, `desc`, `note`, `kind`, and `group`. Other
  tagged elements are the value's own, so a `Convert<T>` that reads tagged arrays reads
  as before. Write-back already took the untagged children as the value, so a live edit
  of such a tweak writes back its numbers and keeps the metadata.
- **Not changed:** `get<T>` on a path is data lookup, not a tweak, and still sees every
  value; `get<std::array<float, 3>>` of the tint above fails as before. Metadata in data is
  a tweak convention (spec §4), and a lookup cannot tell metadata from an element.
- **Cost:** none on a hot path. `TweakBase::bind` runs per tweak on each merge, and the
  check walks back over the value's trailing arrays only.
- **Tests:** a three-number tweak and a list with metadata in the data bind, infer
  `color`, and write back keeping the metadata; a trailing tagged element that is not
  metadata stays in the value. The harness's ball color keeps its range in the data.

## D89. M9 results

*M9 (spec §10): `README.md`, `docs/language.md`, `docs/cookbook.md`, and `examples/`,
with D87's answers. Done when a reader can go from zero to a working tweak in under five
minutes of reading, the cookbook's live-ops section covers environment boundaries,
version history, rollback, and personal and experiment layers, and the harness pushes a
personal `local` layer by the convention in spec §4.*

- **1. Zero to a working tweak in under five minutes of reading: met.** The README's
  path, from its first line to the edited value printing, is about 290 words of prose and
  40 lines of code and data: about a minute and a half of prose at 200 words a minute,
  and the code besides. `examples/quickstart` is that path as a program; its test copies
  the data, edits it, and presses Enter, and `tools/check_readme.py` fails if the
  README's blocks and the files differ by a line (D87 Q4).
- **2. The cookbook's live ops: met.** Environment boundaries (stacks by directory,
  `freeze()` and `live_layers`, shipping), version history (overlays as dated files under
  review, layer names as provenance, `snapshot()` beside a repro), rollback
  (`remove_layer`, and why it leaves no trace), tests before an overlay ships (shapes and
  `check`, in CI), and personal and experiment layers. `examples/live-ops` runs them in
  development and shipping builds alike.
- **3. The harness pushes `local/<user>.dta`: met.** `examples/harness-imgui` pushes it
  with `{.optional = true}`; "Keep for me" writes a value there, creating the file, and
  its headless test checks that.
- **What was built.**
  - `README.md`, short (D87 Q3): 203 lines, against 206 that stopped at M7.
  - `docs/language.md` (373 lines): data, the preprocessor, packs and levels, shapes,
    script, and errors, with D80, D84, D85, and D54 as built rather than as the spec
    wrote them. `docs/cookbook.md` (293 lines): its three sections, then tweaks in
    practice, reload callbacks, live ops, the cache in a build step, harness packs, a
    console over `eval`, and repro scripts.
  - Examples, each a CTest run against expected output: `quickstart`, `config`,
    `scripting`, `objects`, `tasks`, `live-ops`, and `remote-console`, beside
    `one_line_tweak` and `calculator`, which stay. The console is 89 lines of code over a
    52-line socket shim, tested over loopback on every CI platform, MSVC included (D87
    Q2).
  - `examples/harness-imgui` (D87 Q1): Dear ImGui v1.92.9b and GLFW 3.4 at pinned
    commits, behind `BAKER_BUILD_HARNESS`; Tweaks, Shapes, Console, Loop, Layers, and
    Snapshots panels, provenance on hover, write-back. CI builds it on Linux and MSVC and
    runs its panels headless. The local matrix gains a harness configuration.
- **A gap the docs exposed, fixed (D88):** a tweak of several numbers could not carry
  metadata in the data. The owner chose to fix it in M9; it is the milestone's only core
  change.
- **Not changed:** no benchmark row; the core changed only in `TweakBase::bind`, which
  runs per tweak on each merge. The core is 10,116 lines (10,103 before; D88),
  and `baker::shape` 400.
- `dev/m9-plan.md` is deleted; its answers are D87.

## D90. M10: harness instrumentation, answers

*`dev/m10-plan.md` Q1–Q5, answered by the project owner 2026-10-12.*

- **Q1, loop statistics' samples (as recommended):** a fixed table allocated once, up to
  32 files and 16 layers, each with its last 32 edit-to-see and reload times (about 10 KB
  per Config); the least recently changed file gives up its row. Only reloads that changed
  something feed it, because a host polling four times a second fills M3b's 256-record
  history with `Unchanged` records in about a minute (found in M9's harness).
- **Q2, journal values (as recommended):** inline, up to four nodes each for the old and
  new values, with the true count; about 160 bytes an entry in a ring allocated once, so
  `set`'s fast path stays allocation-free.
- **Q3, the repetition report: in baker::data,** not in `check` as the spec puts it and
  the plan recommended. `baker::find_repeats(trees, options, out)` needs no Context, so
  data-only projects have it; `check` calls it and reports the result in `CheckReport`.
- **Q4, owner findings (as recommended):** packs that declare `(owners ...)` with fewer
  than two names. A pack without the form is not reported.
- **Q5, shipping (as recommended, on reconsideration):** the runtime instrumentation
  (`mark_visible`, the statistics, the journal) compiles out, as the spec says. `check`,
  `find_repeats`, `write_json`, and the reference stay in every build, as `check` and the
  reference do now: they cost nothing unless called, and CI can run them against shipping
  defines. The owner first chose to compile the tools out too, then reconsidered the same
  day.

## D91. M10, step 1: pack harness metadata and `origin`

*Results of `dev/m10-plan.md` §3 and §4 (D90).*

- **Pack metadata.** `(owners ...)` and `(for ...)` list names, as strings or symbols;
  `(stage S)` is `genesis`, `custom`, `product`, or `commodity`, and anything else is a
  located error at load. `Pack` gains `owners`, `audience` (the `for` form; `for` is a C++
  keyword), and `stage`, empty when not declared.
- **`origin`, a settlement of the spec's "as a top-level form".** Spec §1 lets
  `(origin "economy.xlsx" (tool sheets-export))` appear anywhere at the top level, but
  `origin` is an ordinary tag in existing data (a spawn point's `(origin 0 0 0)`).
  As with packs (D82), it is a declaration only as the file's first form, or the first
  after its pack declaration, and only when its first value is a string; one per file.
  Anything else is data. The parser records it in the session (`origins()`,
  `origin_of(file)`) and leaves it out of the tree. An included file declares its own.
- **`Source`** gains `origin` and `tool` (24 to 40 bytes), filled from the session the
  supplying layer was read with, by `source()`, `layer_effect`, and `diff`. Every member
  now has an initializer, so `{layer, file, line}` still builds one.
- **Caches (D72).** A recorded load records each pack's metadata and the origins its files
  declared, and a cache load replays them. The format version goes from 1 to 2, so an old
  cache is stale (`read_cached` and Config re-read the text).
- **Tests:** metadata and its errors; origins first, after a pack, in an included file,
  without a tool, and the data that is not taken for one; a cache round trip; `source()`
  and `layer_effect` naming the origin of a value from an included generated file.
- **Benchmarks** (release, against `9dbcd38`, alternating runs): `bench_parse` 131–136
  MB/s before and after. `bench_cache`'s text parse overlaps (94–125 MB/s before, 107–121
  after). Its `read_cache` row read 2.29–2.48 ms before and 2.43–2.84 after, though
  `read_cache` runs none of the changed code. Counted with cachegrind, five loads of the
  6.2 MB tree take 80.78 M instructions and 1.01 M D1 misses in both builds, so the
  difference is timing noise.
- **Size:** the core is 10,250 lines (10,116 before; the plan estimated 130 for this step).

## D92. M10, step 2: loop statistics and `mark_visible`

*Results of `dev/m10-plan.md` §1 (D90 Q1).*

- **`ReloadRecord`** gains `layer` (the layer of the first changed file) and `visible_ns`,
  120 to 136 bytes.
- **`cfg.mark_visible()`** is inline: one load and a branch on a flag a reload sets when it
  changed something. With something waiting, it reads the clock once, stamps `visible_ns`
  on those records (if the ring still holds them), and rewrites their edit-to-see samples
  to run to now. Up to 8 changed reloads wait between frames; more keep the sample their
  reload's end gave them.
- **Edit-to-see is sampled when the reload ends** (`end_ns - origin_ns`) and rewritten by
  `mark_visible`, so a host that never calls it still gets the substrate's share, and one
  that does gets the whole loop. A reload without an origin has a reload time but no
  edit-to-see. This settles the plan's "else nothing".
- **The table** (D90 Q1): 32 file rows and 16 layer rows, each with its last 32
  edit-to-see and reload times, kept as 32-bit microseconds (saturating at about 71
  minutes) to stay near Q1's 10 KB: 48 rows of 296 bytes, 14 KB, allocated by the first
  reload that changes a file. A name keeps its row; a new one takes a free row or the least
  recently fed one in its half. Only reloads that changed a file feed it, failed ones
  included; unchanged and refused reloads count in the totals only.
- **`cfg.loop_stats()`** (tool path, allocates its result): the totals (reloads,
  unchanged, failures), and per row the reloads and failures since it got its row, and
  the median (the upper middle of an even count) and worst of each window, in
  nanoseconds. Rows are most recently changed first.
- **Shipping:** reload is inert, so nothing feeds the table; `mark_visible()` does nothing
  and `loop_stats()` is empty.
- **Tests** (`tests/data/test_m10.cpp`): edit-to-see per file and per layer, to the
  reload's end and then to `mark_visible`; no clock read when nothing waits; 100 polls
  change nothing; median and worst over four samples; a reload without an origin; a parse
  failure counted against its file, layer, and the total; a 33rd file taking the least
  recent row; no allocation in `mark_visible`.
- **Benchmarks** (`bench_cache`, two new rows, release, three alternating runs against
  `5f0dfad` with the same benchmark file): an unchanged reload of a small file, 1,782–1,892
  ns before and 1,448–1,811 ns after (noise; the added counting is a few increments).
  `mark_visible` with nothing waiting, 0.25–0.32 ns a call, against 0.15 ns for the empty
  loop before. `bench_parse` 152 and 150 MB/s.
- **Size:** the core is 10,434 lines (10,250 before; the plan estimated 160).

## D93. M10, step 3: the edit journal

*Results of `dev/m10-plan.md` §2 (D90 Q2).*

- **`JournalEntry`:** the path (as `unsaved()` names it), a time from the Config's time
  source, the old and new values (up to four nodes each, inline, with their true counts;
  `before_count` 0 for a path that had no value), the old value's `Source`, the fate, and
  for `Written` the file and line. `cfg.journal(fn)` visits them oldest first;
  `set_journal_history(n)` (default 256, 0 off) allocates the ring once.
- **What feeds it:** every live change through the Config: `set` (its fast path too),
  `Tweak::set`, `set_values`, and so the console and the harness's panels.
- **Fates.** `Superseded` when the path is edited again before it is saved; `Written` when
  `write_back`, `write_back_to`, or `promote` from scratch writes it (with the line);
  `Reverted` when `clear_scratch` drops it, or when `restore` leaves it out of scratch
  (the plan named only `clear_scratch`; a restore drops edits just as surely).
- **Without searching.** A path has at most one unsaved entry, the one its scratch entry
  holds, so a scratch entry keeps that entry's sequence number, and every fate is found in
  one step: superseding on every `set` never scans the ring. Entry *n* of the session sits
  in slot *n* mod the capacity while the ring holds it. Scratch entries now keep their
  path as an interned `Symbol`, made once when the entry is, so the fast path interns
  nothing.
- **Size:** an entry is 216 bytes (the plan estimated 160): eight 16-byte nodes, a 40-byte
  `Source` (D91 added `origin` and `tool`), and the rest; 55 KB for 256, allocated by the
  first edit.
- **Cost on `set`'s fast path** (`bench_cache`'s new row, a scalar already in scratch,
  release, three alternating runs against `623c29f`): 17.8–23.7 ns before, 51–65 ns after.
  Counted with callgrind, the first version wrote each slot through a temporary entry
  (about 400 more instructions a `set`); writing fields in place brought it to about 280.
  Timed in a small driver, the journal itself is 5–10 ns of it, and reading the default
  `steady_clock` about 40 ns on this machine. Kept: a live edit comes at most once a frame
  per control, the path's contract is that it allocates nothing (still tested: 100 edits,
  no allocation), and a host can give the Config a cheaper time source, such as a frame
  counter.
- **Shipping:** `set` is refused, so the journal stays empty.
- **Tests** (`tests/data/test_m10.cpp`): a tweak's edit with its old value and source;
  superseding through the fast path; written by `write_back`, `write_back_to`, and
  `promote`; reverted by `clear_scratch` and by `restore`; a six-node value; the ring
  wrapping, turned off, and allocation-free on the fast path. M3b's tests pass unchanged.
- **Size:** the core is 10,560 lines (10,434 before; the plan estimated 150).

## D94. M10, step 4: the repetition report and owner findings

*Results of `dev/m10-plan.md` §5 and §6 (D90 Q3, Q4).*

- **`baker::find_repeats(trees, options)`** (`<baker/repeats.hpp>`, baker::data, as Q3
  chose) returns a `List<Repeat>`: one occurrence as a node (`form`), its size in nodes
  counted recursively, and every site (file, line). The plan wrote it with an out
  parameter; a returned `List` is how Baker hands back results elsewhere. Options:
  `min_nodes` (6) and `min_repeats` (3; 0 turns it off).
- **How.** Each array is hashed once (memoized by address) from its nodes' types and
  values and its children's hashes; arrays, commands, and properties are told apart.
  Large enough subtrees are grouped by hash and split into classes with
  `structurally_equal`. An array reached twice (a macro's expansion) counts once.
  **Only the largest:** classes are taken largest first, and one whose every occurrence
  lies inside an array already taken is not reported; one that also appears on its own is
  reported with all its sites. **Stable:** repeats are ordered by first site (file, then
  line), then size, then text, and sites by file and line, so nothing depends on memory
  addresses.
- **`check` changes shape, a breaking change by the rules.** Repetition must see every
  file at once, but `check` took one tree per call. It gains
  `check(std::span<const Array* const> trees, ctx, report, options)`, and the trailing
  `const LoadSession* packs` becomes `CheckOptions{.packs, .repeats}`, in every form.
  Within one call, every tree's `{func}` definitions are collected before any call is
  checked. Every caller in the repository is updated (`{.packs = &session}`).
- **`CheckReport`** gains `repeats` (appended per call) and `findings`. **Owner findings**
  (Q4): with the session, each pack whose `(owners ...)` lists one name is a finding at the
  pack's file, once per report. The text form prints `repeat:` and `finding:` lines after
  the demand report.
- **Tests:** M10's fourth criterion (a subtree in three files, all three locations);
  twice is not enough; a difference in one value; only the largest; a macro counted once;
  commands apart from arrays; the same order on a second read; the fifth criterion (a
  one-owner pack reported, once, without being an error).
- **Cost** (a tool path; release, a small driver): the 1.2 MB benchmark text (a 6.2 MB
  tree) in 28.7 ms, about three times its parse; the corpus in 0.05 ms. No runtime path
  changed.
- **Size:** the core is 10,772 lines (10,560 before; the plan estimated 230 for these
  two parts).

## D95. M10, step 5: machine-readable check output, and the harness register

*Results of `dev/m10-plan.md` §7, and the reference's part of §3 and §4 (D90).*

- **`write_json(report, sink, &session)`**, and `to_json(report, &session)` in
  `<baker/std_script.hpp>`: one object, `"schema": "baker.check/1"`, then `errors`,
  `warnings`, `demand`, `repeats`, `findings`, and `packs`. Documented field by field in
  `docs/check-json.md`, with the versioning rule: fields are added only with a new minor
  version, removed or renamed only with a new major.
- **Stable across runs** (M10's sixth criterion): problems sorted by file, line, then
  message; demand by name, then class; sites by file and line; repeats in
  `find_repeats`' order; packs by name. One list entry per line, so a milestone's output
  diffs cleanly against the last. Absent text is `""`, not `null`, so every field always
  has one type. Errors carry their `ErrorCode`'s name and their path.
- **The packs come from the session**, as the plan said, since a `CheckReport` does not
  hold them; without one, `packs` is an empty list.
- **The reference as harness register** (reading-a-studio §7): `reference(ctx, out,
  &session)` and `write_reference(ctx, path, &session)` add a Packs table (level,
  requires, owners, audience, stage, file) and an Origins table (tool, source, file).
  Without a session the reference is unchanged, so `docs/script-reference.md` is too.
- **Tests:** a check over two files whose report has something in every section, written
  twice and compared byte for byte, then against `tests/script/check_expected.json`
  (regenerated with `BAKER_UPDATE_REFERENCE=1`, as the reference is); an empty report; the
  reference's Packs and Origins sections, and their absence without a session.
- **Cost:** tool paths only; nothing on a runtime path changed.
- **Size:** the core is 10,955 lines (10,772 before; the plan estimated 230 for the JSON
  writer and the reference's sections).

## D96. M10 results

*M10 (spec §10): harness instrumentation: loop statistics, the edit journal, pack harness
metadata, `origin` provenance, the repetition report, owner findings, and machine-readable
check output.*

- **1. `loop_stats()` reports the rolling median and worst edit-to-see per file and per
  layer, and counts a failed reload: met** (D92). Edit-to-see runs from the saved edit to
  the frame that shows it (`mark_visible`), or to the reload's end until then; a parse
  failure counts against its file, its layer, and the total; polling does not push edits
  out. The harness now measures it end to end: its Config's clock is the file system's, so
  a file's write time is the origin, and it calls `mark_visible()` after each swap.
- **2. `unsaved()` lists a tweaked-but-not-written-back value: met** (M3b, and D93's
  test). The edit journal around it records every live edit, its old and new values, the
  old value's source, and whether it was written, reverted, or superseded.
- **3. `source()` names a value's `origin` tool: met** (D91), for a value from an
  included generated file, and in `layer_effect` and `diff` too.
- **4. A subtree repeated in three files appears in the repetition report with all three
  locations: met** (D94).
- **5. A one-owner pack is reported: met** (D94), once per report, as a finding.
- **6. Check JSON output is schema-versioned and stable across runs: met** (D95):
  `baker.check/1`, documented in `docs/check-json.md`, and compared byte for byte across
  two runs and against a checked-in file.
- **7. All instrumentation adds no allocations on the hot path and compiles out under
  `BAKER_SHIPPING`: met.** Tweak reads and lookup are untouched (the codegen test still
  finds one load). `mark_visible()` is one branch and allocates nothing, and a fast-path
  `set` with the journal on allocates nothing, both tested; under `BAKER_SHIPPING` the
  statistics and journal are empty and `mark_visible()` does nothing, tested in the
  shipping build. The tools (`check`, `find_repeats`, JSON, the reference) stay in every
  build (D90 Q5) and cost nothing unless called. One cost is recorded rather than hidden:
  the journal's time stamp makes a fast-path `set` 51–65 ns against 18–24 (D93).
- **Size.** The core is 10,955 lines (10,116 before M10; the plan estimated about 11,000).
  `baker::shape` is 400, unchanged.
- **Deviations and settlements:** `origin` only as a file's leading declaration (D91);
  `check` takes a span of trees and `CheckOptions` (D94); `restore` reverts journal
  entries (D93); the repetition report in baker::data (D90 Q3).
- **The harness** (step 6): its Loop panel shows `loop_stats()` per layer and per file
  above the reload bars, and a Journal panel lists the session's edits with their fates;
  the headless test checks both.
- `dev/m10-plan.md` is deleted; its answers are D90. Every milestone of spec §10 is done.

## D97. A C++ object destroyed during a tick leaves its Context at once

*A use-after-free, found while planning gap 6 (D98).*

- **The bug.** D67 defers removals made during a Scheduler's tick to its sync point, so
  that tasks later in the same tick still reach an object a script `{delete}`s. But
  `ObjectBase`'s destructor called the same `Context::remove`, so a C++ object destroyed
  during a tick (by a C++ task, or a native function a script task called) left its slot
  pointing at freed memory, and the sync point then wrote into it (`ctx_ = nullptr`).
  ASan reports it as a heap-use-after-free in `Context::Impl::remove`.
- **The fix.** The destructor removes the object at once, even during a tick: a destroyed
  object cannot stay reachable, which is all the deferral was for. A removal deferred
  earlier in the same tick finds the slot gone (its salt changed) and skips it, as before.
  `Context::remove` of a living object still waits for the sync point.
- **Test** (`test_script_tasks.cpp`): an object with a loose parameter destroyed by a C++
  task mid-tick, and one removed then destroyed in the same tick. Without the fix the
  first fails under ASan as above.

## D98. Gap 6: loose parameters are the Context's

*Answered by the project owner 2026-10-13, as recommended: owned by the Context. Closes the
allocator half of acton-review gap 6.*

- **The gap.** An object's loose parameters (`{obj set mood happy}`) came from the default
  allocator (D62), the one per-object allocation that did not follow D61's rule that an
  owner passes its allocator. D62 chose that because parameters outlived the object's stay
  in its Context, and an object may outlive its Context's allocator.
- **The change.** Parameters are only ever read or written through the Context an object
  is in, so they are now the Context's: made on the first `set` from its allocator (the
  vector inside too), and freed when the object leaves it, by `remove`, by the object's
  destruction (D97), or by the Context's. A removed and re-added object starts with none.
  Nothing outlives the allocator it came from, and `ObjectBase` keeps its 32 bytes.
- **Docs:** `language.md` says parameters belong to the object's stay in its Context.
- **Tests** (`baker_alloc_tests`): setting parameters allocates through the Context's
  counting allocator; removing the object returns every byte; a re-added object has none;
  an object that outlives its Context leaves nothing to free. Against the previous code
  the test fails twice: the bytes stay after removal, and the parameter survives.
- **Benchmarks** (`bench_call`, release, three alternating runs against `8ebd447`): a
  native method, 49.96–50.40 ns before and 40.10–50.01 after; one of 2,000 objects, 51.8–68.2
  and 52.2–55.1; `handle` in a Context, 8.25–8.76 and 6.58–8.67. No change beyond noise:
  dispatch is untouched.
- **Gap 6** stays open for its other half, the vtable `type()` goes through.
- **Size:** the core is 10,963 lines (10,955 before).

## D99. A float result of zero skips the text search; cold rows for many types

*Found while measuring acton-review gaps 2m and 6, which D100 records.*

- **The bug.** A native function returning a float gives its shortest decimal
  (`float_to_decimal_double`, D51). The arithmetic fast path covered
  magnitudes from 1e-13 to 1e13, so zero, the most common float a game returns, fell to
  the `snprintf` search: about 1,300 instructions, two thirds of a cold method call. Zero
  (and -0, whose sign is kept) now returns at once. Subnormals and values outside the
  range still take the search.
- **Test** (`test_write`): 0 and -0 convert with their bit patterns.
- **New `bench_call` rows** (cold): 2,048 objects of 64 types, each with 32 methods
  (`{wN mK 0}`, a random method) or one (`{nN m0 0}`), called by script in a shuffled
  order, and `handle(HitMsg)` sent from C++ to the same objects. Each type has its own
  method table, thunks and vtable, so these rows find what 2,000 objects of one type
  (`{pN grow 0}`) keep warm. They return 0, which is how they found the bug.
- **Benchmarks** (release, three alternating runs against `3068879`, the same benchmark
  file): one method, 163–213 ns before, 104–114 after; 32 methods, 226–269 and 154–176;
  `{bob grow 0}` (returns 6.0, the fast path all along) and the other rows unchanged within
  noise. Per call in a cachegrind driver (200,000 cold calls): 1,917 instructions before,
  594 after, D1 misses unchanged (10.7).
- **Size:** the core is 10,963 lines.

## D100. Gaps 2m, 6 and 10 measured and closed

*Answered by the project owner 2026-10-13, all as recommended after measurement: accept
2m and 6, and accept 10 with the link flags documented. The acton-review table has no
open gap left.*

- **How.** `bench_call`'s cold rows for 64 types (D99), a cachegrind driver making 200,000
  cold calls on the same 2,048 objects, and a prototype of each alternative in a scratch
  worktree on top of D99. Both prototypes passed the test suite. Per call, instructions
  and D1 misses:

  | | script, 1 method | script, 32 methods | C++ `handle` |
  |---|---:|---:|---:|
  | now (D99) | 594 · 10.7 | 635 · 15.6 | 178 · 2.02 |
  | 2m: method names in their own array | 594 · 10.6 | 625 · 14.0 | 178 · 2.04 |
  | 6: a type pointer for `type()` | 553 · 9.8 | 594 · 14.9 | 152 · 1.70 |

  Timed, five alternating runs: 32 methods, 128–141 ns now and 123–180 with the names
  split; cold `handle`, 30–38 ns now and 25–27 with the type pointer.
- **2m, accepted.** A type with 32 methods costs a cold call about 5 more misses than a
  type with one; the 120-byte stride of the binary search is 1.6 of them, and the rest is
  the method's own entry and overload. The split saves those 1.6 and 9 instructions, which
  the timings cannot see. Reopen if a game's profile names `TypeRecord::method`.
- **6, accepted.** The vtable costs a cold message about 26 instructions and 5 ns (an
  indirect call, then `record()`'s guard). The prototype kept the virtual destructor (40
  bytes an object); doing it for real removes the vtable, so destruction goes through the
  `TypeRecord` and every derived type's constructors must set the pointer, a change to how
  every game object is declared, for 5 ns. Baker binds the game's objects, which often
  have vtables of their own.
- **10, accepted as a standing rule.** A minimal game (load, read, a tweak, a function, an
  object, `eval`; GCC 13, `-O2`, static libraries) links:

  | build | Baker code | tooling in it |
  |---|---:|---:|
  | release | 626.7 KB | 57.7 KB |
  | shipping | 580.2 KB | 41.5 KB |
  | release, function sections and `--gc-sections` | 440.7 KB | 4.8 KB |
  | shipping, the same | 407.1 KB | 4.8 KB |

  `check`, JSON, the reference and `find_repeats` link 0 bytes in every build: they are in
  `reference.o` (90.6 KB) and `repeats.o` (52.1 KB), which a game never references. What
  ships is in `config.o`: write-back and `promote` (22.9 KB in shipping), `diff` and
  `layer_effect` (12.9 KB), the journal (0.8 KB), all dropped by `--gc-sections`, and the
  source maps loading reaches (4.8 KB) stay. MSVC's release defaults drop unused
  functions already (`/O2` implies `/Gy`; `/OPT:REF` without `/DEBUG`). Splitting
  `config.cpp` (B) or a `baker::tools` library (C) would save a default-flags build about
  36 KB, and C would move 1,117 lines out of the core at the price of five `Config`
  members becoming free functions; neither changes a build with sections.
- **Docs:** the cookbook's "Linking a shipped game" gives the flags, checked with a
  CMake project that adds Baker as a subdirectory (409 KB of Baker code, shipping).
- **Gaps table:** 2m, 6 and 10 move to the closed list; gap 10's rule (a tool adds no
  field to a hot structure, and costs nothing unless called) moves to "Already aligned".

## D101. The real-corpus gate, run

*Spec §8 and M1, left open by D3 and D17. Answered by the project owner 2026-10-13: a lone
`#` is a symbol; Karaoke Revolution's older include syntax stays a failure; converted sets
are reported, outside the gate.*

- **The corpus.** `mariteaux/milo-script-library` at `85a4e5d7`, cloned read-only outside
  the repository (D3: nothing from it is committed): 32,009 `.dta` files from 36 games.
  Its README says most of them are not Harmonix's text. They are the shipped binary DTB
  turned back into text by community tools. Only a few sets are raw DTA with Harmonix's
  comments: Rock Band PS2 (the set spec §8 names), Guitar Hero II PS2 Deluxe and 360 DLC,
  and Karaoke Revolution Xbox.
- **`baker_parse_corpus --milo-paths`** reads the dump as its archives were laid out. The
  dump stores a `..` that climbs above an archive's root as a directory named `(..)`, so
  `rb1/ps2/config` including `../../../system/run/config/macros.dta` finds it under
  `rb1/ps2/(..)/(..)/`. Files the dump lacks (title updates hold only the files they
  changed) are read as empty and counted: 777 files include one of 2,263 such files. The
  run then measures the parser, not the dump. It takes 41 s.
- **One grammar change:** a lone `#` is the symbol `#` (`(# {fake_win 3})` binds a key in
  raw GH2 and in 339 converted files across 20 games). No directive has an empty name, so
  nothing is ambiguous; the writer still quotes it, `'#'`. Any other unknown `#name` stays
  an error.
- **The gate: raw DTA, 464 of 464** files parse and round-trip: RB1 PS2 304, GH2 PS2
  Deluxe 120, GH2 360 DLC 40.
- **Karaoke Revolution** (2004, three builds, 566 files): 387 parse. 172 use an older
  syntax, `#macros.dta` for include and `##kara.dta` for merge, which Baker does not take,
  and 7 have a string Harmonix never closed (`french_screens.dta:596`, `"...de la
  profession.)`).
- **Converted sets: 30,684 of 30,979** (99.05%). Every remaining failure comes from the
  conversion, and the parser stays strict rather than guess:
  - 99 RB4 song files close one array too many;
  - 78 locale files hold a symbol written bare that reads as a 20-digit integer;
  - 59 hold a symbol written bare that starts with `#` (`#$%&'...`, `#1`, `#00aa00`);
  - 42 Amplitude 2003 files hold a top-level `[1 0]`, which DTA text reads as a macro;
  - 17 RB4 and RB VR files hold strings with `"` inside, unescaped (`"...the "sexy cop dad
    from the '70s" in all of us."`), so the quotes no longer pair.
- **Tried and reverted:** letting a quote inside an atom belong to it, and closing a quoted
  symbol at the end of its line. Together they fixed 9 converted files, and they would
  hide a real stray quote in a studio's own data.
- **Whole corpus:** 31,535 of 32,009 (98.52%), no round-trip failures.
- **Parse speed** (`bench_parse`, three alternating runs against the previous commit):
  146.7, 155.6, 195.0 MB/s before; 148.0, 150.2, 196.3 after, 43 allocations each. The
  machine's speed drifted between runs, and each pair agrees within it.

## D102. `check` at load: validators by id, and `check_validator`

*Spec §5's "opt-in via a `Config` flag", left open since D42. Answered by the project owner
2026-10-13, as recommended.*

- **Several validators.** `Config::set_validator`, one slot that shapes took (D84), is
  replaced by `add_validator(v)`, which returns an id, and `remove_validator(id)`, as
  `on_reload` works. They run after every merge in the order they were added. Every
  caller changed.
- **`baker::check_validator(ctx, options)`** (baker::script) runs `check` over the merged
  root and sends its errors and one-way warnings to the Config's warning handler. The
  demand report, repeats, and one-owner findings are for tools, so it reports none of
  them and skips the repetition pass. The Config cannot call `check` itself, since
  baker::data does not depend on baker::script; the validator is how a flag reaches it,
  as `shape::validator()` already did for shapes. `ctx` and `options.packs` must outlive
  the Config's use of it.
- **Test** (`test_check`): a push of an overlay with a wrong call is reported at the push,
  located, next to another validator that runs first; a removed validator stops; a layer
  that fixes the call silences it, and toggling that layer off brings it back.
- **The harness** adds it beside the shape validator, so a wrong call typed into
  `default.dta` shows in the console at the next reload.
- **Spec §5's CI line**, "run in CI over the real-corpus test with Harmonix's built-ins
  stubbed by arity", runs over the original fixtures (D3): `test_check` stubs every head
  `tests/corpus/scripts.dta` calls and checks the report comes back clean. The Harmonix
  corpus stays outside the repository and CI (D3, D101).
- **Cost:** a merge walks a list of validators instead of testing one slot, and a Config
  with none does no more than before. The check itself costs a merge what `check` costs,
  in development builds that ask for it. **Size:** the core is 10,990 lines (10,963).

## D103. clang-tidy runs in CI

*Spec M0's "clang-format/tidy": `.clang-tidy` existed since M0, but nothing ran it.*

- **First run:** 901 findings over `src/`, 220 once the headers' repeats are counted once.
  `HeaderFilterRegex` also missed `src/`'s own headers; it now covers them.
- **Turned off, each for a pattern the code uses on purpose** (the reasons are in
  `.clang-tidy`): identifier naming, which fought the language's own names (`promise_type`,
  `is_expected`) and `kName` statics, so it goes rather than being tuned; C arrays; range
  loops (each flagged loop's container grows or shrinks while it runs, so tidy's own
  rewrite was wrong: `arrays_` in the cache's breadth-first layout, completion callbacks
  that unsubscribe); type erasure through `void*`; optional access after a type check;
  enum sizes that pin a layout; braced returns and `auto`.
- **Fixed:** a forwarding reference passed to `std::move` (`take` in script.hpp, now
  `std::forward`); `~Scheduler` without `override`; uninitialized members
  (`TaskPromiseBase::scheduler`, `CallStats`, `CacheFile`, the cache header read); implicit
  narrowing to `int64_t` in error messages; implicit widening of `int` products; an
  increment inside a condition; an assignment inside an `if`; a switch without a default;
  error helpers that took `Str` by value and moved it into a `string_view` parameter (now
  `string_view`); `==` and `!=` take `const Node&`; `[[nodiscard]]` and `const` where tidy
  asked.
- **Suppressed in place**, five lines with the reason beside each: copy-and-swap
  assignment, `ObjectBase`'s assignment that copies nothing, `handle_all`'s ordered branch
  chain, a `sizeof` of a stored pointer, and the cache writing a node's bytes into its file.
- **CI** runs `run-clang-tidy-18` over `src/` with every check an error; so does
  `tools/local_matrix.sh`, last, from the debug build's compile commands.
- **Benchmarks** (release, three alternating runs against `1fb9939`): `{add 1 2}`
  28.9–29.4 ns before, 28.5–29.3 after; parse 153.6–154.2 MB/s, 143.9–187.6; `{bob grow 0}`
  unchanged. `{add {add 1 2} 3}` read 59.5–60.7 ns before and 46.5–53.1 after, but
  cachegrind counts 708 instructions per evaluation in both: code layout, not the fixes.

## D104. No DTB compatibility module

*Spec §9's P3 stretch goal (`BAKER_DTB_COMPAT`). Decided by the project owner 2026-10-13:
skipped.*

- **What research found.** The DTB layouts and both ciphers are well documented by
  community tools that agree with one another: dtab (BSD-3), Mackiloha and pikaxe (MIT),
  arson (LGPL-3.0). Old- and new-style name the encryption, not the layout; RB4-era files
  use a wider array header. No decompilation was consulted (spec §0).
- **Why not.** There are no clean real `.dtb` files to test against. The game files are
  Harmonix's, the corpus holds only their text conversions (D101), and the only public
  fixtures are three byte arrays in arson's LGPL tests. A reader checked only against an
  encoder written alongside it would not show that it reads what the games shipped, and
  testing the corpus from binary, the goal's stated purpose, cannot be done.
- Spec §0's line stands: Baker is not bit-compatible with Harmonix's `.dtb`.

## D105. What the DTB research says about `.datb`

*Results of D104's research, compared with Baker's own cache (spec §9, D70–D74, D79).*

- **Confirmed.** DTB has no version field, so tools guess its variants from bytes; its
  16-bit child counts forced a new layout for RB4; it writes every symbol inline at each
  use; its cipher doubles as the validity check (a first byte of `0x01` after decrypting);
  and it is a token stream decoded node by node. `.datb` has a magic, a version, and a
  hash; 32-bit counts and offsets; a symbol table interned once; a cipher kept apart from
  the hash; and loads as one read and a fixup pass.
- **Different on purpose.** DTB keeps `#ifdef`, `#include`, and `#define` as nodes and
  resolves them at load, so one file serves every define set; `.datb` stores the expanded
  tree and pays the preprocessor at bake time, one cache per define set.
- **Documented.** DTB is little-endian on every platform, so one file serves every
  console. `.datb` is a memory image for one byte order and pointer size, refused on any
  other. Every current target shares one layout, so no format change: the cookbook's
  binary-cache section now says to bake for the target's layout.

## D106. The game stacks' base

*`dev/background/game-stacks.md` §2 and §6, step 1. Outside Baker: `stacks/` is a
separate CMake project over this repository's Baker, and nothing in `src/` changed.*

- **What.** `stacks/base/`: `Live` (the Config, the layers `default`, `local`, `agent`,
  the shape and check validators, pack levels, and the file system's clock as the
  Config's), `Watcher` (`ReadDirectoryChangesW` on Windows, inotify on Linux), `FixedStep`,
  a bgfx renderer behind a small API, and `run`, the frame loop over SDL3 with Baker's
  ImGui panels and remote console, both from `examples/` as they are. `stacks/cube/` is
  the acceptance game: every value a tweak.
- **The watcher, not polling.** Baker's harness example polls, reading and hashing every
  file four times a second; that adds up to 250 ms to every edit and grows with the data.
  The base reloads only after the system reports a saved `.dta` file, and passes the
  file's write time as the reload's origin.
- **Integer time.** `FixedStep` first summed seconds as doubles; its test found 59 steps at
  144 Hz and 60 at 30 Hz for the same second. It counts nanoseconds now.
- **Deferred.** Jolt, Recast/Detour, miniaudio, and Tracy (§2.1) come with the first stack
  that needs them; Duel and Ledger need none.
- **Measured** (debug, the development container, not the minimum-spec PC): save to the
  next frame 0.2–0.3 ms headless; save to presented frame 16.6 ms with OpenGL and vsync
  under Xvfb, one refresh; the reload itself 1.4 ms. Windows: CI's MSVC job builds the
  stacks and passes every base test on a Windows runner. Under Wine, a MinGW cross-build
  fails one watcher case (a file saved in a subdirectory that existed before watching
  began), which real Windows passes: Wine's emulation of recursive watches.
- **Acceptance met** (§2.2, on the Windows test machine: Core i5-10400F, 8 GB, GTX 1650
  SUPER; the packaged Release build with D3D and vsync): ten saves in Notepad, edit to see 21–41 ms, median about 25 ms, worst
  40.8 ms, against a target of one second; the reload itself 12.6 ms median, 23.6 ms worst,
  mostly its scan of the layers' files.
- **MSVC and third-party headers.** `/WX` failed on C4324 in `bx/file.h`; the fetched
  dependencies are `SYSTEM` (FetchContent, CMake 3.25), so their headers are external.

## D107. The agent harness, and `Config::autorun`

*`dev/background/game-stacks.md` §3; `stacks/agent.md` is the design note. One addition
to Baker's API; the rest is in `stacks/`.*

- **`Config::autorun()`** (new). A Config reads each layer with a session of its own, so
  the commands a layer's `#autorun` collected stayed in that session, out of a host's reach,
  and `cfg.session().autorun()` was always empty: data layered through a Config could not
  define a script function. `autorun()` returns the enabled file layers' commands, bottom to
  top, as their last reads collected them; an overlay contributes none. It allocates its
  result and touches no hot path. The base runs them after the load and at the frame after
  any change to the stack, so `agent.dta` can redefine a function `default.dta` defines.
- **Commands, not a tool server.** Every stack's game is its own tool: `sim`, `check`,
  `reference`, `diff`, `promote`. An agent with a shell needs no server, CI calls the same
  commands, and the commands know the game's script functions because they are its binary.
  `tools/console.py` reaches a running game's console.
- **`sim`** steps a `Game` headless at the fixed rate, ticking the Context's scheduler (the
  play loop now ticks it too: script tasks never ran before), from a scenario
  (`sim/*.dta`: seconds, start and timed commands), and judges each run by objectives
  (`metrics/*.dta`: a measure command, then a pass command over `$value`). Runs are counted
  in steps, never timed, and read `default.dta` and `agent.dta` but not `local.dta`, so a
  scenario and a seed reproduce. Results are `.dta`. Exit 0, 1, or 2: passed, an objective
  failed, could not run. `Game` moved to `base/game.hpp`, without SDL, and gained
  `reset(seed)`, called before play and before each run.
- **`check` is stricter for agents** than `baker::check`: a call to a function nobody
  defined is demand to Baker, but in an agent's edit it is nearly always a typo, so it fails
  unless the function is a declared stub (`#autorun {func name () (status stub) ...}`).
- **`promote`** shows what it would write unless given `--write`, which the agent's
  instructions forbid: promotion is a person's decision (§9).
- **Measured** (Release, the development container): the cube's 20-second scenario, 1,000
  seeds (1.2 million steps; each run judged), in 13–17 ms for the whole process, load included.
  The cube's step is one addition, so this is the harness's own cost.

## D108. Keyed shapes

*Revisits D85. Found building Duel (`dev/background/game-stacks.md` §4.6, D109): its
shapes checked nothing.*

- **The gap.** A shape governs arrays tagged with its name (D85). Keyed data, as
  `(fighters (kestrel (moves (jab ...) (heavy ...))))`, tags each child by its own name, so
  no shape reached it: `(startup 900)` and an undeclared `(armor 1)` loaded silently. The
  game-stacks design's §4.6 shape, `(move (at fighters * moves) ...)`, assumed otherwise,
  and so did `docs/language.md`'s example, which said `(at bosses * phases)` governs
  `(phase1 ...)`. D85's workaround, `(move (name jab) ...)`, costs layering: repeated tags
  do not merge one by one, so an agent's layer could not retune one move.
- **`(keyed)`.** A shape declared `(keyed)` governs every child of the arrays at its
  `(at ...)` path, whatever the child's tag: `(move (at fighters * moves) (keyed) ...)`. A
  keyed shape without `(at ...)` is an error at declaration. Matching by name is unchanged;
  a keyed shape does not also match by its name. `Shape::keyed` is new in the public API.
- **Cost.** The checker keeps the keyed shapes in a list and tests each against the path of
  every tagged array; with none declared, nothing changes. `baker::shape` is 421 lines of
  its 600.
- **The stacks' `check` command** now runs the shapes over the merged data too: a shape
  error fails it (exit 1), and an undeclared field is printed as a warning, the demand for
  a word the game does not have yet.
- **Docs:** `docs/language.md`'s Shapes section corrected, with keyed children.

## D109. Duel and Ledger

*`dev/background/game-stacks.md` §6, step 2: the first two stacks, on the base (D106) and
the agent harness (D107). Each stack's README is its design note; nothing in `src/` beyond
D108.*

- **Duel** (`stacks/duel/`, §4.6). The fight is integers throughout, the owner's choice:
  frames, millimetres, per mille; the data's metres and fractions are rounded once at load.
  A test checks that the fight's frame advantage equals the frame table's formula. The CPU
  and the bots are one mechanism (pilots) with different numbers: delayed sight, guarding
  (crouching only for a low it has seen), punishing what it knows is unsafe, attacking and
  cancelling. The combo search runs the fight itself over every cancel and link, memoized.
- **Ledger** (`stacks/ledger/`, §4.2). A day is a tick; each company sells into a market of
  its own whose price falls with saturation and recovers daily; unlocks and milestones are
  commands in the data, evaluated about the company judged. Four strategies (greedy,
  hoarder, specialist, random) compete from one start on the same market days.
  `economy.xlsx` is exported by a standard-library script to `data/economy.dta` with an
  `origin` form and each line's sheet row; a test fails if the export is stale.
- **The base gained** `Game::load` (structured data after every change to the stack, once
  `#autorun` has run), `Game::ui` (windows every frame), watching `<data>/../packs`, the
  `eval` command, and shape checking in `check` (D108).
- **Deviations from §4.** Duel's CPU difficulties are keyed data, not layers: every layer
  above `default` is shared by all difficulties, so the agent's layer could not tune one;
  the Duel panel switches difficulty in one session instead. Both stacks keep their data
  keyed, with `(keyed)` shapes, not §4.2's `(good (name flour) ...)`, so a layer can retune
  one entry.
- **Bugs the work found.** A trade (both fighters hit on one frame) read the second
  attacker's move after the first hit had cleared it: an out-of-bounds read, found by ASan
  in a diagnostic driver, fixed by capturing both moves first. And the shapes gap of D108.
- **Tuning the starting data** took the pilots through four designs before the win-rate
  curve was reachable: reactive blocking alone cannot stop a 4-frame jab, so guarding is a
  posture, with reactions only for switching high and low. Ledger's bots needed saving for
  the best investment, no expansion while losing money, and selling buildings in debt;
  before that the hoarder went bankrupt holding wheat it would not sell.
- **Results.** Duel, seeds 1–30: 239 of 240 runs pass; the one failure is
  `easy_vs_combo` at 0.27 against a ceiling of 0.25, at a band's edge. The CPU's win rates,
  median: easy 0.40 against the masher and 0.17 against the combo player; normal 0.73,
  0.40, and 0.77 against the turtle; hard 0.94 and 0.53. No infinites; the best combo is
  jab > jab > jab > low_kick > palm, 255 damage; jab is +1 on block, the most of any move.
  Ledger, seeds 1–30: 60 of 60 pass. The greedy bot's first mill on day 45–51, bakery
  85–97, tailor 159–164, 100,000 coins 349–369; after ten hours it leads the specialist by
  1.85–1.93 times, and wins every seed: a designer's call whether that is dominance or the
  competent player the pace assumes (`stacks/ledger/README.md`).
- **Measured** (Release, the development container: a 4-core Xeon at 2.8 GHz; not the
  minimum-spec PC). Duel's 240 runs, 210 of them an hour of rounds (45 million frames, two
  pilots each), in 3.6–3.7 s for the process: about 79 ns a frame. The combo search, with
  the load, 7–15 ms. Ledger's 60 runs (30 first hours stepped at 60 Hz, 30 ten-hour soaks
  of four companies) in 0.51–0.53 s; a load alone 5.3–5.7 ms. Sanitizers: every stacks
  test passes under ASan and UBSan.
- **Open** (closed by D110): packs read through a Config never reach
  `cfg.session()`, since each layer reads with its own session copy, so `check` and
  `reference` see no packs (no single-owner finding, no one-way warnings). The session
  after the top layer holds them all; a Config accessor for it is the likely fix.
- **CI** packages Duel and Ledger for Windows beside the cube (`stacks-<game>-windows`).

## D110. `Config::read_session()`: the pack register through a Config

*Closes the gap D109 left open.*

- **The gap.** A Config reads each layer with a session of its own, a copy of the one
  below, so the packs and origins its files declared never reached `cfg.session()`, the
  session the docs told hosts to give `check`, `check_validator`, `to_json`, and `reference`.
  Through a Config the one-way rule for calls (D83), the single-owner finding (D94), and the
  harness register (D95) saw nothing; in the stacks, `check` listed no packs, and an agent's
  task pack with only `"agent"` as owner raised no alarm (game-stacks.md §3.4). D107 was
  the same shape of gap for `#autorun`.
- **`read_session()`** (new): a copy of the session after the last file layer was read,
  which holds every layer's packs, origins, macros, and defines, since each layer reads over
  a copy of the one below (a disabled layer's declarations included). The Config refreshes
  it at every merge, before the validators run, at an address stable for the Config's life,
  so `check_validator(ctx, {.packs = &cfg.read_session()})` stays valid across reloads.
  `session()` stays what each layer is read with (include dirs, defines, pack levels).
- **Callers.** The stacks' base (its validator, `check`, `reference`) and every doc that said
  `&cfg.session()` (`language.md`, `check-json.md`, `cookbook.md`, `game-stacks.md`).
- **Cost.** One session copy per merge (a push, reload, toggle, or restore), never on the
  scratch fast path. `bench_cache`, Release, three runs each, against `origin/main` in a
  worktree on the same machine: a 1.2 MB layer pushed without a cache 307–401 ms after and
  325–390 ms before; with a fresh cache 53–58 ms against 43–56 ms; an unchanged reload
  2,469–2,498 ns against 2,478–2,613 ns; a scratch set 64.2–64.3 ns against 62.2–64.3 ns.
  All within run-to-run noise.
- **Seen in the stacks.** `stacks_duel check` lists `duel_core`; `stacks_ledger reference`
  has the Packs and Origins sections (`economy.xlsx`, `sheets-export`); a task pack an agent
  writes with one owner is a finding in `check`.

## D111. Jolt in the base; Contraption and Stuntline

*`dev/background/game-stacks.md` §6, step 3, and §4.1, §4.5. Outside Baker: nothing in
`src/` changed. Each stack's README is its design note.*

- **Jolt Physics 5.5.0**, fetched at a pinned release, built with
  `JPH_CROSS_PLATFORM_DETERMINISTIC` (the owner's choice over a physics of our own).
  Jolt sets its floating-point flags only when it overrides the project's, which we do not
  let it do, so `stacks_deterministic` turns contraction off (`-ffp-contract=off`,
  `/fp:precise`) for Jolt and for each game's simulation code. Jolt also turns on AVX2,
  which the minimum-spec CPU has. `base::Physics` is one world: the static and moving layers,
  single-threaded stepping, and `hash()` over every body's state as bits.
- **Determinism, proven across compilers and platforms.** Tests pin three replay hashes
  computed with GCC on Linux: a toppling stack, Contraption's `drop` level, and a Stuntline
  race over a jump. GCC Debug, GCC Release, and Clang Release reproduce them locally, and CI's
  MSVC job reproduces them on Windows: the runner and the game agree bit for bit (§3.1, §7),
  the claim the design said had to be proven per stack.
- **Contraption** (`stacks/contraption/`): side-on puzzles (moving bodies locked to x-y,
  the owner's choice), pieces placed with the mouse and snapped, kinds and levels and goals
  as data. The analyses: the intended solution solves; it still solves in at least 80% of
  tries moved ±5 mm and turned ±2°; a random search over the tray finds no solution with
  fewer pieces. The three levels were laid out by the same searches, headless: `first_drop`
  has 4 solving plank placements in about 800; `high_shelf` needs two planks (3,000
  one-plank tries over seeds 1–30 found no cheese); `catapult` throws the ball with a seesaw.
  An attempt ends once everything is at rest, which took one from 65 ms to 3 ms.
- **Stuntline** (`stacks/stuntline/`): tracks laid end to end from a kit (straights, ramps,
  gaps, turns as chords), connectors checked, a racing line sampled every metre with each
  corner's speed; the car is Jolt's wheeled vehicle as its own sample sets it up; AI
  drivers at three skills; crashes respawn at the last flat piece; airtime, crash pieces, jump
  arrival speeds. Jumps are judged ballistically: cleared at the pro's speed, not at 70%.
- **What the objectives found, first run.** Stuntline: the canyon jump's 12 m gap left the
  rookie crashing at the landing forever (`skill_spread` 7.1), and the switchback's 12 m gap
  cleared even at 70% of the pro's speed (`jumps_need_commitment` 0). The gaps are 8 m and
  18 m now. Banked turns launched the car where the bank flipped between boxes; turns are
  flat until the road is a mesh. The car first spawned with its rear wheels off the road.
- **The base**: `Renderer` draws spheres and quaternion orientations; and its ImGui font
  texture was created with data, which bgfx makes immutable, so glyphs ImGui added later never
  appeared ("so ething heav" for "something heavy"): it is created empty, then filled.
- **Results** (Release, seeds 1–30). Contraption: 120 of 120 runs pass. Stuntline: 88 of
  90; the two left are rookie crashes at the canyon landing (`skill_spread`), at the band's
  edge.
- **What the MSVC job caught.** Stuntline's pinned race hash differed on Windows while the
  toppling stack's and Contraption's matched: Jolt was deterministic, our race code was not.
  It fed the C library's `sin`, `cos`, `atan2`, `tan`, and `hypot` into the simulation (the
  track's geometry, the steering, corner speeds), and glibc and the MSVC runtime do not
  return the same bits. Every function of a float that feeds a simulation now uses Jolt's
  (`JPH::Sin`, `Cos`, `Tan`, `ATan2`), and `sqrt`, which IEEE rounds the same everywhere;
  Contraption's goal check does too. A rule for every stack that replays.
- **Measured** (Release, the development container, a 4-core Xeon at 2.8 GHz). Contraption's
  120 runs (90 level judgements, each 30 robustness tries and up to 201 cheese tries, and 30
  played replays) in 11.0–11.3 s; an attempt about 3 ms. Stuntline's 90 runs (each track
  raced by three drivers, and 30 played races) in 2.1–2.3 s; a 10 s race about 8 ms.
- **CI** packages Contraption and Stuntline for Windows beside the others.

## D112. Recast/Detour in the base; Hearth and Wayfarer

*`dev/background/game-stacks.md` §6, step 4, and §4.3, §4.4. Outside Baker: nothing in
`src/` changed. Each stack's README is its design note. Every stack of §4 is now built.*

- **Recast/Detour 1.6.0** in the base (`base::NavMesh`), the owner's choice over a grid of
  our own: a grid of square tiles, each built from boxes and added or dropped alone; off-mesh
  links carry ability flags, and a path query names the abilities the walker has. Two bugs
  of our own, found by the stacks: a tile 64 m across at a 0.3 m voxel is 213.3 voxels, and
  a tile of 213 stops at 63.9 m, so neighbouring tiles never met (the voxel is now rounded to
  fit the tile); and Detour's nearest polygon within a box can have its nearest point outside
  the box (`nearest` now checks the reach).
- **Hearth** (`stacks/hearth/`): villagers and smart objects are Baker objects (`Villager`,
  `Thing`); an action is a `{class villager ...}` handler that starts a `thread_task` on
  `clock`, a Scheduler in game minutes ("walk to the fridge, open it, eat, close it" is
  data); a need below critical sends the typed message `NeedCritical`, script first, then
  the native default. Scoring is native and runs only when a villager decides.
- **Threaded soak, the owner's choice.** Households run on worker threads, each thread with
  its own Context (the types, a clock, and the data's `#autorun` commands evaluated over the
  one Config's tree, which atomic refcounts allow). A household's run depends only on its
  seed, so results are the same on any number of threads; a test checks it.
- **What the soak found, first run.** Over 10 seeds, 2 had a villager starving on day 1: a
  critical need interrupted what was under way, and the next decision chose something else
  (the bed over the fridge), so the need never recovered. The shape says a critical need
  "overrides the routine", and now it does: while one is critical, only things that help a
  critical need are options. Its tests build each failure on purpose: an action that never
  ends (stuck), a fridge walled in (unused, then starving), two needs that cut each other
  off (oscillating; a script `on_need_critical` that carries on ends it).
- **Wayfarer** (`stacks/wayfarer/`): a 3 by 3 world of 64 m box cells; a character on Jolt's
  `CharacterVirtual` that walks, climbs a climbable face it pushes into (up to
  `climb_max`), and glides; cells streamed as static bodies and a navigation tile within
  `stream_radius` of the player; six missions in three region files, with declarative
  objectives the director evaluates in script (`at_poi`, `flag`, `has_item`,
  `mission.done`, `time_of_day`).
- **The proof** searches every save point (a place, and what is held, set, and done), moving
  by paths whose links are the abilities held: 498 save points in the shipped world, none
  softlocked, every objective and point reachable. Its tests build a softlock (a one-way
  drop into a yard with a mission left outside), an unreachable objective, and a goal it
  cannot read. **Bots** of three styles measure pacing; their first run found a tower top
  no bot reached (its 1.5 m ledges were narrower than the walker after the mesh's erosion;
  they are 2 m now), and a curious bot that wandered among what it had found for 24 minutes
  once nothing new was in sight (it now follows the objectives, as a player would).
- **Runner and game agree.** Two played scenarios walk the proof's paths with the game's own
  character on Jolt: a climb to the lighthouse and a glide to the island. Both pass on every
  seed.
- **A gap in Baker, found.** A second `{class villager ...}` replaces the first (a
  reloaded script redefines its class), so an L3 task pack could not add one action to the
  villager: the agent's authoring loop of §4.3 needs a way to extend a class from another
  file. Fixed in D113 with `{extend}`, the owner's choice.
- **Results** (Release, seeds 1–30). Hearth: 60 of 60 runs pass (1,500 soaks of 50
  households for 30 game days, and 30 played days of the cottage). Wayfarer: 180 of 180
  (the proof, three bots, and the two played routes, per seed). Longest stretch without a
  discovery: direct 28 s, completionist 34 s, curious 77 s, against 90 s; the one glide
  clears with 21% to spare; following the objectives, every mission is done at 142 s.
- **Measured** (Release, the development container, a 4-core Xeon at 2.8 GHz). Hearth's
  30 seeds in 18.6–22.7 s; one soak (50 households, 118 villagers, 3,540 character-days) in
  1.96 s on one thread, 1.38 s on two, 0.79 s on four. One 60 Hz step of 150 villagers takes
  22–24 µs, of 1,500 villagers 430–500 µs: the §4.3 budget of 150 at full simulation is two
  orders of magnitude inside a frame here (not yet measured on the minimum-spec PC).
  Wayfarer's 30 seeds in 0.95–1.04 s; loading the world, building every tile, and the proof
  about 0.24 s; a streamed cell's navigation
  tile about 16 ms to build on the main thread, a hitch to move off it.
- **The base** also gained `Game::unbind` (a game drops what it keeps in a Context before
  the Context goes) and `Physics::temp()` (Jolt's scratch allocator, for characters).
- **CI** packages Hearth and Wayfarer for Windows beside the others.

## D113. `{extend}`: handlers added to a class from another file

*Spec §5, "Objects". The gap D112 found; the owner chose a new word over making `{class}`
merge.*

- **The gap.** `{class T ...}` again replaces every handler of `T`. That is right for a
  reloaded script (a handler deleted from the file must go), and wrong for a second file
  that means to add one: an L3 task pack writing one new villager action (game-stacks.md
  §4.3, "Authoring") wiped the others.
- **`{extend T (name ($params) body...) ...}`** adds each handler to `T`'s class, replacing
  only one of the same name. `T` is a class already defined or a bound C++ type (which gets
  a class then); anything else is an error that says to define the class first. `{class}`
  keeps its meaning, so a reload still replaces everything, extensions included; the
  layers' `#autorun` commands run bottom to top, so a task pack's extension runs again
  after the class it extends. Making `{class}` merge instead would have kept handlers a
  reloaded file had deleted.
- **`check`** reads `{extend}` as it reads `{class}`: the handlers an extension adds are
  not demand. The reference lists the word.
- **Cost.** Definition time only: dispatch is unchanged. The core is 11,068 lines
  (`baker::script` 3,896). Hearth's test of a stuck action now adds that action with
  `{extend villager ...}`, as a task pack would.

## D114. The harness audit of the stacks

*`dev/background/reading-a-studio.md` §7, run on all seven games after step 4 of
game-stacks.md §6, as §6 asks. The full audit is `stacks/audit.md`. Outside Baker: nothing
in `src/` changed.*

- **What it could not do.** The method watches people and interviews them; the stacks have
  one person and an agent. Loop times are measured by a script, the dimensions profile is
  the builder's reading, and voluntary use is unknown. Re-run it when anyone else plays.
- **An instrument for step 2.** `{live.loop}`, bound by the base's `Live`, returns
  `Config::loop_stats()` as text, so a script reads a running game's loop through the
  console. Ten saves of a tweak in `local.dta` per game (Release, OpenGL under Xvfb, the
  development container): edit-to-see median 5.4 ms (cube), 6.3 (Duel), 12.3 (Ledger),
  10.0 (Contraption), 12.4 (Stuntline), 17.0 (Hearth), worst 24.4; Baker's reload 0.12–0.23
  ms median in every game. **Wayfarer: 174 ms median, 215 ms worst**, all the game's own:
  its gating view rebuilds the analyses' nine navigation tiles (about 16 ms each) after every
  reload, even for a run speed. Inside the one-second target, and ten times the others.
- **The other loops.** A C++ change: a 2–6 s rebuild and a restart. The agent: `check`
  0.01–0.09 s, one seed of `sim` 0.01–1.05 s.
- **Demand.** `check` over every stack's data, scenarios, and objectives: no errors,
  warnings, unresolved words, stubs, repetitions, or findings. The demand is in the C++,
  which `check` does not read: `tag_of` (an array's first symbol) written in 6 games, a
  seeded RNG in 6, `not_found` and a `box` helper in 5 each, float and positional readers in
  4 and 2, command truth in 3: 31 copies of words Baker and the base lack.
- **The register's finding**: a bus factor of 1 at every layer. Every pack names two owner
  roles, as `check` asks, and one person fills them all; only the register shows it.
- **Flight**: one external harness, Ledger's spreadsheet, adopted by design and visible
  through `origin`. **Evolution**: nothing commodity built in-house (SDL3, bgfx, ImGui, Jolt,
  Recast/Detour adopted); the analyses (cheese search, proof, bots, soak) are genesis-stage
  ideas fixed in C++, one each.
- **Interventions proposed**: fix Wayfarer's loop (keep the analyses' mesh until its
  geometry changes); push the 31 copies up to Baker (`Array::tag()`, a positional reader) and
  the base (RNG, `Box` constructors, `not_found`, command truth); a second gardener when
  there is a second person.

## D115. The audit's interventions: Wayfarer's loop, and the copies pushed up

*The first two interventions of D114, the owner's choice, applied and re-measured
(`stacks/audit.md` §8). One addition to Baker's API.*

- **Wayfarer's loop.** Its analyses' navigation mesh is rebuilt only when
  `wayfarer::nav_key` changes: every cell's source, the cell size, `climb_max`, `step`, and
  the glide ratio. Edit-to-see for a tweak: 15.9 ms median, 19.9 ms worst, against 174.1 and
  215.1 (D114). A test checks the key changes with the geometry and not with a speed; the
  old flag also kept the analyses on a stale mesh after `climb_max` was tuned in a panel.
- **`Array::tag()`** in Baker: an array's first node if a symbol, else the empty Symbol.
  Six stacks had written it. Reading a value by position needed nothing new: a path indexes
  values (`get<double>("pos.1", 0)`), and a test now says so beside `tag()`; that no stack
  found it is a finding about the docs, not the API. The core is 11,073 lines.
- **The base** gained `rng.hpp` (`base::Rng`, xorshift64*, seeded per stream: each stack
  keeps its own stream constant, so every result stays the same), `words.hpp`
  (`base::name`, `base::number` by path or by position, `base::not_found`, `base::truthy`),
  a `stacks_words` header-only target, and `Renderer::box` for the common box.
- **Results.** Copies left: 1 of 31 (Contraption's box helper, which also turns about z and
  draws spheres: a specialisation). The stacks are 112 lines shorter. Every stack's `sim`
  over seeds 1–3 is byte-identical before and after, and the pinned replay hashes hold;
  the 29 stacks tests and Baker's local matrix pass.


## D116. The cache writer keeps flat tables

*Found in a fresh review of the core (2026-10-14).*

- **The cost.** `write_cache` was 4–8 times a text parse of the same file, and a
  development cache miss (`read_cached`, a Config layer with `cache_dir`) is a parse plus a
  write. Under callgrind, half of a write was `malloc` and `free` for `std::unordered_map`
  nodes, and most of the rest hashing: an array's address was looked up three times (seen?,
  placed, written), a string's three, and every child reference once more as it was
  written; every symbol occurrence went through a second map.
- **The change.** One open-addressed table of addresses, with no allocation per entry,
  answers "seen?" once per array or string. As the breadth-first pass meets each array or
  string node it notes the target's offset (or string index) in order, so the write pass
  reads them back in the same order and looks nothing up. Symbols number through a flat
  table indexed by `Symbol::index()`. The file is byte-for-byte the same format.
- **Benchmarks** (`bench_cache`, release, three alternating runs against `adc20b3`, same
  machine; the instructions of one write of the small tree fell from about 138M to 54M):

| | 1.2 MB text, 6.2 MB tree | 4.2 MB text, 21.1 MB tree |
|---|---:|---:|
| `write_cache`, before | 70.8–92.4 ms | 418.7–447.3 ms |
| `write_cache`, after | 27.8–36.2 ms | 85.4–104.0 ms |
| `read_cached`, no cache, before | 91.4–128.2 ms | 545.8–675.8 ms |
| `read_cached`, no cache, after | 52.7–79.2 ms | 178.8–214.3 ms |
| Config layer, `cache_dir`, no cache, before | 114.0–156.9 ms | 697.5–1128.3 ms |
| Config layer, `cache_dir`, no cache, after | 55.5–80.6 ms | 301.0–347.7 ms |

  The text parse and the cache load are untouched (parse 73.8–92.2 MB/s before, 76.5–85.4
  after: noise). What remains of a write is mostly the zero-fill that keeps the file's
  padding the same on every run, which its hash needs.

## D117. Nothing a running call uses is freed before the host's call returns

*Found in a fresh review of the core (2026-10-14); each reproduced under ASan. The owner
chose the deferral, as recommended, over re-checking the receiver after each argument
(which cannot help a native method, whose object is already bound).*

- **The bugs.** D67 deferred removals only while a Scheduler ticks, but a call needs the
  same protection whenever one is running:
  - `{q grow {do {delete q} 1}}` destroyed `q` while its native method's arguments were
    being evaluated, then called the method on it; `{q set x {delete q}}` likewise for
    `set`.
  - `{p get {do {new P} ... nope}}`: `{new}` grew the slot table, and `send` then named the
    class through its stale slot pointer.
  - A `{func}` that redefined itself (directly, or through a native calling `eval`) freed
    the body it was running; a handler that ran `{class}` or `{extend}` on its own class
    freed or moved its `Handler`, whose counters the instrumented path writes after the
    call returns.
  - `Scheduler::tick` kept a slot reference across an `until` predicate, which may spawn
    tasks and move the slots.
  - A Scheduler made with `chunk = 0` took blocks one at a time but freed its chunks as if
    they were 0 blocks long, breaking the Allocator's contract that a free names the size
    allocated.
- **The fix.** While any call runs (`depth > 0`), `{delete}` and `Context::remove` defer as
  they do in a tick, and a redefinition moves the overloads or handlers it replaces aside
  (`retire`) instead of freeing them. `Context::eval` and `Context::run`, the only ways the
  host starts evaluation, settle both when the outermost one returns; during a tick the
  removals still wait for the sync point. A destroyed C++ object still leaves at once
  (D97). `send` looks its slot up again after evaluating arguments, `tick` reads the slot
  again after the predicate, and the Scheduler keeps `chunk` at least 1.
- **What a script author sees.** `{delete q}` takes effect when the host's `eval` returns,
  so later commands in the same `eval` still reach `q`; a function or handler redefined
  while it runs finishes its old body (`language.md`).
- **Tests.** One per bug (`test_object.cpp`, `test_eval.cpp`, `test_tasks.cpp`, and
  `chunk = 0` in `baker_alloc_tests`); against the previous code, five fail under ASan with
  a heap-use-after-free and the allocator test with live bytes left.
- **Cost.** Nothing per nested call: three instructions after the host's outermost call
  (callgrind, `{add 1 2}` through `Context::eval`, 6 instructions a call more in all).
  `bench_call` pinned to one CPU, six alternating runs against `adc20b3`: `{add 1 2}`
  37.8–40.7 ns before, 38.0–39.0 after. `bench_tasks`: tick with 10,000 asleep 10.3–10.5 ns
  before and 9.7–10.5 after; resume 16.4–16.7 and 16.2–17.0.

## D118. Two scratch-layer fixes

*Found in a fresh review of the core (2026-10-14). The owner chose, as recommended, that a
set while scratch is disabled waits rather than being refused.*

- **A shorter scratch value hid nothing.** With `(size 1 2 3)` in a layer and
  `set(Path("size"), {5})`, `get<int>("size.2")` returned the layers' 3: the scratch lookup
  answered "no entry" for an element past the end of a scratch value, and `get` fell back
  to the tree of the last merge. `Impl::current`, which write-back and the journal use,
  already said "past the end" in its own copy of the lookup. The lookup now answers none,
  found, or past the end (`Config::ScratchHit`); `get` reports the third as NotFound, or
  returns its fallback, and `current` uses the same lookup.
- **A set with scratch disabled reached the tweaks.** `retune`, run by both `set` paths,
  pushed the value into bound tweaks although `get` did not see it, and the next full
  merge silently put the tweaks back. It now waits while scratch is disabled; the merge
  that enables scratch retunes them.
- **Tests** (`test_m3b.cpp`): both fail against the previous code.

## D119. The cache hashes its header; a nested shape is checked once

*Found in a fresh review of the core (2026-10-14).*

- **The cache's header was outside its hash.** The hash covered the bytes after the
  64-byte header, and the loader checked only that `root` and `meta` were aligned offsets
  among the arrays. A cache of `(a 1) (b 2)` with `root` changed from 64 to 128 loaded,
  and returned `(a 1)` as the tree. The hash now covers the whole file, the header read with
  its own hash field as 0, and `root` must be 64, where the writer always puts it. Format
  version 3: a version 2 cache is refused by version, and rebuilt by `read_cached` and a
  Config's `cache_dir` as any stale cache is. The test flips each header word from the
  hash on; against the previous code three of them loaded. `read_cache` hashes 64 bytes
  more: `bench_cache`'s load rows, three alternating runs against `adc20b3`, read
  3.75–4.87 ms before and 3.20–4.84 after (noise).
- **`baker::shape` reported a nested shape's errors twice.** A field of shape type, or a
  `(list S)`, checks its arrays against `S`; the walk then met the same arrays again and,
  since an unkeyed shape governs every array tagged with its name, checked them by tag.
  `(boss (attacks (attack (dmg 50))))` reported the range error twice through every Config
  load. The checker now remembers the arrays it checked as a field's value and does not
  check them again by tag (a loose `(attack ...)` still is). Test in `test_shape.cpp`.

## D120. A polling reload allocates nothing and hashes at memory speed; cleanups

*From the same review (2026-10-14).*

- **Polling.** A host that polls `reload()` each frame reads and hashes every file a layer
  was built from. Each read allocated a `Str` for the text and another for the path
  (`read_disk_file` copied it to terminate it for `fopen`), and the hash was FNV-1a, a
  byte at a time. The text now goes into a buffer the Config keeps, from its allocator; the
  path is terminated on the stack (`detail::CPath`, which the cache loader already did by
  hand); and the hash is the cache's four-lane `content_hash`. A test checks an unchanged
  poll allocates nothing. `bench_cache` has a new row, a reload finding the large file
  unchanged; three alternating runs against `adc20b3`, pinned to one CPU:

| | 1.2 MB text | 4.2 MB text |
|---|---:|---:|
| Config reload, unchanged large file, before | 1.88–2.36 ms | 7.63–8.85 ms |
| Config reload, unchanged large file, after | 0.19–0.21 ms | 1.00–1.25 ms |

  The one-line file's row is the same (3.88–4.81 µs before, 3.86–4.31 after): it is the
  system calls.
- **Tweak metadata** (`range()`, `step()`, `desc()`, `note()`, `kind()`, `group()`, and
  the trailing-metadata test every bind and reload makes) interned its keys on each call,
  which hashes the text and locks the global symbol table; a tuning panel calls them for
  every tweak every frame. The keys are interned once.
- **Number classification** rejects an atom that cannot be a number on its first
  character, so a symbol is not scanned twice. A parse runs 2.7% fewer instructions
  (callgrind, 1.2 MB, 377.0M to 366.8M); the time is within noise (`bench_parse`, pinned,
  83.3–88.8 MB/s before, 84.1–87.0 after).
- **`write_dta`'s pretty printer** formatted each array twice, the first time into a
  temporary string, to learn whether it fit on a line. It now writes the compact form in
  place and takes it back if it does not fit.
- **Dead code.** `Node::aux()` and `set_aux()`, reserved for D5's in-node cache, which D44
  decided not to build; `Array::set_source`, which nothing called; `ScriptClass`'s
  `native`, `file` and `line`, and `TaskSlot::name` (spawn's name is still used in its
  error), written and never read.
- **Duplicates.** `quoted(Symbol)` was written six times (data, shape, and four script
  files): now once, in `data/text.hpp`. The script files share `BAKER_COLD`, `fail()`,
  `kUnset`, `is_unset()` and `sym_this()` through `internal.hpp`, where each had two or
  three copies. Config's `read_into` was parse.cpp's `read_with`, and `Hash<Str>` was
  FNV-1a written again, with a digit missing from its offset basis.
- **Tools.** `local_matrix.sh` configured a build directory only when it did not exist,
  so a changed flag or a failed first configure (the harness, before its X11 headers were
  installed) was never retried; it now configures every time and counts CMake errors.
  The header-alone units are written with `file(CONFIGURE)`, so a reconfigure no longer
  recompiles all 27. `count_lines.py` counts `std_script.hpp` with baker::script.
- **Benchmarks** of the rest, against `adc20b3`, pinned: `find<float>` 15.3–15.4 ns before
  and 12.1–12.7 after; `get<int>(Path)` 27.6–28.4 and 29.6–33.3, which callgrind counts at
  the same instructions (58,598,051 before, 58,597,781 after, in a small driver): code
  layout. `{add 1 2}` 37.8–39.7 and 38.5–40.6.
- **Size:** the core is 11,128 lines (11,073 before D116; the fixes of D116–D119 added
  more than this removed).

## D121. `layer_effect` and `diff` without their quadratic loops

*From the review of D116–D120 (2026-10-14), which left these for later; the owner asked
for them next.*

- **`layer_effect`** asked, for each leaf, every layer above the one examined whether it
  supplied the path, each answer a resolve down the whole stack: O(L²) resolves a leaf.
  The topmost other supplier, which it already found for `below_source`, answers the same
  question: the leaf is shadowed if that layer is above it (or scratch has it). It also
  found its own layer by name for each leaf's source, and interned "scratch" for each.
- **`diff`** matched each leaf of one layer against every leaf of the other, both ways:
  O(n·m) path comparisons. It now indexes the second layer's leaves by path once.
- **Test.** The three-layer test also checks a disabled layer (shadows nothing), a layer
  two above (shadows), and scratch (shadows); it passes against the previous code too,
  as an equivalence should.
- **Benchmark** (a driver of four layers of 2,000 leaves, examining the second, release,
  pinned; the harness's Layers panel calls `layer_effect` each frame while open):
  `layer_effect` 1.29–1.36 ms before and 1.10–1.17 after, and `diff` 3.46–3.54 ms and
  1.25–1.32. With four layers `layer_effect` is mostly its one re-merge of the stack
  without the layer, so the quadratic term mattered little here; it grows with layers.

## D122. `config.cpp` split by subsystem

*From the review of D116–D120 (2026-10-14), which left it for later; the owner asked for
it next. A move: no behavior changes.*

- **Why.** At 1,750 lines `config.cpp` held four subsystems: layers, merging and scratch;
  the reload history and loop statistics; write-back planning (one 180-line function) with
  `promote`; and the layer tools. Its private types were in an anonymous namespace, so no
  other file could take any of it.
- **Now.**
  - `config_impl.hpp` (internal) holds the shared records (`LayerState`, `ScratchEntry`,
    the loop table) and `Config::Impl`: its state, the small accessors inline, the rest
    declared. Its helpers are in `baker::config_internal`, not in baker's own names.
  - `config.cpp` (751 lines) has layers, reading and reload, the merge, scratch and the
    edit journal, and snapshots.
  - `config_loop.cpp` (172) has the reload history and loop statistics.
  - `config_write.cpp` (540) has write-back planning and writing, `promote`,
    `layer_effect` and `diff`, with the default disk writer.

  Each helper lives in the file that uses it, and only the six shared by two files are
  declared in the header.
- **One cost, found and removed.** With its types in an anonymous namespace, every `Impl`
  method taking one had internal linkage, so GCC could see all of `retune`'s callers and
  inlined it into `set()`'s fast path. Split out, it became a call: 17 instructions a
  `set` (callgrind, 200,000 sets). It is now `always_inline` (`__forceinline` on MSVC),
  which brings `set` to 115.6M instructions against 116.8M before the split. Pinned
  timings, three alternating runs against `4404b48`: `Config set, a scalar in scratch`
  87.6–89.1 ns before and 89.8–91.7 after (fewer instructions, so code layout); `reload`
  of an unchanged small file 3.93–3.97 µs and 3.94–4.01; `mark_visible` 0.30–0.31 ns and
  0.30.
- **Size:** the core is 11,181 lines (11,128 before): the header's declarations and three
  files' preambles.

## D123. The review's remaining findings, recorded as open gaps

*The owner's choice (2026-10-14): fix the config split and `layer_effect` now (D121,
D122), and record the rest for later.*

The review that produced D116–D122 also reported findings it did not act on. They are now
gaps 13–30 in `.claude/skills/acton-review/references/baker-gaps.md`, each with its path
class and whether anything measured it. Most are only read from the code, so each needs
measuring before it is fixed (the skill's step 5). The ones on a hot path come first:
- gap 13, two allocations per C++-to-script call;
- gap 14, the method walk once any `{class}` exists;
- gap 15, a refcounted copy per `const Array&` argument.

Gap 18 is a load-path deviation from D61 (layer records on the default allocator).
Gap 26 needs the owner's decision: whether `('' 1)` is tagged.

## D124. Gaps 13–18: the hot-path batch

*The owner asked for the next batch of D123's gaps (2026-10-14). Each was measured before it
was changed. `bench_call` gained three rows: `handle()` to a script handler, `{bob grow
0}` with a `{class}` for another type loaded, and `{len (1 2 3)}`. The numbers below are
three alternating runs against `fd99ac7`, pinned to one CPU, with the same bench file.*

- **Gap 13, a C++-to-script call allocated twice.** `Context::call` built a `Vec` and
  then an array, for every call from C++ and for every `handle()` that falls through to a
  script handler or method. The Context now keeps one command array for each size below
  8. A call reuses it when the cache holds its only count (a nested call, or a `{func}`
  that kept its own command, holds another), sets it, and evaluates it. Afterwards it empties
  the slots so the array keeps nothing alive. It does so only if the script kept nothing:
  an array the script kept is dropped from the cache, never reused. Tests:
  - a warm C++ call into a script handler or a native method allocates nothing;
  - a `{func}` built through `Context::call` keeps its body through later calls of the
    same size. With the reuse check removed, this test fails.

  `handle()` to a script handler went from 131.3–132.1 ns and 2 allocations to 113.3–113.5
  ns and none. `ctx.call(bob, "grow", 1.5f)` went from 183.4–190.6 ns to 153.1–157.2 ns.
- **Gap 14, the method walk.** `send()` now tests the `handled_names` bit before it
  walks a type and its bases for script classes, as `detail::scripted` already did; both
  share `Impl::handled`. With an unrelated `{class}` loaded, `{bob grow 0}` went from
  83.7–84.6 ns to 81.5–83.0, the same as with no class (79.6–81.2). The C++ `handle()` path
  runs the same instructions as before (31,077,378 and 31,077,434 for 200,000 calls).
- **Gap 15, `Args::array`.** A literal array argument, or one an overload set already
  evaluated, is held by the command or `kept` for the whole call. It is now returned as is,
  without a copy, two refcount updates, and a push. `{len (1 2 3)}` went from 28.5–29.7 ns
  to 19.7–20.1. The binding test also covers a variable, a command's result, and two
  non-array arguments.
- **Gap 16, debug builds.** Each argument's index is a compile-time constant
  (`std::integral_constant`). Before, a debug build looped over the parameters per argument
  per call. At `-O0` a three-argument call runs 117 fewer instructions (402.1M against
  390.4M for 100,000 calls); release builds folded it already.
- **Gap 17, `Slot`.** Pointers first: 32 bytes instead of 40, pinned by a `static_assert`.
  The cold rows that reach many objects moved: one of 2,000 objects 90.4–93.8 ns before,
  86.5–87.9 after. 64 types with one method went from 138.0–143.2 to 126.2–129.0, and with
  32 methods from 207.0–209.8 to 196.3–199.6.
- **Gap 18, the Config's records.** Measured first: in `baker_alloc_tests`' Config
  scenario, 222 allocations went to the default allocator and 21 to the Config's.
  Stacks of each showed the layer records were about ten. The rest is what D61 assigns to
  the default allocator:
  - merged trees (solo blocks, D64);
  - merge's and the parser's temporaries;
  - sessions and source maps.

  The records the Config makes now take its allocator: each `LayerState`'s strings and
  deps, and the deps a read builds. The scenario now reads 215 and 28; the test prints
  both. Whether a Config's merged trees should leave the default allocator is an
  ownership question, recorded as gap 31.
- **Unchanged:** every other `bench_call` row is within noise. `{add1 1}` read 80.7–81.8 ns
  before and 82.2–85.2 after, at the same instructions (220,503,011 and 220,503,076 for
  200,000 calls): code layout.

## D125. Gap 26: `''` is no tag, everywhere

*The owner's decision (2026-10-14), as recommended: D115's meaning.*

- **The disagreement.** `Array::tag()` (D115) returned the empty Symbol for `('' 1)`, as
  for an untagged array. But four other places tagged it: lookup (`try_find('')` found it
  through the tag run, and sorted lookup through its own `tag_of`), merge (it matched two
  such arrays by key and merged their children), the Config's leaves, and the cache's tag
  run.
- **Now.** `Array::tag()` is the one meaning, with `detail::tag_of(const Node&)` for nodes:
  - the tag run keys `''` as no tag;
  - `find_sorted('')` finds nothing;
  - merge treats `('' ...)` as a value;
  - the Config's `is_tagged` and the shape checker's walk follow suit.

  The cache's tag run writes no tag for `''`. Its format is version 4, so a version-3
  cache is rebuilt.
- **Data.** Nothing in the tests, examples, stacks or docs used `''` as a key.
- **Test** (`test_lookup.cpp`): linear and sorted lookup, merge, and a cache round trip.
  Against the previous code it fails four times.

## D126. Gaps 19–21: the load-path batch; a leak the census found

*The owner chose this batch (2026-10-14). Each gap was measured before it was changed:
callgrind and pinned timings in small drivers, against the previous build.*

- **Gap 19, the lexer.** It skipped `;` comments, scanned strings for the closing quote,
  and counted newlines inside strings and quoted symbols, all a byte at a time. Neither
  escape (`\n`, `\q`) contains a quote, so a string ends at its first one: `find`
  (memchr) now scans both strings and comments, and `std::count` counts newlines. A string
  is unescaped only if it holds a backslash at all.
  - On `bench_parse`'s text, with short strings, it is 0.36% fewer instructions and no
    timing change (132–137 MB/s before and after).
  - On text of long descriptions and comment headers, it is 26% fewer instructions
    (90.8M to 67.3M for three parses of 1.2 MB) and 450–460 MB/s to 610–623.
- **Gap 20, the shape checker.** It found each tagged array's shape by scanning every
  shape, gave every instance its own `seen` vector, and kept D119's checked-nested set
  as a hash map, a node per nested value. Now:
  - shapes are found by `Symbol::index()`;
  - `seen` is one stack with a mark per instance;
  - the nested set is a stack, emptied as the walk leaves the instance that filled it.

  Checking 20,000 units against 21 shapes went from 12.7–13.1 ms and 140,014 allocations
  to 3.3–3.5 ms and 12. A test checks that 1,000 instances allocate what 10 do.
- **Gap 21, cache freshness.** Each check printed every session define's body to text to
  hash it: 92% of a check. Bodies are now hashed from their nodes: type, value, a
  symbol's precomputed hash, and a string's content hash. That is stable across
  processes and allocates nothing. A check with 200 session macros went from 98.6–101.5
  µs to 34.6–35.0. A cache written by the previous code reads as stale, once, and is
  rebuilt.
  - Test: a define's body decides freshness by structure. An equal body from another
    parse is fresh; a changed number, a string for a symbol, or added nesting is stale.
- **A leak (found by the allocation census for gap 31).** `Context::remove` on an object
  `{new}` made, outside any call or tick, removed it but never destroyed it. A removal
  deferred to the end of a call or a tick did destroy it. Both now go through
  `Impl::remove_now`. The test fails against the previous code.
- **Unchanged:** `bench_lookup`'s rows. `find<float>` read 15.2–16.7 ns before and
  17.0–17.4 after, at the same instructions (37,251,771 and 37,251,931 for 200,000
  finds): code layout.

## D127. Gap 31: fix merge, keep merged trees solo

*The owner's decision (2026-10-14) on `dev/allocation-review.md`: option A, as
recommended. D64 stands: arrays built after a load are solo blocks.*

- **Why not an arena.** The review measured where a merge's cost lay. About 7 of every 9
  arrays it rebuilt were copies of a layer's own array, and 77% of its allocations were
  temporaries. An arena per merge would have kept both kinds of waste. It would also have
  brought new retention: one held 80 B leaf would pin about 1.1 MB of merged and layer
  arenas. And `Array::set` through `root()` would have kept every replaced node.
- **What changed.**
  - When a rebuilt array's nodes come out identical to the incoming array's, node for
    node, the merge shares that array instead of building a copy. The shared array keeps
    its own location, the layer's.
  - The merge's temporaries live in a `detail::MergeScratch`: per depth of the
    recursion, a buffer for the array being rebuilt and an open-addressed index of a wide
    array's tags. The index is sized by the keys being merged, not by the symbol table. It
    replaces D75's `unordered_map`, one node per key. Levels are owned one by one, so a
    deeper level never moves a buffer an outer one uses.
  - The Overwrite branch reorders `dst` in place rather than swapping it with a buffer
    that may not share its allocator.
  - The Config keeps one scratch on its allocator for every merge it makes: its stack,
    scratch overlays, and `layer_effect`. `baker::merge` makes its own, and `#merge` in a
    load makes one.
  - `merge` reserves its result once rather than growing it.
- **Measured** (a driver of three file layers of about 36 KB each, one full merge,
  release, pinned; before is `6298f1a`):

| | before | after |
|---|---:|---:|
| default-allocator allocations | 9,067 | 8 |
| the merged tree's own bytes | 176,744 | 12,184 |
| time | 365–374 µs | 152–154 µs |

  A Config whose top layer overrides whole sections now allocates 6 times a merge
  whatever its size: 20 sections or 800.
- **Tests** (`test_config.cpp`):
  - a layer that sets a whole section shares it;
  - a merge allocates the same for 200 sections as for 20;
  - wide arrays at two depths at once merge as one key at a time does.

## D128. Source maps are flat, and a Config's are its own

*The review's largest finding after merge (`dev/allocation-review.md`), the owner's
choice.*

- **The cost.** Edit mode, the default outside shipping, records for every array where it
  and each node are written. Each array cost two allocations on the default allocator: a
  hash-map node, and a vector of its spans. A 36 KB layer made about 5,000. The Config keeps
  one map per layer, which made it the largest thing a Config held off its own allocator.
- **Now.**
  - Every array's spans lie in one run. An entry (the array kept alive, its extent, and
    where its spans are in the run) is found through an open-addressed index by address.
  - Recording an array allocates nothing of its own. When a file's text is recorded, the
    run, the entries and the index are reserved for it at config's density: a node every
    4 to 5 bytes and an array every 14. A denser file costs one doubling, not a regrowth
    per array.
  - Recording an array again (a `#merge` rebuild) replaces its entry.
  - `SourceMap(const Allocator&)` is new. The Config passes its allocator for the maps it
    makes, which D61 wanted: records an owner keeps come from its allocator. A host's map
    stays on the default allocator.
- **Measured** (an edit-mode read of a 36,306-byte layer, release, pinned, three
  alternating runs against `e11054b`):
  - default-allocator allocations: 5,084 before, 49 after;
  - bytes live with the tree: 896,795 before, 892,915 after;
  - time: 536–572 µs before, 422–437 µs after.

  In `baker_alloc_tests`' Config scenario, the default allocator's count went from 172 to
  136 and the Config's from 38 to 62. `reloads free the trees they replace` now takes its
  steady reading at version 10: the map's copy of the text is the Config's now, and
  versions 2 to 9 are a character shorter.

## D129. A Config's sessions are its own, and a merge copies none it need not

*From `dev/allocation-review.md`, the owner's choice.*

- **Every merge copied a session.** `refresh_read` copied the top file layer's whole
  `LoadSession` state into `read_session()`'s, at every commit: every define (a map node
  each), pack, origin and warning. A layer's session is read-only once built, so the copy
  is now skipped when the top layer's session is the one copied last time. The Config
  holds an `Rc` to that session, so its address cannot be reused by another. The base
  session is the host's to change, so it is still copied each time it is the top.
- **Sessions on their owner's allocator.** `LoadSession(const Allocator&)` is new: its
  state (defines, packs, origins, the record for a cache) comes from that allocator. A
  copy keeps its source's allocator; an assignment keeps the target's, as containers do.
  The Config's base session and `read_session()` copy are on its allocator, and so,
  through copies, is every layer's session.
- **Measured.** One full merge of three file layers, the bottom one defining 200 macros,
  release, pinned: 209 default-allocator allocations before and 7 after; 160 µs and 153
  µs. `baker_alloc_tests`' Config scenario: the default allocator's count went from 136 to
  123, and the Config's from 62 to 74.
- **Test** (`test_m3b.cpp`): a merge allocates the same with 100 macros as with 5. Against
  the previous code it read 107 and 12.

## D130. A Context's callables and handlers are its own

*From `dev/allocation-review.md`, the owner's choice. Closes the review's D61
inconsistency in baker::script.*

- **The inconsistency.** D61 says function records and classes are the owner's. But a
  function's callable is a `detail::Shared`, classed in D61 as a header type, and so came
  from the default allocator. That covered every native's callable and every `{func}`'s
  `ScriptBody` with its parameter lists. `ScriptClass` took no allocator, so neither did
  its handlers and their bodies.
- **Now.**
  - `Shared::make_in(alloc, ...)` records its allocator, and `Shared::make` is
    `make_in(default_allocator())`.
  - `make_overload` takes an allocator; `Context::func` passes the Context's, through the
    new `Context::allocator()`.
  - `{func}` bodies, `ScriptBody`'s vectors, `ScriptClass`'s handler vector and each
    handler's body take the Context's allocator.
  - Type records stay process-wide, on the default allocator, as D61 says.
- **Measured** (`baker_alloc_tests`' Context scenario, which now prints both): the
  default allocator's count went from 121 to 80, and the Context's from 132 to 173. What
  remains on the default allocator is what D61 assigns there: `eval(text)`'s parse
  temporaries, error records, type records and the symbol table. Nothing on a call
  changed: `Shared::get()` is the same load.

## D131. A load's first block is sized from its text, and a layer read copies its text once

*From `dev/allocation-review.md`, the owner's choice ("arena sizing and text copies").
It also corrects D61's and D64's text, and documents `eval(text)`'s lifetime.*

- **The first block.** A load's arena started with a block of four bytes per byte of
  text. Real trees run from about half their text (string-heavy) to eight times it
  (bracket-heavy), so that block either wasted most of itself or doubled into a second and
  third. A 102 KB tree-heavy text took three blocks and used 51% of 1.23 MB.
  - **Now:** `first_block` counts arrays, tokens, strings and characters in one pass over
    the first 16 KB, then scales the count to the whole text. A text of 16 KB or less keeps
    the old 4×, where the pass would cost more than the slack saves.
  - **After a full first block,** the next block is the same size, then sizes double as
    before. The first block was meant to hold the whole load, so doubling it on a small
    miss overshoots.
  - A pass over the whole text cost 17% of parse speed (134 → 111 MB/s), which is why
    only 16 KB is sampled.
- **Measured.** Parses in a counting driver:

  | Text | Blocks before | Blocks now | Bytes before | Bytes now | Used before | Used now |
  |---|---:|---:|---:|---:|---:|---:|
  | dense, 102 KB | 3 | 2 | 1,224,608 | 700,136 | 51% | 88% |
  | sparse | 2 | 2 | 408,144 | 137,080 | 34% | ~101% |

  - Sparse's ~101% is its two blocks counted against the estimate.
  - Most corpus files now load in one block.
- **`bench_parse`** (4.2 MB corpus), pinned to one CPU, alternating runs:
  - Before: 117.9, 116.5, 115.9 MB/s. Now: 125.5, 127.7, 128.5 MB/s. 43 allocations both.
  - An earlier session read the other way (137 vs 131), so this is noise.
  - Callgrind: 4,114.9M instructions before, 4,117.4M now (+0.06%, the sampling pass).
- **Text copies.** A Config's layer reader read each file into a fresh `Str`, hashed it
  for the layer's deps, and passed it to the parser, which copied it again.
  - Now the reader reads into the Config's `scan` buffer (`changed()`'s, reused), so a
    file read allocates only the parser's copy.
  - The reader returns before the parser reads an include through it again, so the buffer
    is never in use twice.
  - A dep's path is now on the Config's allocator, like the rest of its layer records.
  - `baker_alloc_tests`' Config scenario: the default allocator's count went from 123
    to 120.
  - **Left:** a cache read through a custom reader still copies the cache from the
    reader's `Str` into the arena that holds it. Without a size up front, the arena
    cannot be the sink. Custom readers (packs, memory) are the rare path.
- **Corrections to earlier entries.**
  - **D61** lists snapshots among the default allocator's results. A `ConfigSnapshot` is
    built on its Config's allocator and keeps it (D62), as D61's own note on copies
    implies.
  - **D64** says blocks grow from 4 KB. The minimum block is 512 B (`kMinBlock`). The
    first block is sized for the load: 4× the text in D64, and `first_block` since this
    entry.
- **`eval(text)`'s lifetime.** `Context::eval(text)` builds its tree in an arena from the
  Context's allocator. A value kept from it, or a `{func}` the text defined, keeps that
  arena alive, so the allocator must outlive it as well as the Context. D61's contract
  already covered this; `script.hpp` now says so where `eval` is declared.

## D132. The write-back batch: one merge a write, one session a promote, a write stage

*Gaps 22–25, the owner's choice of batch. Adds `ReloadRecord::write_ns`, which deviates
from spec §4's record; the owner chose a new stage over folding the write into another.*

- **Gap 22: write-back merged twice.**
  - To decide whether scratch should keep a written value, `write_into` merged the whole
    stack, and then `commit` merged again.
  - Now `supplier` names the layer whose values win, and that layer's own tree is compared
    with the values written.
    - Overwrite merging makes this the merged value: the highest enabled layer with values
      at the path supplies them.
    - Scratch's other entries cannot cover the path: the entry with the same key is the one
      being decided.
  - A kept entry now keeps its place in scratch rather than moving to the end.
  - `source_in` is computed once.
- **Gap 23: session copies.** `refresh_read`'s half was closed by D129. `promote` copied
  the session below the target for every leaf; `read()` copies what it is given, so one
  copy before the loop serves them all.
- **Gap 24: the write's time.** `write_back` started its record before the writer ran, but
  counted the write in no stage, so the stages did not tile the record as `finish()`
  promises. `promote` wrote before starting its record.
  - Both now start the record first and time the write as `write_ns`, between `scan_ns`
    and `read_ns`.
  - The reread, timing and parse-error block written three times (reload, `write_back`,
    `promote`) is one helper, `reread_stages`.
  - The ImGui harness's loop panel draws seven stages.
- **Gap 25: quadratic leftovers.**
  - `collect_leaves` kept a vector of seen tags per array and searched it for every child.
    Now a child is skipped unless `find()` returns it, a scan of the tag run (D77); past 32
    children, a set.
  - `restore` searched the scratch for every journal entry. Now each scratch entry finds
    its own edit, and the journal is checked against that sorted list.
- **Measured.** A driver with four in-memory layers (edit mode): base 280 sections, mid
  280, top 187, an empty local. Each section is six keys. Release, pinned, three
  alternating runs. Before is D131.

  | | before | after |
  |---|---:|---:|
  | `write_back` of one value in mid, best of 30 | 923–962 µs | 793–822 µs |
  | its median | 1,080–1,089 µs | 864–892 µs |
  | its default allocations | 151 | 143 |
  | `promote` of 327 scratch leaves into local | 18.3–19.0 ms | 18.0–18.5 ms |
  | its default allocations | 24,896 | 24,240 |

  - Callgrind over the driver: `write_back` 341.6M → 307.3M instructions for 30 calls
    (−10%), of which `merged()` 80.5M → 46.4M.
  - `promote`'s instructions are unchanged (210.7M → 210.3M): it re-reads the target once
    per leaf to plan the next, and that dominates. Planning every leaf against one read is
    a larger change, and promote is a tool path.
- **Tests.**
  - A write-back's and a promote's stages tile their records, with `write_ns` timed.
  - A promote takes each tag's first child, at 4 and at 40 children.
  - The second test found gap 32: the Config reads a duplicated tag as the later child
    (merge folds it in), but `promote` writes the first. That predates this entry, and
    which meaning is right is the owner's call.

## D133. The reference prints a method's status

*Gap 29. The owner chose to print a method's status rather than drop its replacement.*

- **Before.** `MethodRef::status` stored a method's `Status` and replacement, but the
  reference printed status for functions only. A deprecated method looked like any other,
  and its replacement was stored for nothing.
- **Now.** One `status_text` gives a status as the reference shows it, for functions and
  methods alike.
  - A method's first overload line carries it in parentheses, before the doc. For
    example: ``- `{<Robot> walk int32}` → int32 *(deprecated: use `stride`)*: Walks `n`
    steps.``
  - Functions print as before (`*Native, deprecated: use `jump`.*`).
- **Checks are unchanged.** They demand only `Stub`, for functions and methods alike, as
  D-entries before this one decided.
- `docs/script-reference.md` is unchanged: no built-in method has a status. A test binds
  a type with a stub, a provisional and a deprecated method.

## D134. Promote writes what the Config reads

*Gap 32, found writing D132's test. The owner chose the Config's reading over refusing
duplicates or keeping `find()`'s.*

- **The mismatch.** A layer can repeat a tag. Merge folds the repeat into the first child,
  the later values winning, so the Config reads `(k 1) (k 9)` as 9. `promote` took each
  tag's first child, as `find()` sees one array alone, and wrote 1. Worse, a repeated
  section's own keys were never visited: `(sec (a 1)) (sec (b 2))` promoted `sec.a` and
  lost `sec.b`.
- **Now.**
  - `promote` visits every tagged child, a repeated tag's included, and keeps each path
    once (`collect_paths`).
  - It reads each path's values from the stack as the Config would see it with the source
    on top: the enabled layers below the source, then the source, merged. Scratch is
    merged over every enabled layer.
  - After a promote, the target alone reads as the stack did. The test disables the
    source and checks this.
- **Cost.** One merge of the layers up to the source per promote, a tool path; the merge
  reuses the Config's scratch (D127). In D132's driver (327 scratch leaves into local),
  release, pinned, three alternating runs:
  - time: 17.5–17.8 ms before, 18.2–18.3 ms after (+2.5%);
  - default allocations: 24,240 before, 24,577 after (+337: the merge's few, and one key
    a path in the set of paths seen).
- **Left as they are.** `layer_effect` and `diff` still list each tag's first child, as
  `find()` does. They describe a layer's own text rather than move values, and nothing
  reported a problem with them.

## D135. Three latent desyncs

*Gap 27, from the 2026-10-14 review (D116–D122).*

- **An overwriting merge left spans behind.**
  - `merge_into`'s Overwrite branch rebuilt `dst` (the incoming values, then the tagged
    children kept) but not the spans beside it. Each span stayed at its old index, now
    under another node.
  - No caller combined the two yet: `#merge` fills missing keys, and Config merges keep no
    spans. But write-back reads spans by index, so the first such caller would have
    written into the wrong bytes.
  - Now the tagged children's spans are set aside with them, and the incoming values take
    their own spans from the map.
- **An included file's nodes counted twice toward `max_nodes`.** The included file's
  parser counted every node it made. The including parser then spliced the file's
  top-level nodes in with `push`, which counted them again. A file of 10 nodes included
  under `max_nodes = 10` failed. Splicing now passes `counted`.
- **A source map read again kept the old text.** `record_text` kept the first text of a
  file it had seen, so a map reused across reads of a changed file returned text that no
  longer matched its spans. It now replaces it.
- **Tests:** one each, and each fails against the previous code.

## D136. Six duplications, each now written once

*Gap 28, from the 2026-10-14 review.*

Each pair below did the same thing in two places, so a fix in one could miss the other.
Behavior is unchanged and the existing tests cover each site.

- **Path tokenizing.** `Path::parse` and `Path::matches` read a path's segments alike:
  quotes, separators, a trailing separator, and an all-digits name as an index. Both now
  read through `next_segment` and `is_index`.
- **`LoadSession`'s options.** Its copy and move constructors and assignments each copied
  the same five public fields. They now call `copy_options`, so a sixth option is added
  in one place.
- **Pack and origin registration.** The Parser registered a pack or an origin its own way,
  and a cache's replay did it through `SessionAccess`. Both now use
  `SessionAccess::add_pack` and `add_origin`; `add_pack` returns the pack's index, which
  the Parser keeps.
- **Locale-neutral `%g`.** `format_double_fallback` and `float_to_decimal_double` each
  printed with `%g` and replaced the C locale's decimal point by hand. Both now print
  through `print_g`.
- **The arity message.** "`'f' takes 2 arguments, given 3`" was assembled at five sites:
  calls, script handlers, `get` and `set`, and two checks. `arity_message` builds it.
- **An array's node offset.** The cache re-derived where an array's nodes start, which
  must match `Array`'s layout. It now uses the new `Array::nodes_offset`, which `bytes()`
  and `data()` share.

## D137. Build time: doctest and the counter compiled once, bench_call in parts

*Gap 30, from the 2026-10-14 review.*

- **doctest's implementation** was compiled twice, about 5 s each at `-O3`: once in
  `doctest_main.cpp` and once in `tests/alloc/main.cpp`, whose `main` installs the
  allocator first.
  - It is now compiled once, in `tests/doctest_impl.cpp` (the `baker_doctest` library).
  - `doctest_main.cpp` and the allocation tests' main are mains only, about 0.4 s each.
  - The stacks' doctest library builds both files.
- **The allocation counter** was compiled into seven targets. It is now one OBJECT library,
  `baker_alloc_counter`, which every test and benchmark links.
- **`bench_call.cpp`** was one 23.9 s unit: binding a type costs the compiler about
  0.17 s, and the benchmark binds 128 of them (64 types with 32 methods, 64 with one).
  - Making the method count a run-time value would not have helped: the two sets still
    need distinct types.
  - The types now live in `bench_call_wide.hpp` and build as four generated units of 32,
    in parallel, each about 5.7 s. `bench_call.cpp` itself takes 3.2 s.
  - The objects are made in the same order as before, so the benchmark is unchanged.
- **Measured.** Clean release builds with tests and benchmarks, against D136, on this
  four-core machine:

  | | before | after |
  |---|---:|---:|
  | longest single step | 22.5–25.5 s | 7.0 s |
  | compile time summed over every step (from ninja's log, per build) | 194 s | 188 s |
  | `ninja -j4`, wall | 49.8–50.8 s | 46.0–48.6 s |

  - At four cores the build is bound by the total, so wall time moves little.
  - With more cores the longest step bounds it, and that step is 3.6 times shorter.
  - Splitting `bench_call` repeats its headers four times (about +2.4 s of CPU). The
    doctest and counter changes save more than that.

## D138. Content updates: the owner's decisions on the research's findings

*From `dev/background/content-updates.md`, which measured twelve scenarios of title
updates, DLC, live ops and mods in development and shipping builds, and the delta cost of
text against `.datb`. The owner decided each finding (gaps 33–43). Each item below becomes
its own D-entry, with tests and numbers, when it is built.*

- **Gap 33, stale caches in shipping: check, fall back to the text.**
  - Shipping compares the hashes a cache recorded for the macros its load began with
    (`before`, D72) against the session's. This needs no file I/O.
  - On a mismatch it reads the text if present. Otherwise it refuses with a located error
    naming the package.
  - This changes D70 Q2 ("shipping trusts the cache") for this one check.
- **Gap 34, delta patching: a delta-friendly cache format.**
  - The `.datb` layout changes so that an edit stays local. Candidates are:
    - source-order layout;
    - offsets relative to the referencing node or the section;
    - one table of contents and the symbol table at the end;
    - no padding that moves.
  - It is measured against this note's xdelta and 1 MB chunk tables.
  - This is a format change (`kVersion` 5) and a design note before code (CLAUDE.md).
- **Gap 35, removal: a delete marker.** A reserved form in a layer removes that key or tagged
  child from the layers below during the Config merge, and shows in `diff` and
  `layer_effect`. The spelling is decided in its design note.
- **Gap 37, order: `insert_layer` before or after a named layer.** It re-reads the layers
  above it, as `remove_layer` does.
- **Gap 36, value lists: keyed tables are the convention.** The cookbook documents keyed
  children for anything packages extend. There is no new syntax.
- **Gap 38, shapes: harder packs' shapes hold.** A softer pack may add shapes and fields. A
  range it widens, or a type it changes, on a harder pack's shape is reported, and the
  harder declaration stays in force. This extends D80's one-way rule to D84's shapes.
- **Gap 39, script lifecycle: script leaves with its layer.** The Context records which layer
  defined each function and handler. Removing the layer removes them, and an earlier
  definition (native, or a lower layer's) comes back.
- **Gaps 40–43, all taken:**
  - cache names from the normalized path, with "no cache for X" said on fallback;
  - a located warning when a pack's `requires` is not loaded;
  - versions in pack declarations and in what they require, checked like `requires`;
  - a session option that refuses caches (text-only reads), plus a documented rule that
    mod loaders accept text only.
- **Order of work:**
  1. Correctness first: gap 33.
  2. The small API and convention items: 40, 41, 43, 36.
  3. Layer semantics: 35, 37, 38, 39.
  4. Versions: 42.
  5. The cache format redesign last, because it is the largest: 34.

## D139. Shipping checks a cache against the session, and falls back to the text

*Gap 33, as D138 decided. This changes D70 Q2 ("shipping trusts the cache") for this one
check.*

- **The failure.** A title update that changes a base macro ships a new base cache, but a
  DLC's cache, baked against the old base, kept the old values in a shipping build:
  measured, the base's sword read 12 and the DLC's axe 10, with no warning
  (`dev/background/content-updates.md`, scenario 11).
- **Now.** `fresh()` is split in two.
  - **`begins_alike`** checks what the recorded load began with: the macros and flags
    (`before`), the pack levels, and the files `#require` had read. All of it is in
    memory, so no file is read.
  - **The rest** of `fresh()` re-reads the recorded files.
  - **Development** checks `begins_alike` first, so a session that differs no longer
    re-reads every file to find out.
  - **Shipping** (`read_cached`, and a Config's `cache_dir` reads) runs only
    `begins_alike`, through `detail::read_shipped`:
    - a cache for this session is used;
    - otherwise the text is read;
    - when a cache exists but was baked for another session and there is no text, the read
      is refused (`ErrorCode::Refused`, located at the cache). The message names what to
      check: macros, pack levels, or required files.
  - Shipping still does not re-read the files a cache recorded: an edited text with
    unchanged macros keeps its cache, as before. That is the decided scope (no I/O).
  - A cache baked without a recorded load has nothing to check and is still trusted.
- **Measured.**
  - **The research's driver** (title update, then shipping): with the text shipped, the
    DLC now reads 12. With caches only, the layer is refused with the located error.
  - **Cost** (`read_cached` of a small file in an optimized shipping build, pinned, best
    of 9 × 200 reads, three runs):

    | | before | after |
    |---|---:|---:|
    | no macros | 2.88–2.96 µs | 3.04–3.13 µs |
    | 200 macros | 8.63–8.72 µs | 18.27–18.64 µs |

  - About 50 ns per macro per layer read. That is 0.2 ms for twenty layers over 200
    macros, at load.
  - The local matrix's `ship` configuration sets no build type and is unoptimized (about
    10 times slower here). These numbers come from a Release shipping build made for the
    purpose.
- **Test:**
  - a DLC cache baked with `DMG` 10 is read for a session where `DMG` is 12, and gives 12
    in both builds;
  - in shipping, the same read with the text deleted is refused, and with a matching
    session it uses the cache.

  It fails against the previous code: shipping returned 10.

## D140. A cache is named by the normalized path, and a shipping fallback says why

*Gap 40, as D138 decided.*

- **Names.** A Config named a layer's cache by the hash of its path string as written, so
  `dlc/axe.dta`, `./dlc/axe.dta` and `dlc/../dlc/axe.dta` were three caches. The bake
  machine and the game had to agree byte for byte, and a DLC installed under a
  differently spelled path missed its cache (research scenario 12). The name now hashes
  the normalized path.
  - Every existing cache name changes once. Development rebuilds; shipped caches must be
    re-baked (breaking changes are allowed).
- **Saying why.** When shipping reads the text instead of a cache, it now adds a warning to
  the session, located at the cache:
  - "no usable cache for X: <reason>" when the cache is missing, damaged, or of another
    format;
  - "... was baked for other macros, pack levels, or required files" when D139 set it
    aside.

  A Config forwards session warnings to its warning handler, as it does the one-way rule's
  (D80). When the text cannot be read either, the error carries both reasons.
  - New: `SessionAccess::add_warning`.
  - Development stays silent: it rebuilds caches as part of its work.
- **Tests:**
  - in development, a layer loaded under two spellings of its path writes one cache;
  - in shipping, the missing-cache and stale-cache fallbacks warn, and with no text the
    error names the cache.

  The naming test fails against the previous code: two caches.

## D141. A pack whose required pack is not loaded is warned about

*Gap 41, as D138 decided.*

- **Before.** `(pack expansion (level dlc) (requires season_pass))` was recorded and never
  checked. A DLC whose prerequisite was not installed loaded silently (research
  scenario 7).
- **Now.** A pack's `requires` is checked once its file has been read, so the cookbook's
  pattern of declaring a requirement and then `#require`-ing it on the next line is
  satisfied.
  - **What counts as loaded:** any pack the session has registered, from a layer below or
    earlier in the read.
  - **When one is missing:** a located warning, at the declaration's line, "pack
    'expansion' requires 'season_pass', which is not loaded", goes to `warnings()`. A
    Config forwards it to its warning handler, as it does the one-way rule's (D80). The
    load still succeeds: the rule warns and never fails.
  - **A cache load** replays its packs and then checks the new ones, at line 1, because a
    cache keeps no lines.
  - One helper, `SessionAccess::warn_missing_requires`, serves both paths.
- **Test:**
  - the cookbook pattern gives no warning;
  - an unmet requirement warns at `expansion.dta:2`;
  - both behave the same loaded from a cache.

  It fails against the previous code, which never warned.

## D142. A text-only session for mods, and keyed tables as the content convention

*Gaps 43 and 36, as D138 decided.*

- **`LoadSession::text_only`** (gap 43) refuses every cache.
  - `read_cache` and `read_cache_bytes` return `ErrorCode::Refused` ("... is a cache, and
    this session reads text only").
  - `read_cached` and a Config's `cache_dir` read the text instead, with D140's warning in
    shipping.
  - Copies of the session carry the option: it is one of the public options
    `copy_options` copies (D136).
  - **Why:** a cache is a memory image whose offsets a forged file can point anywhere
    (D71), while the parser takes any input without crashing. A loader of content from
    outside the game's own packages (mods, user files) sets it. The cookbook states the
    rule.
- **Keyed tables** (gap 36): the cookbook's new section on content packages makes keyed
  children the convention for anything packages extend.
  - There is no new syntax or check. Replacing a value list is also the normal, intended
    way a patch changes a value, so a warning could not tell the two apart.
  - `layer_effect` already lists what a layer replaces.
- **The same section** says how a game stacks its packages:
  - optional DLC layers, with fallbacks in code;
  - title updates change values, not the macros below them (research scenario 4);
  - declare `requires` (D141);
  - mods are text.

  The cache section now describes D139's shipping check and D140's names.
- **Test** (text-only): `read_cache` and `read_cache_bytes` are refused, `read_cached`
  reads the text, and a copy of the session refuses too.

## D143. A layer removes a key with `(key #remove)`

*Gap 35, as D138 decided. The owner chose the spelling: the marker sits in the key's own
array, as Module Manager's `!NODE` sits on the node.*

- **Syntax.**
  - `#remove` is a directive the parser accepts only as a tagged array's one value:
    `(enemies (exploit_boss #remove))`.
  - It is stored as the reserved symbol `#remove`.
  - `(a #remove 1)`, `(a 1 #remove)`, `(#remove)`, a bare `#remove` and `{f #remove}`
    are located errors: "#remove is written as a key's only value: (key #remove)".
  - The printer writes the symbol back as `#remove`, so text round-trips.
- **Semantics** (Config layers only):
  - In an Overwrite merge, an incoming `(key #remove)` removes every child tagged `key`
    from the layers below, with its spans. Removals are applied after the rest of the
    level is merged, so the tag index stays valid.
  - A key the layers below lack removes nothing.
  - FillMissing (`#merge`) ignores the marker.
  - What a layer adds to the stack never carries a marker. An appended subtree holding one
    is copied without it (`without_removals`), so a bottom layer's markers, or one inside
    a key new to the stack, never reach the merged tree.
  - Removing the layer brings the key back. A layer above may set it again.
- **`Array::has_removal()`**: a flag set by `finish()` when an array is a marker or holds
  one at any depth. The merge copies a subtree only when the flag says it must, so data
  without markers pays one flag test per appended subtree. The flag is in the array
  header, so caches keep it (no format change).
- **Tools.**
  - `layer_effect` and `diff` list a removal with the value `#remove`, and `below` shows
    what it removed.
  - `promote` refuses a removal leaf with a located message, because writing
    `(key #remove)` beside a key's children would not parse.
  - Write-back never produces a marker.
- **Cost.**
  - `bench_parse` (4.2 MB corpus, callgrind): 4,131.2M → 4,177.3M instructions (+1.1%),
    29.5M of them in `finish()`.
    - A first version tested each child separately and cost +4.0%.
    - The flag is now ORed in the pass that already reads each child's height.
  - Pinned wall-clock runs read 101–126 MB/s for both builds, so noise exceeds the
    difference.
  - The merge benchmark is unchanged in kind: one flag test per appended subtree.
- **Tests:**
  - research scenario 5: the debug menu flag, the exploit boss and a whole `cheats`
    section are removed;
  - `layer_effect` shows a removal and what it removed;
  - a DLC above sets a removed key again, and removing the layer restores the keys;
  - a bottom-layer marker and a marker inside a new key are absent from the tree;
  - a cache round trip keeps the flag and still removes;
  - the bad forms are errors, the marker prints back, and `#merge` ignores it.
- **Fuzzer finding (PR #17).** A quoted `'#remove'` anywhere else is an ordinary symbol, but
  `to_dta` printed it bare, which the reparse refused. Now `#remove` prints bare only as
  a parenthesized array's second of two nodes after a symbol, where the parser takes it,
  and quoted elsewhere. The input is `tests/fuzz_regressions/quoted_remove_symbol.bin`.

## D144. A layer can be placed below or above another

*Gap 37, as D138 decided. The owner chose `LayerOptions` over a separate `insert_layer`.*

- **Before.** `push_layer` always put the layer on top. A title update that fixes a DLC's
  value lost when the DLC was installed, and so pushed, after it (research scenario 3:
  140 instead of 141).
- **Now.** `LayerOptions::below` and `::above` name the layer to place the new one under or
  over.
  - `"scratch"` as the anchor means the top, as does no anchor.
  - An unknown anchor is `NotFound`. Both at once is refused.
  - The views are read at the push and cleared before the options are kept (`placement`),
    so a layer never holds the caller's strings.
- **Re-reading.**
  - A file layer placed under others is read with the session below its place. The layers
    above are then read again, all or nothing, as `remove_layer` does, because they read
    with the macros below them.
  - An overlay adds no macros, so placing one re-reads nothing.
- **Test:**
  - scenario 3: a DLC pushed `below` the title update now reads 141, and keeps its other
    keys;
  - a layer placed `above` the DLC defines `HARD`, and the layer above it is re-read and
    takes its `#ifdef HARD` branch;
  - overlays placed below the base and below `scratch`;
  - the two refusals leave the stack unchanged.

## D145. A softer pack may narrow a harder pack's shape, not loosen it

*Gap 38, as D138 decided. This extends D80's one-way rule to D84's shapes.*

- **Before.** Shapes merge as data (D84), so any later layer could retune them. A mod that
  redeclared `(speed int (range 1 1000))` silenced the base game's range check (research
  scenario 9).
- **Now.**
  - **`Set::add(tree, report, packs)`.** With a session's packs, a field declared again by
    a softer pack (a higher rank) than the one that declared it is held to the harder
    declaration.
    - It may narrow a range or add metadata.
    - Widening or dropping a range, changing the type (or list element, or shape), or
      making a required field optional is a located warning. The harder declaration stays
      in force.
    - A harder pack above a softer one may change anything.
    - Files that declare no pack are unconstrained, as the one-way rule leaves them.
  - **`shape::validator(cfg)`** replaces `validator()`. It reads the shapes of each
    enabled layer bottom to top, with the Config's read session (D110), and checks the
    merged root against them. Before, it read the merged root's shapes, where a
    declaration a later layer overrode was already gone.
  - All callers (stacks, the ImGui harness, tests, `language.md`) pass the Config.
- **`Config::layer_root(name)`**: a layer's own tree, before any merge; null for an
  unknown layer and for scratch. The validator reads it.
- **Test** (packs `game` over `mod`):
  - a mod widening `speed`'s range and making `name` optional is refused twice, and its
    `speed 900` is still out of the base's range;
  - a mod narrowing the range takes effect;
  - a type change is refused;
  - unpacked files behave as before.

## D146. Script a removed layer defined goes with it

*Gap 39, as D138 decided.*

- **Before.** A host ran each layer's `#autorun` commands on its Context after a stack
  change. A function or handler a removed layer had defined stayed defined: an uninstalled
  DLC's `{dlc_bonus}` still ran (research scenario 8), and a native it had
  `{override}`-n stayed replaced.
- **Now: `Context::run_autorun(commands)`.**
  - It first restores everything the previous `run_autorun`'s commands defined or
    replaced, newest first, then runs `commands` in order.
  - So after a stack change, the script state autorun made is exactly what the current
    stack's autorun makes:
    - a removed layer's functions and handlers are gone;
    - a native they overrode comes back;
    - a lower layer's definition of the same name, re-run, is the one in force.
  - A failing command does not stop the rest; the failures are returned as a list (empty
    on success).
- **How.**
  - While `run_autorun` runs, `{func}`/`{override}`, `{class}` and `{extend}` record the
    name's state before its first change: a function's overloads, tier, status and doc,
    or a class's handlers (`note_function`, `note_class`).
  - The next run restores them through `retire()`, so a body still running finishes on its
    own definition (D117's rule for redefinitions).
  - Definitions made outside `run_autorun`, such as a console's `eval` or the host's
    natives, are not recorded. If autorun later redefines one of those names, the next run
    restores it to what it was before autorun touched it.
  - Variables and objects that autorun commands made are not undone. The decision covered
    functions and handlers.
- **No Config change.** The stacks' `Live::autorun` now calls `run_autorun`. The cookbook
  and `Config::autorun()`'s comment say to.
- **Test:**
  - base and DLC autorun, then base alone: the DLC's function is gone, the overridden
    native is back, the base's `greet` is back, and the class's handlers are restored,
    with the DLC's added handler gone;
  - a console function is untouched;
  - an empty run undoes everything autorun defined;
  - a failing command is reported while the next still runs.

## D147. Packs declare versions, and a required version is checked

*Gap 42, as D138 decided.*

- **Syntax.**
  - `(version "1.2")` in a pack declaration.
  - A `requires` entry may be `(name "version")`, meaning that pack at that version or
    later: `(requires (base_game "1.2") season_pass)`.
  - A version is dot-separated integers, written as a string, a symbol, or a non-negative
    integer. A float is refused with "write a version as a string", because `1.10` would
    read as `1.1`. Anything else is a located error.
  - Versions compare part by part, numerically, with a missing part counting as 0. So
    `"1.10"` is after `"1.2"`, and `"2"` equals `"2.0"`.
- **The check** is D141's, once the pack's file is read and after a cache replay. A required
  pack that is older, or declares no version, is a located warning ("... requires 'base'
  "1.10" or later, which is "1.2""). The load goes on.
- **`Pack`** gains `version` and `requires_versions`, parallel to `requires_packs` (empty:
  any version).
- **Caches record both.** A versioned requirement is stored as `(name "version")`, and the
  pack entry gains its version. That changes the recorded load's layout, so the cache
  format is now version 5: older caches are refused, and development rebuilds them.
- **Test:**
  - a met requirement gives no warning;
  - `"1.10"` against `"1.2"` warns, part by part;
  - an integer version satisfies `"1.9.3"`;
  - a pack without a version warns;
  - four malformed declarations are errors;
  - a cache keeps the versions and checks them on replay.

## D148. The cache is laid out for delta patches

*Gap 34, as D138 decided: the owner chose a delta-friendly `.datb` over text-only updates or
an immutable base cache.*

- **Before.** A cache was a memory image of absolute offsets: arrays breadth first, then the
  strings, then a symbol table indexed in order of first use. One new array, string or
  symbol moved what followed it, and every offset or index that pointed past it changed.
  An inserted section rewrote all ten 1 MB chunks of a 9.6 MB cache, a 135 KB xdelta
  patch where the text's was 138 bytes (content-updates.md).
- **Now: format version 6, in source order, with nothing absolute in it.**
  - Each array's record (its header, tag run and nodes, as before) is followed by what its
    nodes hold, in order: a string inline, a child array as its own record and what follows
    it. The loader walks the records in the order they were written and points each array
    or string node at the next record, so those nodes hold 0 in the file.
  - A target the tree shares, written before, is the distance back to it from the walk's
    point.
  - A symbol, var or file is the 64-bit hash of its name. The table at the end is sorted
    by home slot, then by hash, so the same names make the same table in any order, and a
    new name moves only its own run of slots. Two names that hash alike refuse the write.
  - A line is the difference from the line of the array before it. Block fields and tag
    runs are 0; the loader sets them, the tag run from each child once it is whole.
  - The loader keeps the arrays it is inside on a stack of 256 frames, which spills to the
    session's allocator only for deeper trees.
- **Patches** (`content-updates.md`'s file, 12,000 sections, every variant baked under one
  path; `xdelta3 -9`, and 1 MB chunks that differ at the same offset):

  | Change | Text | Format 5 | Format 6 | Format 5 chunks | Format 6 chunks |
  |---|---:|---:|---:|---:|---:|
  | one float value | 62 B | 214 B | 159 B | 3/10 | 3/10 |
  | one longer string | 161 B | 2,841 B | 286 B | 6/10 | 7/10 |
  | a key the file never had | 107 B | 85,634 B | 323 B | 10/10 | 7/10 |
  | insert a section | 138 B | 134,918 B | 352 B | 10/10 | 10/10 |
  | append a section | 260 B | 128,669 B | 339 B | 10/10 | 10/10 |
  | remove a section | 61 B | 119,407 B | 291 B | 10/10 | 10/10 |

  A chunked store that compares at fixed offsets still sees every chunk after an insert
  move, as it does for the text. A store with content-defined chunks, or a binary diff,
  sends about what the text's patch sends.
- **Size.** 9,994,400 bytes against 9,566,304 (+4.5%: the symbol table's 16-byte slots at
  half load). Compressed it is smaller, since offsets no longer make every payload unique:
  gzip -9 469,444 against 1,047,693, xz -9 264,616 against 453,956.
- **Load: 4–15% slower,** measured against D147's commit on the same machine with the same
  files (release, pinned to one core):
  - this file's cache, best of 3×15 loads: 3.47 against 3.71 ms; 81.5M against 97.3M
    instructions for three loads (cachegrind);
  - `bench_cache`, `read_cache` from a file: 2.00 against 2.10 ms (1.2 MB of text) and
    7.4–7.9 against 8.2–8.6 ms (4.2 MB, whose sections are mostly symbols);
  - the cost is the symbol lookup, a probe from the name's home slot where format 5 indexed
    a table, and the walk's stack. A first version, which visited every node twice, was
    +19% on this file; one pass and a hoisted mask brought it here.
  - `write_cache`: 14.0 against 7.6 ms (1.2 MB), 44.1 against 50.5 ms (4.2 MB).
  - `bench_cache`'s "Config layer, cache_dir, fresh cache" row read 33–38 against 56 ms at
    4.2 MB, with the same instructions (callgrind, +1.7%) and the same simulated cache
    misses. That is glibc's dynamic mmap threshold: the 22 MB buffers sit near it, and the
    larger cache tips them to fresh mappings and page faults. With
    `MALLOC_MMAP_THRESHOLD_` pinned high the row reads 21.0–24.1 against 20.5–21.4 ms, and
    pinned low 69 against 74 ms.
- **An update bakes under the base's path.** Every array names its file, by hash now, so a
  cache baked from `d_value.dta` differs from one baked from `d_base.dta` in every array.
  The cookbook says so.
- **Test:**
  - an edit's locality: inserting a section into 60 leaves 677 of 678 32-byte blocks of
    the old cache somewhere in the new one (format 5: 289 of 672);
  - names that differ only by length and a first byte (`''`, `'\x01'`) hash apart. The
    fuzzer found them colliding: the checksum started from the length, which a first byte
    equal to it cancelled. It now folds the length in after the bytes, which also changes
    `content_hash` (format 6 rebuilds every cache anyway);
  - a 300-deep tree round-trips, past the loader's inline stack, checked without recursion
    (a 600-deep check overflowed MSVC's debug stack in its recursive helpers);
  - the existing tests of sharing, damage, and every corpus file loading as its text did.

## D149. A Config reads a layer's cache straight into its arena

*The owner's pick after D138: D148's benchmark showed a cached Config layer at 33–55 ms
where `read_cache` took 8 ms on the same 22 MB cache.*

- **Before.** A Config wraps its session's reader so that each layer records the text files
  it read, for reload. The cache file went through that wrapper too, which made the cache
  look like a reader's file rather than the disk's, so it was copied four times:
  - `read_disk_file`'s 64 KB buffer;
  - the Config's `scan` buffer;
  - a fresh string in `open()`;
  - the fresh arena.
  The two fresh 22 MB buffers also took page faults, more so when glibc's mmap threshold
  tipped them to new mappings (D148).
- **Now.** When the Config's own reader is the disk's, `read_through_cache` passes
  `from_disk`, and `open()` reads the cache file with `fopen` straight into its arena, as
  `read_cache` does.
  - The text files the freshness check reads still go through the wrapper, which records
    them. The wrapper never recorded the cache file.
  - A Config with a custom reader, such as a pack file system's, still reads the cache
    through that reader.
  - A cache read from disk is no longer timed as a read, so a reload outside edit mode
    counts it in `ReloadRecord::parse_ns`.
- **Benchmarks** (`bench_cache`, release, pinned to one core, three runs each, against
  `main` on the same machine):

  | Row | 1.2 MB text | 4.2 MB text |
  |---|---:|---:|
  | Config layer, fresh cache, before | 4.2–4.6 ms | 47–55 ms |
  | Config layer, fresh cache, now | 2.6–3.1 ms | 11.6–14.4 ms |
  | the same with `MALLOC_MMAP_THRESHOLD_` pinned high, before | 4.2–4.6 ms | 20.8–24.9 ms |
  | the same, now | 2.6–3.1 ms | 11.1–14.3 ms |
  | `read_cache` alone (unchanged) | 2.0–2.2 ms | 8.4–9.1 ms |

  What remains above `read_cache` is the freshness check, which reads and hashes the
  4.2 MB text, plus the layer's merge.
- **Test:** a Config with a logging reader asks it for the cache once and the text once
  (freshness). A Config with the disk's reader loads the same values from the cache.

## D150. Releases publish the core library to github.com/zach/baker

*The owner asked for a process that publishes the core library alone to a separate
repository, tagged with semantic versions from 0.1.0, by an automatic process that runs only
when asked. Their choices: library, tests, examples and user docs ship; citations are
stripped on publish; one commit per release; a hand-run GitHub Actions workflow; the
LICENSE names Zach Baker; notes come from CHANGELOG.md; the public repository runs CI of its
own. The process is `dev/releasing.md`.*

- **What ships** is `tools/release/manifest.txt`. It ships the library, `tests/`, `fuzz/`,
  `examples/`, `bench/`, the tools the build and tests run, and the four user docs, with
  `tools/release/public/` laid over it (a trimmed CI workflow, a `.gitignore`). It leaves
  out `stacks/`, `.claude/`, `CLAUDE.md`, `dev/spec.md`, this file, `dev/background/`,
  `dev/allocation-review.md`, `tools/release/` and the dev-only tools.
- **Citations.** `publish.py` strips parentheticals made only of citations (decision
  numbers, spec sections, background notes, gap numbers) and keeps the words of mixed ones.
  A citation that began a line hands its punctuation to the line before, and a comment that
  was only a citation goes. A published line that still names what the release leaves out
  fails the release.
  - The first dry run left 34 such lines, citations in running text or wrapped across lines.
    They were reworded here. `write.hpp` now lists the values the printer cannot spell
    instead of pointing at D13.
  - 417 lines change on the way out. The stripped tree passes clang-format and builds, and
    all 17 tests pass on it alone.
- **Guard.** `publish.py check` (CI's "release dry run" job, `tools/local_matrix.sh`)
  prepares the release at the declared version on every change. A sentence the release
  could not publish therefore fails where it is written, not on release day.
- **History.** Each release is one commit on zach/baker's `main`, the child of the release
  before, titled "Baker X.Y.Z" with the changelog entry as its message. It is tagged
  `vX.Y.Z` and published as a GitHub release. The first release follows zach/baker's
  initial commit, whose LICENSE already names Zach Baker; baker-dev's LICENSE now matches it.
- **Versions.** `publish.py bump` sets the version in CMake, `version.hpp`, `version.cpp`
  and the README's `FetchContent` tag, and opens a changelog entry. A release refuses a tree
  whose version files disagree, a missing or TODO entry, or a version not above the newest
  tag. The tree now declares 0.1.0, ready for the first release.
- **The workflow** (`.github/workflows/release.yml`, `workflow_dispatch` only, from `main`):
  - `prepare` builds and checks the tree;
  - `verify` builds and tests it alone with GCC, Clang with sanitizers, shipping and MSVC,
    and checks its format;
  - `publish` commits, tags, pushes and creates the release, only with *publish* checked,
    through the `release` environment the owner can gate with an approval. It needs the
    `BAKER_PUBLISH_TOKEN` secret.
- **Agents** start, prepare or publish a release only at the owner's explicit request
  (CLAUDE.md).

## D151. Integrations stay outside Baker, and their needs cross as requirements

*The owner plans to try Baker with copyleft engines, source-available systems such as
SpacetimeDB, and commercial offerings, and asked how to do that without encumbering
Baker's license or making it look derived from what motivates its features.*

- **Policy: `INTEGRATIONS.md`,** at the top level. Its rules:
  - dependencies point one way, from an integration to Baker;
  - each integration lives in its own repository, licensed as its target requires, and
    private when it touches confidential material;
  - needs cross into Baker as requirement notes in Baker's terms, never as code;
  - facts may cross, expression may not;
  - confidential information stays in the integration's repository;
  - Baker's record states its own general reasons;
  - provenance is kept: a Developer Certificate of Origin sign-off for contributions from
    anyone but the owner, and integration work in separate sessions from Baker work;
  - names are used descriptively.
- **Mechanisms: CLAUDE.md's "Integrations" section.**
  - No dependency on a restrictive target here, even an optional one.
  - Features are built from the requirement note alone, tested against a mock host.
  - A Baker session that drifts into an integration's code or confidential material stops
    and asks for the work to move.
  - Records are written in Baker's terms.
  - When in doubt, nothing crosses.
- **Template: `tools/integration-template/`,** to start an integration repository. It holds
  a README with a license notice and no-endorsement line, a CLAUDE.md for agents working
  there, and `requirements/0000-template.md`, the requirement note. A note states the need,
  the general use case, the constraints, the workaround today, and an affirmation that it
  holds nothing from the target.
- **Not published.** `INTEGRATIONS.md` and the template describe how baker-dev is worked on,
  so the release manifest leaves them out, as it does CLAUDE.md. The owner chose no
  forbidden-terms check in the release.

## D152. Documentation is split into docs/ for users and dev/ for development

*The owner asked for user and development documentation in separate folders, so that a
release ships the user side whole. They chose `dev/` at the top level for the development
side.*

- **`docs/`** holds the user documentation: `language.md`, `cookbook.md`,
  `script-reference.md` and `check-json.md`. The release manifest ships `docs/**`, so a new
  guide ships without a manifest change.
- **`dev/`** holds the development documentation, which never ships:
  - `decisions.md` (this file);
  - `spec.md`;
  - `background/`;
  - `allocation-review.md`;
  - `releasing.md`;
  - any milestone plan.
- Every reference to a moved document was rewritten, in code comments, CLAUDE.md, the
  skills, the stacks' docs and the decision records themselves. The publisher's citation
  patterns now read `dev/`. The release check refuses a published line that names `dev/`,
  except a path such as `/dev/null`.

## D153. Integrations to pursue: shared Baker features first, then the agent bridge

*The owner asked for a competitive analysis of Baker against the data, tuning and scripting
systems of larger engines and services, a choice of the most valuable integrations, and
critiqued plans for them. The analysis is `dev/background/integration-landscape.md`; the
plans are `dev/integration-plans.md`.*

- **Finding.** No engine, service or library surveyed ships one-line write-back of a value
  tuned live, per-value provenance, or one stack for local and live layers. The pairings
  that would show this best need the same few Baker features, so most of the work is
  Baker's own and the integrations stay thin.
- **Chosen integrations:** an agent bridge (MCP), editor tooling (tree-sitter and an LSP
  driven by `check`), Godot through GDExtension, and published live-ops overlays. Unreal,
  a spreadsheet round-trip and a Tracy adapter were considered and deferred.
- **The owner's choices:**
  - Start with the shared features E1 (`explain`), E2 (a JSON reply form and the Config's
    tools as script functions) and E3 (a machine-readable reference), then plan A, the
    agent bridge, with its evaluation on the stacks.
  - Each integration lives in its own repository from `tools/integration-template/`,
    including the MIT-only ones (`INTEGRATIONS.md`, rule 2).
  - E2's reply form and `bind_config_tools` ship in the published library.

## D154. `Config::explain`: a path's whole layer chain

*E1 of the tool surface (`dev/tool-surface-plan.md` §1), the first step D153 chose. Tools,
editors and agents needed every contributor to one value; `source()` names the winner
only, and `layer_effect` works one layer at a time.*

- **API.** `Config::explain(path)` returns `List<ExplainEntry>`, bottom to top. Each entry
  has `layer`, `value` (packed as `layer_effect` packs it), `source` and `standing`:
  - `Wins`: the value `get` returns;
  - `Shadowed`: overridden or removed from above;
  - `Removes`: `(key #remove)` at the path or an ancestor;
  - `Disabled`: a disabled layer, or disabled scratch, that has the path.
- **Rules.**
  - The walk goes top down: scratch, the layers, then the code default. The first enabled
    contributor with a value wins, or with a marker removes. Every enabled one below it
    is shadowed.
  - A layer's value is what `supplier()` already decides, so the winner is the layer
    `source()` names. A test checks this, and the value against `get`, for every leaf of a
    three-layer stack with a removal.
  - An ancestor's marker is found by resolving the path's prefixes in each layer. The
    marker's own line is its source.
  - A tweak at the path adds a first entry, layer `code`, holding its default. It wins only
    when nothing above sets the path. This needed `TweakBase::default_values(ValueList&)`,
    a second virtual beside `values`; the tweak read is unchanged.
  - A path that names arrays of arrays is refused ("holds arrays, not values: explain a
    leaf"). A path nothing sets fails as `get` fails.
  - The marker symbol prints quoted when it stands alone, `'#remove'`, as D143 has it.
- **Cost.** Tool path. It allocates its result, and the work is one resolve per prefix per
  layer. It is available in shipping builds, as `source()` is.
- **Tests:**
  - `tests/data/test_explain.cpp`: overrides, an index path, removals of a key and of an
    ancestor, a key set again above a removal, a tweak's default alone and shadowed,
    refusals, a disabled layer and scratch, and the agreement with `source()` and `get`.
  - `baker_alloc_tests`: a Config answering `explain` through its own allocator.
- **Core:** 11,989 → 12,085 lines.

## D155. `eval_request` and the reply form `baker.reply/1`

*E2a of the tool surface (`dev/tool-surface-plan.md` §3). Every tool that drove the
console parsed `=> value` text and prose errors. The owner chose JSON for request-form
lines with the human reply kept for bare ones, and keyed arrays projected to objects.*

- **API.** `eval_request(ctx, line, sink)` in `baker::script` writes one JSON line and never
  fails.
  - A request is `(ID {command})`, with ID an int, symbol or string, echoed back.
  - Any other line is evaluated whole, as `eval(text)` does, with a `null` id.
  - A line that does not parse gets an error reply.
  - The tree is built from the Context's allocator, as `eval(text)` builds it.
- **The reply** (`docs/reply-json.md`):
  - On success: `text`, the printed result and the authority, and `value`, a JSON
    projection.
  - On failure: `error` with `code`, `file`, `line`, `path`, `message`, and the script
    `stack`.
  - Baker reads no JSON. Requests are Baker text.
- **The projection.**
  - A keyed array, whose children after an optional leading symbol are all arrays headed by
    distinct symbols, is an object. Its leading symbol is dropped, and keyed children nest.
  - Floats use the printer's shortest form, which is valid JSON; a non-finite float is
    `null`.
  - The first version projected a keyed child's rest as an array, so
    `(cfg (box (width 2)))` read as `{"box":[["width",2]]}`. The tests caught it: a child
    that is itself keyed is now an object.
- **The console.** `examples/remote-console` answers a line beginning with `(` through
  `eval_request`, and any other line as before. Replies still end with an empty line, so
  clients frame both alike. The stacks build this console, so their games answer requests
  too.
  - `stacks/tools/console.py` sends `(N {command})`, parses the JSON, prints `=> text` or
    the error with its stack, and keeps its exit codes (1 for an error reply, 2 when nothing
    listens).
  - `--json` prints the raw replies.
- **Not fuzzed.** The fuzz harness stays data-only. The parse is fuzzed already, and
  fuzzing evaluation would run arbitrary script.
- **Tests:**
  - `tests/script/test_request.cpp`: ids of each kind, bare lines, every projection rule
    (nesting, null rests, repeated tags, ordered lists), an error two script frames deep,
    a parse error, and escaping onto one line.
  - The remote-console example's CTest checks a JSON reply. A deliberately wrong id was
    seen to fail it.
- **Core:** 12,085 → 12,229 lines, the JSON move included.
- **Also in this step:** the JSON writing helpers moved from `reference.cpp` to `data/text`,
  shared by all three libraries. `check`'s bytes are unchanged.

## D156. `bind_config_tools`: the Config's tooling as script functions

*E2b of the tool surface (`dev/tool-surface-plan.md` §4). An agent or an editor talking
to a running game needs the Config's answers (provenance, layers, live edits), not only
`eval`. The owner chose read-only tools in shipping builds.*

- **API.** `bind_config_tools(ctx, cfg, {.allow_write})` in `baker::script` returns
  `Expected<void>`. Every function is documented, so `reference` lists it and `check`
  checks calls to it. Results are data, which `eval_request` projects to JSON.
  - **Every build:** `config.get`, `config.source`, `config.explain`, `config.layers`,
    `config.effect`, `config.diff`.
  - **Development builds:** `config.set`, `config.toggle`, `config.reload` (trigger
    `console`), `config.unsaved`, `config.journal [since_ns]`, `config.loop`, and
    `config.snapshot` and `config.restore` by name.
  - **Only with `allow_write`:** `config.write_back` and `config.promote`, which return the
    lines written and any refusals.
- **Arguments.** Paths and layer names may be written as symbols or strings
  (`box.width`, `"phase.2"`), through a file-local `Convert<Name>`. Binding them as
  `string_view` refused symbols.
- **Values** are packed as `explain` packs them: one value bare, several as an array.
  - The journal's `before` and `after` first came out as one-element lists; they are now
    packed the same way and left out when there is no value.
  - `config.get` is the entry `explain` says wins, so it agrees with `get` (D154's test).
    The code default does not count: an unset path is a located error.
- **State.** Named snapshots live in one block (`Rc<Tools>`), allocated from the
  Context's allocator and shared by the bound functions. It is freed with the last of
  them. `baker_alloc_tests` binds the tools, evaluates `explain` and a snapshot, answers a
  request, and checks that nothing reaches `operator new` and everything is freed.
- **The stacks** bind the tools in `Live::open`, without `allow_write`, so the console and
  `stacks/tools/console.py` can ask a running game `{config.explain p}`. Writing stays with
  the person at the panel.
- **Core:** 12,229 → 12,556 lines.
- **Shipped as one step with D155** (E2). The matrix for E2a alone ran while E2b was
  being written, so its results counted for neither, and the two went in together.
- **A test race fixed.** `TempDir` named directories with an unseeded `rand()`, so every
  test process chose the same names. Under `ctest -j`, the first script test to use one
  could delete a data test's files: the matrix's release run failed once and passed on a
  rerun. Names now carry a per-process tag from `std::random_device`.
- **Tests.** `tests/script/test_config_tools.cpp`:
  - every reading tool, against a two-layer Config on disk;
  - the JSON reply for `explain`;
  - `check` finding a wrong-arity call, and the reference listing the tools;
  - the live tools: set, unsaved, the journal, toggles, snapshot and restore, reload, loop;
  - the writers absent by default, and writing a one-line change with `allow_write`;
  - a shipping build's reading tools only.

## D157. The vocabulary as JSON: `baker.reference/1`, `baker.tweaks/1`, `baker.shapes/1`

*E3 of the tool surface (`dev/tool-surface-plan.md` §6), and the last step of the three
D153 started with. Agents, editors and engine docks need the functions, tweaks and shapes
as data. The reference was Markdown only.*

- **Three documents, three libraries** (`docs/reference-json.md`). Each is sorted, so a
  program gives the same bytes every run, and each is versioned like `baker.check/1`.
  - `write_reference_json(ctx, sink, packs)` in `baker::script` lists:
    - functions: tier, status, replacement, doc, a script function's `file` and `line`
      (already recorded on `Function`), and overloads with each parameter's type, kind
      and rawness, the result type, `min_args`, and `max_args` (`null` for a rest
      parameter);
    - types: bases, methods, properties, and script handlers;
    - script-only classes;
    - globals;
    - packs and origins, as `check` writes them.
  - `write_json(registry, sink)` in `baker::data`, next to the tweaks:
    - path, type, default, current value, bound;
    - range, step, desc, kind, group, dev_only;
    - source while bound.
  - `shape::write_json(set, sink)` in `baker::shape`: each shape's `at`, keyed, place, and
    fields.
- **A deviation from the note.** The note had `Tweak<T>` record a type name at
  construction. `TweakBase` already knows it through its `ConvertInfo`, so the new public
  `type_name()` reads that, with no new storage. The names are Baker's own (`float32`,
  `int32`), as errors print them.
- **Not in it.** JSON Schema output is left to a tool, which can derive it from
  `baker.shapes/1`. Macro definition sites need a load-path change and wait for plan B's
  go-to-definition.
- **The stacks.** `<game> reference --json` prints the three documents in one object.
  Duel's lists 57 functions, the `config.*` tools among them, 8 tweaks and 4 shapes. The
  stacks' agent docs and skill mention it.
- **Checked.**
  - `tests/script/test_reference_json.cpp`:
    - byte-stable output;
    - a native overload with an optional parameter;
    - a script function's file and line;
    - a rest parameter;
    - a type's method, property and handler;
    - a script-only class;
    - a global;
    - packs and origins.
  - `tests/data/test_tweaks_json.cpp`: the whole document, compared exactly, with a bound
    and an unbound tweak.
  - `tests/shape/test_shape.cpp`: a keyed shape's fields.
  - Python parsed all three documents as JSON.
- **Core:** 12,556 → 12,829 lines. `baker::shape`: 466 → 513 of its 600.

## D158. The check gate: report 1.1, a Config's `#autorun` script, and the stacks' `check`

*Requirement notes 0004 and 0005 from the agent-bridge integration (`baker-mcp`), which
the owner brought here and chose to take up. The design is `dev/check-gate-plan.md`.
`check` is the gate an edit must pass in the stacks' skill, in hooks and in CI. It passed
data that failed to load, missed calls inside script that `#autorun` defines, and kept
shape errors and parse errors out of its JSON.*

- **The cause of the missed calls.** `check` already finds an undefined call inside a
  `{func}` body in the trees it is given. The commands `#autorun` runs are not in the
  merged tree (D107), so checking `cfg.root()` never saw them.
- **Baker.**
  - **The Config form.** `check(cfg, ctx, report, options, extra)` checks the merged tree
    and a tree built from `cfg.autorun()`, each node keeping its file and line. It uses the
    read session as `packs` unless the options give one, and checks any `extra` trees
    alongside.
  - **New fields.** `CheckReport` gains `load`, `shape_errors` and `shape_warnings`, which
    the host fills: `baker::script` does not depend on `baker::shape`, and the load is the
    host's. It also gains `unresolved_fails`, from the new `CheckOptions::unresolved_fails`.
  - **`ok()`.** It now means no errors, no load problems, no shape errors, and, under the
    rule, no unresolved demand. Every caller in the repository still holds: the meaning
    widens only when a host fills the new lists.
  - **The JSON is `baker.check/1.1`.**
    - `passed` comes after `schema`, so a reader need not re-derive the rule.
    - `load`, `shape_errors` and `shape_warnings` take the problem form, after `findings`.
    - The pinned example changed only by these additions.
    - The text form prints them as `load:`, `shape:` and `shape warning:` lines.
- **The stacks.**
  - **`Live`** keeps the located errors of its last load: a layer that did not read, and
    each failed `#autorun` command.
  - **`check`:**
    - It uses the Config form, with scenarios and metrics as `extra`.
    - It fills `load` from `Live` and the shape lists from `shape::check`, and sets
      `unresolved_fails`.
    - Its exit status is `report.ok() ? 0 : 1`.
    - Data that does not load still prints the JSON, with `passed: false` and the error
      in `load`. The exit status stays 2, "could not load", as the note's constraint asks.
    - Standard error keeps its text for people.
  - **Validator warnings stay out of `load`.** They are the shape and call checks again,
    and are reported in their own lists.
- **Tests.**
  - `tests/script/test_check.cpp`:
    - the Config form finds demand inside an `#autorun` function that the merged tree
      alone misses;
    - the demand rule;
    - each new list's effect on `ok()` and its place in the JSON.
  - `stacks/tools/test_commands.py`, run by CTest for Duel where Python is found, on a
    copy of the data. It covers clean data, a failing `#autorun` command, a typo inside an
    `#autorun` function, a value out of range, and a parse error (exit 2 with JSON).
  - Every stack's own data still passes `check`.
- **Core:** 12,829 → 12,867 lines.

## D159. The stacks' commands for tools: `eval --json`, `sim` as JSON with `compare`, `promote --patch`

*Requirement notes 0001, 0002 and 0003 from the agent-bridge integration, which the owner
chose to take up (`dev/check-gate-plan.md` §3–5). They are the stacks' commands, not
Baker's, so Baker's code is unchanged.*

- **`eval --json`** (0001).
  - Each command is answered with one `baker.reply/1` line through `eval_request`, as a
    running game's console answers, with ids counting from 1.
  - Exit 0 when every command ran, 1 when a reply carries an error, 2 when the data does
    not load.
  - A tool now reads a headless game and a live one the same way.
- **`sim` as JSON, and `compare`** (0002).
  - **`stacks.sim/1`.** `sim --out DIR` also writes `results.json`, and `--json` prints it
    instead of the text. It holds:
    - each run (scenario, seed, steps, passed, errors, objectives), sorted by scenario,
      then seed, with objectives by name;
    - a tally per objective (passed, failed, min, median, max);
    - `status`.

    Numbers are printed as the `.dta` results print them, and a value that is not finite is
    `null` with its reason. Two runs give the same bytes.
  - **`compare BEFORE AFTER`.** It reads the `run-*.dta` files two `--out` directories
    hold, so the stacks need no JSON parser and no rerun. It prints `stacks.compare/1`.
    Per objective:
    - `moved`: `broke` (passed on a scenario and seed, now fails), `fixed`, `same`, `new` or
      `gone`;
    - each side's tally and the median's change;
    - the runs whose pass changed.

    Exit 1 when anything broke.
  - **The agent skill now uses them.** The loop saves the baseline with `--out
    runs/before` and the change with `--out runs/after`, over every scenario, then
    compares. In the bridge's evaluation, every failed run, in both arms, was a fix that
    broke another objective on one seed. `/stacks/*/runs/` is ignored.
- **`promote --patch FILE`** (0003).
  - **The promotion is real; only the write is captured.** The Config's writer captures
    each file instead of writing it (D132's hook), so nothing on disk is written, created
    or locked.
  - **The patch.** Each captured file becomes a unified diff against the file on disk,
    with paths relative to the data directory, for `patch -p1` or `git apply`.
    - Promotion is all or nothing, so on a refusal the patch is empty and the exit is 1.
    - The diff is about 90 lines in the stacks' tools: the common head and tail are cut,
      then the middle is compared line by line, then grouped into hunks with three lines
      of context.
    - A last line without a newline is marked as `diff -u` marks it.
  - **Checked.** On Duel's data:
    - the patch applies with `patch -p1` and `git apply`;
    - the patched files equal what `--write` writes, byte for byte, also when the target
      has no final newline;
    - the data directory is unchanged after `--patch`.
- **Tests.** `stacks/tools/test_commands.py` gains each case:
  - one reply line per command, the `explain` chain as JSON, an error reply, and the exit
    codes;
  - `sim --json` equal to `results.json`, byte-stable, and sorted;
  - `compare` moving nothing for identical runs, and naming the broken runs after a
    weaker fighter (exit 1);
  - `--patch` writing nothing, and its application equal to `--write`.
- **CI found a Windows case.** A Windows checkout gives the data CRLF lines, so the patch
  carries `\r` bytes in its content lines. That is still exact: applied with `git apply`,
  it equals `--write` byte for byte, also tried by converting a copy of Duel's data to
  CRLF. But the old GNU `patch` (2.5.9) a Windows runner carries asserted on it. The test
  now applies with `git apply` and falls back to `patch` only where git is absent, and the
  command's message suggests `git apply` first.
- **One commit, not three.** The three changes share `tools.cpp`.

## D160. The stacks' file clock counts from 1970: journal times read negative on Linux

*Reported by the agent-bridge session while testing the live tools: `{config.journal}`
in a stack game returned negative `time_ns`, which broke its `since_ns` filter. It is a
defect in the stacks, not in Baker.*

- **The cause.** `Live` gives the Config `file_clock_now_ns()` as its time source, so that
  edit-to-see runs from a file's save time.
  - That function shifted the file system clock by 2^62 to keep it positive.
  - libstdc++'s file clock counts from 2174, so today is about −4.65×10^18 ns there,
    beyond the shift. The value wrapped to near 2^64.
  - Script integers are 64-bit signed, so `config.journal` (D156) showed it as negative.
  - Windows' file clock counts from 1601, so Windows never showed it.
- **The fix.** `file_clock_ns` converts through `std::chrono::clock_cast` to the system
  clock: nanoseconds since 1970, positive until 2262 on every platform. A time before 1970
  is 0, which the stacks already read as unknown.
- **Checked.**
  - A live cube game's journal entry carries a positive time.
  - `{config.journal T}` keeps the entry made at T, and `{config.journal T+1}` drops it.
  - A new test in `stacks/base/tests/test_watcher.cpp` asserts the clock is below 2^63
    and within a minute of the system clock. It fails on the old clock and passes on the
    new.
- **For Baker.** A host's TimeSource is its own domain (`uint64_t`), but `config.journal`
  and `config.loop` hand times to script as `int64`. A host's clock should stay below
  2^63. The stacks' now does.

## D161. Checking a layer before it takes effect: `LayerPolicy`, `check_layer`

*E5 of `dev/integration-plans.md`, which the owner chose next. The design is
`dev/layer-check-plan.md`. A host taking a layer from outside needs, before it takes
effect, its effect and the verdicts on it, under a policy that bounds what it may change,
with a refusal that changes nothing. The hosts: a live game taking an overlay, an agent's
proposal, a mod loader, CI.*

- **API** (`config.hpp`).
  - **`LayerPolicy`** has `data_only`, `scalars_only`, `existing_only`, `warnings_refuse`,
    and `allow` (a span of path prefixes).
  - **`LayerReport`** has `effect` (as `layer_effect` reports it), `refusals` and
    `warnings`, and `ok()`.
  - **`Config::check_layer(name, tree, policy)`** checks a tree, changing nothing.
  - **`Config::check_layer_text(name, text, policy)`** reads the text first:
    - as text only, never a cache (D142);
    - with a copy of the read session, so the candidate's packs' `requires` and versions
      (D141, D147) are checked against the stack's;
    - only the warnings that read adds are reported.
  - **`LayerOptions::policy`.** With it, `push_layer`, by path or by tree, checks first and
    refuses with the first refusal and a count of the rest, changing nothing. A file
    layer's `#autorun` commands count under `data_only`.
- **The rules.**
  - The candidate's leaves are `layer_effect`'s.
  - `data_only` refuses commands, properties and variables anywhere, and `#autorun`.
  - `scalars_only` refuses a value that is not a number, symbol or string, and a removal.
  - `existing_only` refuses a path the stack does not set, and a removal.
  - `allow` refuses a path outside every prefix, compared segment by segment.
  - The validators run over the stack merged with the candidate on top; what they report
    is a warning.
  - `warnings_refuse` makes each warning a refusal.
  - Each refusal names the path and its reason, located at the array that holds it.
- **The effect is computed with the candidate on top.** A host that places a checked layer
  lower sees what the layer says, not where it would land.
- **Shipping.** It is available, as `source()` and `layer_effect` are: it is what makes
  `live_layers` safe. A test pushes a checked overlay into a frozen Config with
  `live_layers`, refuses a bad one, and rolls back.
- **Cost.**
  - **The case.** A 9.8 KB overlay changing 400 prices in a 2,000-item table (155 KB),
    with every rule on, checks in 820–900 µs (release, three runs, this container). The
    parse is 66–71 µs of that.
  - **The profile.** Callgrind puts 54% in `detail::resolve`: three lookups per changed
    value, each a linear scan of the 2,000-item array. That is Baker's lookup cost on a
    very wide table, which sorted mode exists for, and not this feature's.
  - **The path class.** It runs once per arriving layer, never per frame, so it is left as
    measured.
- **Tests.**
  - `tests/data/test_layer_check.cpp`:
    - the effect, with nothing changed;
    - each rule's refusals, located, and every rule at once passing a balance change;
    - a validator's warning, and `warnings_refuse`;
    - a pack requiring a newer base version, warned about and refused under the flag,
      while one requiring the current version passes;
    - `push_layer` refusing by tree and by file (`#autorun`) with nothing changed, and
      accepting good layers;
    - the frozen live-layers path.
  - `baker_alloc_tests` checks a layer from text through the Config's allocator.
- **Core:** 12,867 → 13,033 lines.

## D162. Published overlays: the convention, and the live-ops example on E5

*Plan D's Baker side (`dev/integration-plans.md` §5), which the owner chose to start. The
publisher, the client helper, and the storage backends are the integration's, in
`baker-liveops`. Baker's part is the convention they share, documented, and an example
that runs it on the policy check (D161).*

- **The convention** (cookbook, "Published overlays").
  - An overlay is a pack: `(pack NAME (level live) (version N) (requires (BASE "V")))`,
    with `(origin ...)` naming the ticket and the publishing tool. The shipped data
    declares itself a pack with a version.
  - The game handles an overlay in order:
    1. **Fetch and verify.** The host fetches it and checks its hash and signature before
       Baker sees any bytes.
    2. **Stage** with `check_layer_text`.
    3. **Apply at a boundary the game chooses**, by path or through a reader, so the pack's
       `requires` and its `origin` are read with it, under the same policy.
    4. **Keep the last good one** and re-stage it at start.
    5. **Roll back** with `remove_layer`.
    6. **Retire it into source** with `promote`, once it sticks.
- **`examples/live-ops`** now runs this. It stages and applies a double-XP overlay; the
  ticket and tool show in `source()`. It refuses three others, each located:
  - a drop rate typed as a percentage, which the shape validator warns about, so under
    `warnings_refuse` it is refused;
  - an overlay made for game data `"1.1"`;
  - one that runs script.

  Then it rolls back. The shapes judge candidates through `shape::validator` inside the
  check, which replaces the example's own merge-and-check helper.
- **One limit, documented.** A tree read separately and pushed with `push_layer(name,
  tree)` carries no pack or origin: those are read with a file. So the convention pushes
  by path, or through a `LoadSession` reader that serves the fetched text by name.
- **Test.** The example's CTest pins the effect, the provenance line, each refusal and the
  rollback. Changing one expected detail was seen to fail it.

## D163. Received text as a layer: `push_layer_text`, and text that reaches no file

*Requirement note 0001 from the live-ops integration, brought by the owner. The design is
`dev/received-layers-plan.md` §3.1. A host that receives a layer's text (a live overlay,
a mod, a proposed change) had two routes, and each lost something.*
- *By path through a reader that serves the text: a Config with `cache_dir` read it through
  the cache, writing one in development and looking for one in shipping, against D142.*
- *As a tree read separately: no pack, no origin, and a policy that never saw the read's
  warnings.*

- **`Config::push_layer_text(name, text, options)`.**
  - **The read.** It reads the text as a file layer is read: with a copy of the session
    below, so its pack, `origin` and `#autorun` are recorded, and `read_session()` and
    `source()` show them.
  - **Text only.** It never uses a cache, written or read, whatever `cache_dir` and the
    build say.
  - **The name.** `name` is the layer's name and the file its sources name.
  - **Re-reads.** The Config keeps the text, shared by snapshots, and reads it again when
    a layer below is pushed or removed.
  - **What refuses it.** `reload()` never sees it change. Write-back refuses its values:
    "pushed as text and has no file".
- **`LoadSession::refuse_includes`** (the owner's choice). It refuses `#include`,
  `#include_opt`, `#require` and `#merge` with a located error: the text may include no
  files. A layer from outside never reaches the game's disk.
  - `push_layer_text` and `check_layer_text` both set it, so a verdict and a push read
    the same way.
  - A host reading untrusted text with `read_string` can set it too.
- **A fix: a push with a policy now sees its read's warnings.**
  - **The bug.** `read()` handed the read's warnings to the warning handler and cleared
    them. Only then did `push_layer` by path ask for them, so it saw none, and a pack's
    unmet `requires` never refused under `warnings_refuse`.
  - **The fix.** `read()` now collects them for the check. A test covers both the path
    and the text push.
- **The live-ops example and the cookbook** now push received text with `push_layer_text`.
  The reader route, and its limit, are gone from "Published overlays".
- **Cost** (shipping, release, this container). The new `bench/bench_layers.cpp` measures
  a 9.8 KB overlay changing 400 prices of a 2,000-item table (122 KB):

  | Row | Time |
  |---|---|
  | `read_string` | 58–65 µs |
  | `push_layer` (tree), no policy | 80 µs |
  | `push_layer_text`, no policy | 145 µs: the read plus the push, as the note asked |
  | `check_layer_text` | 808–824 µs |
  | `push_layer_text` with the policy | 722–898 µs |

  With `shape::validator`, the pushes without a policy are 186 and 251 µs.
- **Tests** (`tests/data/test_received_layers.cpp`):
  - the pack and origin are recorded, and gone after removal;
  - nothing is written to `cache_dir`, and a cache planted under the same name is not read;
  - each include directive is refused, located, by the push and the check;
  - a re-read after a layer is placed below it, and after that layer is removed;
  - write-back refuses;
  - the read's warnings refuse under the policy, by text and by path;
  - the frozen live-layers path.

## D164. A cheaper layer check: an index of each wide array, and refusal paths made only on refusal

*Step 2 of `dev/received-layers-plan.md`; the owner chose to do it in this work. D161's
profile put most of a check in linear lookups of a wide table, and a host whose report no
longer holds (D165) pays for a check at the boundary.*

- **The index.** The check moved to `src/data/config_check.cpp`. A `Finder` there resolves
  paths through an open-addressed index of each array of 32 or more children it searches,
  built once per check. It finds what `Array::try_find` finds: the first child array with
  the tag.
  - The check uses the finder for the stack's value below each changed one, the layer that
    supplies it, and that value's source. These were three linear scans per value before.
  - The lookup path (`detail::resolve`, `try_find`) is unchanged.
- **`data_only`'s walk built a path string for every array it passed.** It now keeps the
  tags on a stack and makes the path only for a refusal.
- **The leaf helpers** (`Leaf`, `values_of`, `leaves_of`) moved from `config_write.cpp`'s
  anonymous namespace to `config_internal`, which the check and write-back share.
- **Cost** (`bench/bench_layers.cpp`, shipping, release, this container: the 9.8 KB overlay
  changing 400 prices of a 2,000-item table, every rule on):

  | Row | Before (D163) | After |
  |---|---|---|
  | `check_layer` (tree) | 723–728 µs | 228–292 µs |
  | `check_layer_text` | 808–824 µs | 302–387 µs |
  | `push_layer` (tree) with the policy | 806–819 µs | 393–445 µs |

  - **Before.** Callgrind put 67% of the instructions in `detail::resolve`.
  - **After.** No function dominates: the leaves' dotted paths (building, parsing and
    interning them), the merge of the candidate over the stack, and `malloc`.
- **Test.** On a 41-child table with a repeated tag, and two layers each wide enough to be
  indexed, every entry's `below` and `below_source` match `get` and `source()`. That
  includes the first of the repeated tags, the supplying layer, and a new key with
  nothing below.

## D165. A report that still holds: `LayerOptions::checked`, and the Config's generation

*Requirement note 0002 from the live-ops integration. The design is
`dev/received-layers-plan.md` §3.2. A host checks a layer when it arrives and applies it
later, at a boundary it chooses, under the same policy. The push checked again, and that
second check was most of the cost of applying, paid where a game has the least time. The
note asked that Baker, not the host, decide whether the first check still holds: `epoch()`
misses changes that alter a verdict (a validator added; a fast-path `set()`).*

- **API** (`config.hpp`).
  - **`LayerOptions::checked`**, with `policy`, is a report from `check_layer` or
    `check_layer_text`. A push by tree or by text takes its verdict if it still holds, and
    checks as without it otherwise. If the report holds and refuses, the push refuses at
    once, changing nothing.
  - **`LayerReport::stamp`** is an opaque `CheckStamp`: the Config, its generation, a hash
    of the name with the text (or with the tree's address), and a hash of the policy.
- **When a report holds.** All of these must be true:
  - the push is by the same Config and on top;
  - the generation is unchanged;
  - the name and text, or the name and tree, are the ones checked;
  - the policy has the same rules and `allow` paths.

  A file pushed by path never matches, because no check reads by path.
- **The generation** is private to the Config.
  - **What changes it:** every merge (in `commit`, so a push, removal, toggle, reload,
    restore or write-back), `add_validator`, `remove_validator`, every `set()` (the fast
    path included: one add on a member it already touches), and each call of the
    non-const `session()`.
  - **Its range.** Each Config starts at a process-wide count shifted 32 bits, so a report
    never holds for another Config built at the same address.
- **What the host is trusted with.** A tree must not change between the check and the
  push. A validator that reads outside the Config (`check_validator` reads a Context) is
  trusted not to have changed its verdict meanwhile. The header says both.
- **The live-ops example** stages, keeps the report, and applies with it. The cookbook's
  "Published overlays" says the same.
- **Cost** (`bench/bench_layers.cpp`, shipping, release; the 9.8 KB overlay):

  | Push | Checks again | Report held | No policy |
  |---|---|---|---|
  | By tree | 378 µs | 87–88 µs | 80 µs |
  | By text | 481–483 µs | 123–154 µs | 143–145 µs |

  With `shape::validator`, a held push is 174–197 µs by tree and 215–271 µs by text.
  Note 0002's goal was under 1 ms of the owning thread's time to apply; a held push meets
  it with room to spare. So, since D164, does one that checks again.
- **Tests** (`tests/data/test_received_layers.cpp`; a validator that counts its calls shows
  whether a push checked):
  - **A held report is used once.** The push and removal it pays for invalidate it.
  - **Each change invalidates:** a push, a removal, a toggle, a validator added and
    removed, `session()`, and the fast-path `set()`.
  - **So does a mismatch:** another text, another policy, placement below, another
    Config's report, another tree with the same content.
  - **A held refusal** refuses with no validator run and the epoch unchanged.

## D166. Validators judge a stack they are given: `ValidatorStack`, and `any_thread`

*Step 4 of `dev/received-layers-plan.md`, for requirement note 0003. The owner's choice:
validators opt in to running on any thread, and the owning thread runs the rest. For
`shape::validator` to opt in, it had to stop reading the Config. It read each enabled
layer's tree and the read session through the Config it held.*

- **API** (`config.hpp`).
  - **`Config::Validator`** takes a `const ValidatorStack&`: the merged root; the enabled
    layers' own trees, bottom to top; and the session. Every caller changed, and there is
    no old form.
  - **`add_validator(validator, ValidatorOptions)`.** `any_thread` says the validator
    reads only its stack and keeps no state. A `LayerChecker` (D167) runs only those.
- **What a validator sees.**
  - **At a merge:** the enabled layers' trees, and `read_session()`.
  - **In a check:** the same with the candidate's tree last, and the candidate's own read
    session when it came as text. So a candidate's shapes count in its check as they will
    after its push.
  - **The layer list** is one vector the Config keeps and refills at each merge. It is
    built only when there are validators.
- **`shape::validator()`** takes no Config and is any-thread:
  `cfg.add_validator(baker::shape::validator(), {.any_thread = true})`.
- **`check_validator(ctx, options)`** reads the stack's root. Without `options.packs` it
  now uses the stack's session, so a host no longer passes `cfg.read_session()` for packs.
  It reads a Context, which is single-threaded, so it is added without `any_thread`.
- **Callers updated:** the stacks, the harness, the live-ops example, the benchmark, the
  tests, the language guide, the cookbook, and acton-review's gap table.
- **Test.** A validator sees the enabled layers bottom to top, skipping a disabled one, and
  the merged root. In a check it sees the candidate last, and the root with the candidate
  merged.

## D167. Checking a layer off the Config's thread: `LayerChecker`

*Requirement note 0003 from the live-ops integration, step 5 of
`dev/received-layers-plan.md`. A host receiving a layer on any frame wants the check
(parse, merge over the stack, validators) off that frame. The owning thread applies the
layer later, at a boundary (D165). The owner chose a checker value, and validators that
opt in to other threads (D166).*

- **API** (`config.hpp`).
  - **`Config::checker(allocator)`**, on the owning thread, returns a `LayerChecker`.
  - **`LayerChecker::check(name, tree, policy)` and `check_text(name, text, policy)`**
    report as `check_layer` and `check_layer_text` do, against the state the checker was
    made from. They read text the same way: text only, no includes.
  - **The checker is copyable;** copies share one refcounted state, and checks may run on
    several threads at once.
- **What the checker keeps.** One block on the host's allocator:
  - the merged root and the enabled layers' trees, shared;
  - the layers' names;
  - a copy of `read_session()`, whose origins name each value's source;
  - copies of the validators added with `any_thread`, and whether others were left out;
  - the Config's address and generation, for the stamp.

  It never touches the Config again, and outlives it: a test destroys the Config and
  checks again.
- **The check is one function of a *basis*** (`config_check.cpp`): the root, the layers
  and their names, the session, the validators, a merge scratch, and an allocator. The
  Config passes its own, with its shared merge scratch; a checker passes its copy, with a
  merge scratch and validator list per check. So checks on several threads share nothing
  they write. The value below a changed one is located through the session's origins,
  which hold every layer's.
- **Allocation.** The checker's state, each check's temporaries, and a candidate text's
  tree come from the allocator given. The stack's trees stay the Config's, so the Config's
  allocator must outlive its checkers, as it must its snapshots.
- **A push with a checker's report.** It holds as any report does (D165). If the checker
  left validators out, the push runs them first, on the owning thread, over the stack
  merged with the candidate. Under `warnings_refuse` their warnings refuse, changing
  nothing.
- **Threads.** A checker needs atomic reference counts, the default (D20); the header
  says so.
- **Cost** (`bench/bench_layers.cpp`, shipping, release; the 9.8 KB overlay):

  | Row | Time |
  |---|---|
  | `checker()`, the owning thread's part | 0.2 µs |
  | `LayerChecker::check_text`, on any thread | 278–354 µs, as `check_layer_text` (385–388 µs) |
  | Push with the checker's report | 119–149 µs, as a held report from the Config |

  With `shape::validator`, which runs in the checker, the check is 364–466 µs and the
  push 202–259 µs.
- **Note 0003's constraints.**
  - The worker changes nothing the owner reads and takes no lock the owner takes.
  - Validators say whether they may run there.
  - Allocations come from the host's allocator, but for the stack's own trees, which are
    shared.
- **Tests** (`tests/data/test_layer_checker.cpp`):
  - a checker's reports equal the Config's, by text and by tree, including sources, origins
    and refusals;
  - it refuses includes;
  - it keeps the state it was made from after the Config changes, and after the Config is
    destroyed;
  - a worker checks 20 or more times while the owner pushes, sets and removes 50 layers,
    every report equal to the first. It is compiled only with atomic counts: CI's
    plain-refcounts job crashed in it, as the header says it would;
  - a push with a holding report runs only the left-out validator, and refuses on its
    warning, changing nothing;
  - a report from a checker made before a change does not hold.

  Locally, GCC's ThreadSanitizer finds no race in the data tests; CI's TSan job runs them
  too. `baker_alloc_tests` checks that a checker allocates through its allocator, returns
  all of it, and reaches no `operator new`.

## D168. A headless stack game paces its frames: `--frame-hz`

*Requirement note 0006 from the bridge integration, brought by the owner. A headless stack
game held open for a session of console requests (a tool's live preview, a harness driving
several games, an agent beside a person) spun its frame loop. The loop slept 1 ms per frame,
but each frame still ran ImGui's pass and the Noop renderer, so one core stayed near 100%:
four such games filled a four-core machine.*

- **`AppOptions::frame_hz` and `--frame-hz N`** cap the frames a second.
  - The loop sleeps out the rest of each period with `SDL_DelayPrecise`.
  - A frame that runs long starts the next period at once, rather than racing to catch
    up.
  - 0 is unpaced.
- **The default** paces a headless game run without `--frames` to `step_hz`, which is the
  game serving its console. Every other run is unpaced as before: a window presents at
  vsync, and `--frames` runs (tests, screenshots) run as fast as they can. So the play
  build is unchanged unless the person passes the flag.
- **The simulation is unaffected.** The fixed-step clock advances by elapsed time, so
  pacing changes when frames run, never how many steps a span of game time takes. The
  `sim` command does not use this loop.
- **Measured** (Duel, headless with a console, idle, 5 s, this container):

  | Run | CPU |
  |---|---|
  | `--frame-hz 0`, the old loop | 94% of a core |
  | The default, 60 Hz | 5% |
  | `--frame-hz 20` | 3% |

  A console request waits at most one period for its frame: the worst of 40 requests was
  16.7 ms at 60 Hz, against 0.4 ms unpaced. The note asked for tens of milliseconds.
- **Test.** `stacks/tools/test_commands.py` (the CTest `stacks_duel_commands`) starts
  Duel headless with a console on a free port. It sends a request, expects the answer,
  then measures the idle game's CPU over 3 s from `/proc` and expects under half a core.
  It measured 5%. Where there is no `/proc` (Windows), the CPU part is skipped.
- **Docs:** the flags table in `stacks/README.md`.

## D169. Columns on errors (E4)

*E4 of `dev/integration-plans.md`, the first step of plan B, which the owner started. An
editor underlines a span, not a line, and an agent fixing a long line needs the column
too.*

- **API** (`error.hpp`).
  - `Error::column()` is 1-based, in characters (code points) from the line's start, and
    0 when unknown.
  - `set_column()` sets it, and `set_location()` clears it, since a relocated error has a
    new line.
  - The record lives on the error path only (D55), so `Expected<T>` does not grow.
- **The printed form** (the owner's choice) is `file:line:column` when there is a column,
  the compiler convention that terminals and editors make clickable:
  `baker: unterminated string  (t.dta:2:6)`. Errors without one print `file:line` as
  before.
- **The unit** (the owner's choice) is characters, as people count and compilers report:
  a UTF-8 continuation byte does not count, and a byte-order mark is not a character. The
  editor server converts to the LSP's UTF-16 units itself.
- **Where columns come from.** A column is computed only when an error is made, from a byte
  offset already at hand:
  - **The lexer's errors** use the offset of the string, quoted symbol, comment, `$` or
    number they reject.
  - **The parser's errors** use the token's, the open bracket's (`is never closed`, `is
    closed by`, nesting too deep, `#remove` misused), or the directive's (unknown
    directives, `#else` and `#endif` without `#ifdef`, `#include` failures).
  - **Errors located by an array's line** have no column: a pack or origin declaration
    misread, a lookup, a shape error, a script call. That was E4's design. The editor
    widens these to the line's first token from edit-mode spans.
- **The plan's Acton note held.** A first version also stored the current token's offset
  per token, for the few sites that took only a line. It cost 5.3% of `Parser::run`'s
  instructions on `bench_parse` (cachegrind: 706.7M → 744.0M). Those sites now take an
  explicit offset, and nothing is tracked per token.
- **JSON.**
  - `baker.check/1.2` adds `column` to every problem; problems sort by file, line,
    column, then message.
  - `baker.reply/1.1` adds `column` to an error.
  - Both are minor versions, which old readers can ignore. Every writer, test, example
    regex and stack tool moved to the new names.
- **Cost** (`bench_parse`, release, this container, against a worktree of `main`, five
  runs each):

  | | Before | After |
  |---|---|---|
  | Throughput | 125.7–133.7 MB/s | 129.5–134.5 MB/s |
  | Instructions in `Parser::run` + `lex_token` | 1,413.2M | 1,405.4M |
  | Instructions, whole benchmark | 4,256.5M | 4,270.6M (+0.33%) |

  The whole benchmark's rise is outside the parser's hot functions.
- **Tests** (`tests/data/test_parse.cpp`):
  - each lexer error and parser error kind gives its line and column;
  - two-byte characters count once, and a byte-order mark does not count;
  - the printed form shows the column;
  - a lookup error and a pack declaration's error have none.

  The existing expectations moved to the new form and schema names.

## D170. Plan A's outcome, and objectives judged by their median

*Plan A of `dev/integration-plans.md` (an agent bridge over Baker's tool surface, in its
own repository) was evaluated in two rounds: 252 runs, two agent clients, headless and
live tasks on every stack. The owner brought the summary.*

- **Plan A is parked, as its kill criterion says.**
  - **Calls.** The bridge took 2 to 3 times the tool calls of the command line and skill
    in every group of runs: each client, headless and live tasks.
  - **Success.** It never did better on success beyond noise.
  - **What stays.** E1–E3 (D154–D157) stand alone and are kept. The command line, the
    skill and the loopback console serve the same agents.
- **Every failure, in every arm and client, was a Duel task.** All the other stacks'
  tasks passed every run. The failures were of one kind: the fix moved a Duel win rate out
  of its band on one seed of three.
- **Why.** Duel's win rates move from seed to seed. On clean data, `normal_vs_combo` runs
  from 0.28 to 0.49 over seeds 1–10, against a band ending at 0.5.
  - **The skill and `sim` disagreed.** The skill said one seed outside a band is noise and
    a shifted median is a finding. `sim` and `compare` failed on any seed.
  - **The evaluation's judge sided with `sim`.** It took `sim`'s exit status over seeds
    1–3, and agents split on which rule to follow.
- **The fix** (the owner's choice: judge win rates by their median).
  - **The form.** An objective may say `(over median)`. It is judged once per scenario,
    by its `pass` on the median of its values over the seeds run. That verdict decides
    `sim`'s exit status. Each run still records its own value and pass, for information.
  - **The record.** `sim` prints each median's verdict, adds `(median ...)` to the
    summary, and writes `medians.dta` beside the runs with `--out`. The JSON gains
    `medians`, and each objective result says `over`, so the schema is `stacks.sim/1.1`.
  - **`compare`** (`stacks.compare/1.1`) calls such an objective broken only when a
    scenario's median verdict went from pass to fail.
  - **Duel.** Its seven win-rate objectives say `(over median)`. The frame-data and
    reaction objectives stay judged per seed. Clean data passes on seeds 1–3, with
    `normal_vs_combo`'s median at 0.36.
  - **The skill** says `sim`'s exit status is the verdict, to be taken as it is, and that
    a median near a band's edge is a risk to report.
- **What the evaluation also found.**
  - **The headless CPU core** is D168.
  - **The journal's negative times** are D160.
  - **The skill's old loop** said only "`sim` over the same seeds", with neither every
    scenario nor `compare` (D159 added both after the evaluation's pinned commit). Its
    effect on success is not measured.
- **Tests.**
  - `stacks/base/tests/test_sim.cpp`: values one to five on five seeds, judged by an
    objective whose median passes and one whose median fails. A seed out of band does not
    fail its run. The verdicts read back from `medians.dta`, and `compare` reports a broken
    median verdict and ignores seeds moving.
  - The stacks' command test checks the new schema names.

## D171. A tweak whose path is a symbol (E6)

*E6 of `dev/integration-plans.md`, which comes before plan C; the owner chose to do it now.
`Tweak(const char* path, ...)` keeps the pointer, so the path must outlive the tweak. Code
writes literals, which do. A scripting host makes tunables from paths it builds at runtime,
and had no safe way to: GDScript's tunables in a Godot extension are the case plan C
names.*

- **`Tweak<T>(Symbol path, fallback, meta, registry)`** delegates to the `const char*`
  form with the symbol's interned text. That text is NUL-terminated and lives as long as
  the program, so nothing new is stored and `TweakBase` is unchanged.
- **Overloads.** A string literal still picks the `const char*` form. A `std::string_view`
  made at runtime converts to `Symbol` and is interned, so it is safe too. A `std::string`
  needs `Symbol(s)` written out.
- **The critique's point stands as documentation, not code.** Each new path stays
  interned, so a host makes tunables once, at startup or at a load, not in a loop. No
  owning string was built. `TweakMeta`'s strings (`desc`, `kind`, `group`) carry the same
  rule. The header and the cookbook say so, with `Symbol(text).str()` as the way to give
  them that life.
- **Test** (`tests/data/test_config.cpp`). Two tweaks get paths built in a
  `std::string`, one by `Symbol` and one by a view, and a description by a symbol's
  `str()`. The string is then overwritten and destroyed. The paths and description read
  back, a Config binds the tweak to its value with its source line, and destroying the
  tweaks empties the registry.

## D172. A project file for the game and its tools: `read_project`, `open_project`

*Plan B's Baker step (`dev/integration-plans.md` §3, critique B2), which the owner asked for
once the editor work began. A Config's layers, pack levels, include directories, and
defines were set up in each game's C++. A tool that opens the data (an editor checking as
you type, a CI check, an agent) needed a second copy, which drifts. The plan's kill
criterion was that the convention could not describe a stack without changes its authors
reject.*

- **The format** (`baker-project.dta`) is one `(project ...)` form holding `pack_levels`,
  `include_dirs`, `defines` (flags) and `layers`, bottom to top.
  - **Layers.** Each is `(name "path" [optional] [disabled])`.
  - **Paths** are relative to the project file's directory unless absolute.
  - **Strictness.** Every part but `layers` may be left out. An unknown key, a malformed
    layer, a stray flag or two layers with one name is a located error, so a typo is found
    rather than ignored.
- **API** (`include/baker/project.hpp`, in `baker::data`).
  - **`read_project(path, reader)`** returns a `Project` of `List`s. It reads through
    `reader` when given, which is how an editor serves an unsaved buffer. It reads text
    only, and refuses `#include`, so the project reaches no other file.
  - **`open_project(cfg, project, {.skip = ...})`** sets the session's pack levels,
    include directories and defines, then pushes the layers. `skip` leaves layers out by
    name: a simulation or check leaves out `local`, as the stacks always have.
- **The stacks.** Each of the seven has a `baker-project.dta` at its root describing the
  stack `base::Live` built in code: `default`, then `local` and `agent` optional; levels
  `engine game task`; `data` searched.
  - **`Live::open`** reads it from beside the data directory and opens it. It skips
    `local` when asked, as before.
  - **Without the file,** as in a packaged game whose data sits beside the executable, it
    builds the same `Project` in code.
  - **A project file's mistake** stops the load like data that does not parse: `check`
    reports it under `load`, located, and exits 2.
- **The kill criterion is not met.** The stacks' setup is described whole, and `Live`
  changed only in where it gets the stack. Its validators, tools, watcher and `#autorun`
  are as they were.
- **Not in the format:** script functions, validators and the reference file. Those are
  the game's code, or plan B's (the reference JSON comes from the game's build, B3). The
  editor session may ask for more in a requirement note.
- **Docs.** A cookbook section, "One project file for the game and its tools", and a line
  in `stacks/README.md`.
- **Tests.**
  - `tests/data/test_project.cpp`:
    - everything is read, with paths joined and flags set;
    - `open_project` sets the levels (a pack loads), the include directory (an `#include`
      resolves), the defines (`#ifdef PC`) and the layers, with the disabled one
      skipped;
    - `skip` leaves out `local`;
    - an unsaved buffer is read through a reader;
    - eight mistakes are refused, each located: the line, and the message names what is
      wrong.
  - `stacks/tools/test_commands.py`:
    - a layer named only in the copy's project file is in the game's stack (`check`
      finds its shape error);
    - a project file with an unknown key is a located load problem.
- **Core:** 13,518 → 13,664 lines.

## D173. The project file for tools: positions, every problem, `find_project`, the reference

*The editor session's requirement notes 0004–0007, after using D172's project file in its
server on every stack. Each asked for something every tool that shows or checks a project
would otherwise write for itself, slightly differently.*

- **Positions (note 0004).** Every entry `read_project` returns keeps where it is written,
  as Baker's errors give it: a 1-based line and a column in code points, a byte-order mark
  aside.
  - **Types.** `ProjectPosition {line, column}`, zero for a `Project` built in code.
    `pack_levels`, `include_dirs` and `defines` become `List<ProjectEntry>` (`value` and
    `at`). `ProjectLayer` gains `name_at` and `path_at`.
  - **How.** `read_project` reads with a `SourceMap`, which records each node's byte span
    and the file's text, and counts lines and code points up to a span's start. It is a
    load-time cost on a file of a few lines; nothing is kept per frame.
  - **Errors.** The format's own errors now carry a column too, at the form that is wrong.
- **Every problem (note 0005).** `ProjectOptions::go_on` pushes every layer that reads, and
  `open_project` returns a `List<ProjectProblem>` (the layer's name and its error) for the
  rest. It returns `Expected<List<ProjectProblem>>` in both modes:
  - without `go_on` (the game's default), the first error is the `Expected`'s error, as
    before;
  - with it, the problems are the value, empty when every layer read.
  - A layer that fails is absent, as a failed `push_layer` leaves it, and the layers above
    read with the macros and defines below. The problems' table is a `Vec` that allocates
    only for a problem.
  - `skip` now has a default member initializer, `std::initializer_list<...>()`, which is
    not list-initialization. Without one, GCC's `-Wmissing-field-initializers` flagged
    `{.go_on = true}`. A braced `{}` is what MSVC refuses (C2797).
- **`find_project(path, reader)` (note 0006).** It returns the nearest `baker-project.dta`
  (`kProjectFileName`) in `path` or a directory above it, or an empty `Symbol`.
  - **The search is lexical.** It tries `path` itself first, so a file or a directory may
    be given. It goes up to the top of `path` as written: the root for an absolute path,
    the directory it is relative to otherwise. It stops at `/` and at a drive root
    (`C:/`'s parent, `C:`, is relative).
  - **Existence.** Each candidate is tried through `reader` when given, with its text
    discarded, else with an `fopen`. That is the host's own check, so content that is not
    on the disk is found too.
- **The reference (note 0007).** `(reference "path")` is optional. It is joined with the
  project file's directory, and returned as `Project::reference` with `reference_at`.
  - Nothing reads the reference or asks that it exist: it is a build output, and the tool
    that reads it reports a stale or missing reference in its own terms.
  - `open_project` ignores it, as a game does.
  - D172 left it out of the format until a note asked.
- **The stacks.** `Live::open` names the file `kProjectFileName`. Its built-in `Project`
  uses `ProjectEntry` and designated initializers.
- **Docs.** The cookbook's project-file section gains the reference, positions, `go_on`
  and `find_project`.
- **Tests** (`tests/data/test_project.cpp`):
  - every entry's line and column, and characters counted after a BOM and before multibyte
    names;
  - `go_on`: a layer that does not parse and one that is missing are both reported, by
    name, the layer above them reads a macro from the one below, and a clean project
    returns no problems;
  - `find_project`: a file, a directory, a parent's project, through a reader, and none
    found for a relative or an absolute path;
  - the reference is joined and need not exist, and `(reference a b)` is a located error;
  - every format error has a column.
- **Core:** 13,667 → 13,765 lines.

## D174. The reference lists the objects a Context names

*The editor session's requirement note 0002. A tool that checks data without the game
learns its vocabulary from `baker.reference`, which had the functions and types but not
the objects added under a name. So `{clock thread_task ...}` looked like a call to an
undefined `clock`.*

- **`objects`** is a new field of the reference JSON, after `globals`, so the schema is
  `baker.reference/1.1`. It lists each live object that has a name, with its `type`:
  - the type's name, as `types` lists it;
  - for an object made from a script-only class (`{new Ghost attic}`), the class's name,
    as `script_classes` lists it.
- **Sorted by name.** It lists the objects present when the reference is written: for a
  build step, after the game's setup. The Context's own `scheduler` is one of them.
- **Cost.** `write_reference_json` walks the object slots, once, when it is called.
  Nothing else changes.
- **Tests** (`tests/script/test_reference_json.cpp`): two native objects and a script
  object, sorted, with an unnamed one left out; a removed object is gone from the next
  reference.
- **Core:** 13,765 → 13,784 lines.

## D175. Functions declared from a description: `Context::declare`

*The editor session's requirement note 0003. A tool that checks data without the game has
the game's reference but not its code. It could only stand in for a function with a C++
callable whose parameter types are fixed when the tool is compiled, so it registered
parameters of any type. That lost `check`'s type checks, and merged overloads that differ
only in types.*

- **API.** `Context::declare(name, std::span<const OverloadDescription>)` returns the
  `FuncRef`, on which the host sets the status and documentation.
  - An `OverloadDescription` holds its `params` and `result`.
  - A `ParamDescription` holds `type`, `kind` (`"value"`, `"raw"`, `"optional"` or
    `"rest"`) and `raw`. These are the reference JSON's own fields and names, so a tool
    passes them through as it reads them.
- **What it builds:** an ordinary native overload. The parameter table and type names are
  owned by the overload's `callable`, as `Overload::params` allows. Each type has the
  check the real parameter would have:
  - Baker's names map to the same `match` functions that `Param<T>` uses. Every integer
    name checks as `int`, `float32` as `float`, and `value` accepts anything.
    `unevaluated` and `values...` have no check; `$variable` and `array` have their own.
  - A host's own type (`vec2`) is checkable when a native function or method of the same
    Context takes it. `declare` borrows that parameter's `match`, so a tool that links the
    game's `Convert` types gets their checks. It finds them by walking the registered
    functions and methods when `declare` is called.
  - Any other name is a `Type` error naming the function and the type, with nothing
    registered. So are an unknown kind, a parameter after the rest parameter, and no
    overloads. Every overload is built before any is added.
    - The tool decides the fallback, for example declaring the parameter as `value`.
      `declare` never falls back silently.
- **A call fails** with a `Refused` error: the function was declared from a description
  and has no body to run.
  - The note offered "never run" or "fails when run". A tool that checks never runs it, so
    failing is the one behaviour needed.
  - A host that wants a body registers the native function.
- **Cost.** None on the call path. A declared function goes through the existing overload
  dispatch, and native functions are unchanged. `declare` is a tool-time call.
- **Tests** (`tests/script/test_check.cpp`):
  - five natives, and the same five declared as the reference describes them (an optional
    parameter, overloads differing only in type, a rest parameter, a raw parameter, a
    `$variable` and an array). Check gives the same ten errors over seventeen calls, and
    the two references write the same entries for them;
  - a call to a declared function fails;
  - a stub stays a stub in the demand;
  - a host type is refused until a native taking it is registered, then is checked;
  - a bad kind (in a second overload, with nothing registered), a parameter after the rest
    parameter, and no overloads are refused.
- **Docs.** `docs/reference-json.md`, "Checking without the game".
- **Core:** 13,784 → 13,922 lines.

## D176. Every type Baker's own functions use can be declared

*The editor session's requirement note 0008, from using D175 on the stacks. The reference
writes `name` for the path parameter of nine of the config tools (`config.get`,
`config.explain`, ...). `declare` refused it as an unknown type, so a tool could not
declare Baker's own functions from their reference. The editor declared them with `value`,
which loses the check.*

- **`name`** joins `declare`'s table of Baker's types. It checks as the config tools read
  one: a symbol or a string. `config_tools.cpp`'s comment on its `Name` type points at the
  table, so the two stay alike.
- **Every other type** the reference writes for a Context with the config tools bound was
  in the table already:
  - `$variable`, `bool`, `float`, `int`, `unevaluated`, `value` and `values...`;
  - results `bool`, `float`, `int`, `nothing` and `value`.
- **The round trip is a test.** It keeps this true as Baker's functions change.
  - The setup: a Context with the config tools bound writes its reference. The test reads
    every function back from the JSON (forty; thirty-two in a shipping build) and declares
    each under a `d.` name in a Context without the tools.
  - The calls: eleven argument shapes for each, against the natives and against the
    declared functions. `check` gives the same errors on the same lines, but for the name.
  - The one exception: `{set x 1}`, whose "needs a variable" rule check keeps for `set`
    by name.
  - Without the `name` entry, the test fails at the first config tool.
- **Not changed, from the session's observations:**
  - `ProjectOptions::skip` stays an `initializer_list`. A tool with a runtime list filters
    `Project::layers` itself, which is one loop.
  - The stacks' project files name no reference yet. Writing one is the stacks' build's
    job, and is left to the owner.
- **Core:** 13,922 → 13,926 lines.

## D177. Each stack's build writes its reference where its project file names it

*The editor session's requirement note 0009. After D176 the owner chose a build step for
the stacks' reference. The editor's server took one `--reference FILE` for every project
it checked, so a workspace holding several stacks checked calls in at most one.*

- **The build step.** `stacks_reference(game)` (`stacks/CMakeLists.txt`) adds a
  `POST_BUILD` command to each of the seven games. The command runs
  `stacks/cmake/write_reference.cmake`.
  - It runs `<game> reference --json` and writes the output to
    `<stack>/build/reference.json`, beside the project file and ignored by git.
  - The path is relative to the project file, not the build directory: the build directory
    is the developer's choice, and a tool knows only the project file.
  - Two build directories write the same vocabulary from the same source.
- **A game whose data does not load writes no reference.** The stale file is removed, so a
  tool reports the reference missing rather than checking against an old vocabulary, and
  the build goes on with a warning.
  - The command loads the data because script functions defined by `#autorun` are part of
    the vocabulary.
- **Rewrites.** The file is rewritten only when its text changes, so a tool watching it
  reloads only for a new vocabulary.
- **The file's shape** is the command's output: `{"reference": ..., "tweaks": ...,
  "shapes": ...}`, Baker's three documents in one object, as `--reference` was given it
  before.
- **Every stack's `baker-project.dta`** names `(reference "build/reference.json")`. The game
  ignores it (D173).
- **Tests.** `stacks/tools/test_commands.py`, `built_reference`:
  - the project file names the reference;
  - the build wrote it;
  - it is `baker.reference/1.1`, and lists the same functions as `reference --json` run
    now.
  - The failure path was tried by hand: a game that exits 1 removes the file and warns, and
    an unchanged reference keeps its modification time.
- **Docs.** `stacks/README.md`'s `--data` row.

## D178. A load lists the macros and script functions it defined, and where

*The editor session's requirement note 0010, from adding hover and completion. A tool
needs the data's own vocabulary as well as the game's: macros where a value goes, script
functions where a command goes, and go-to-definition on either. The session found a macro
by name but could not list them. A `{func}` was known only once its `#autorun` ran, which
a tool checking data must not do. The editor scanned file text for `#define`, `[` and
`{func`, which misses anything a macro makes.*

- **`LoadSession::macro_definitions()`** returns a span of `Definition {name, file, line,
  flag}`.
  - **What it records:** every macro definition the session's reads made, in the order
    read: `#define NAME` (a flag), `#define NAME (body)`, and a top-level `[NAME ...]`.
  - **Every definition is kept.** A name defined twice is listed twice, so a checker can
    report it. One `#undef`'d stays listed, and `is_defined` says which stand.
  - **Not listed:** macros a host defines in code, which are not the data's.
  - **Recording.** The parser's existing `defined()` hook, which already attributes a
    macro to its pack, pushes the entry. It is a new table in the session's state, so it
    is copied with the state and goes with the layer that brought it: removing a layer
    removes its macros from `read_session()`.
  - **Caches.** A recorded load's cache carries the definitions, as `(definitions (NAME
    file line flag) ...)` in its metadata, so a replayed load lists the same entries.
- **`script_functions(session)`** (`baker::script`) returns a `List<Definition>`.
  - **Where it looks:** every `{func NAME ...}` in the session's `#autorun` commands,
    nested ones included, at the command's file and line, in load order.
  - **Nothing runs.** The commands are already kept, expanded, with their locations, so a
    function a macro makes is found and nothing new is recorded.
- **Cost.**
  - **Parsing without macros is unchanged:** `bench_parse`, 4.2 MB, best of 10, two runs
    each against main. Main 33.2 and 32.3 ms, this branch 31.4 and 32.3 ms, with 43
    allocations either way.
  - **A file that is nothing but 40,000 macro definitions** (20,000 `[M ...]` and 20,000
    `#define F`, with a use of each) costs 1.3% more instructions: 1,741.6 M to 1,764.6 M
    under cachegrind, about 38 instructions per definition beside the define table's own
    insert. Time is within noise: best of 15, three runs each, main 14.5–16.2 ms, this
    branch 16.3–18.6 ms.
  - The note allowed edit mode only "if recording costs anything". The cost is small enough
    that every load records, so any Config's `read_session()` has the list.
- **Tests:**
  - `tests/data/test_preprocessor.cpp`: flags, `[NAME]`, `#define NAME (body)`, an
    included file's macro, a redefinition and an `#undef`, a host's define left out, and
    the same list from a cache replay;
  - `tests/script/test_reference_json.cpp`: four `{func}`s, at the top level, nested, from
    a macro, and one twice, with nothing run; and a removed layer's macros gone from
    `read_session()`.
- **Docs.** `docs/reference-json.md`, under "Checking without the game".
- **Core:** 13,926 → 13,983 lines.

## D179. Paths with a scheme are kept as written, and are absolute

*The baker-godot session's requirement note 0002, from plan C's runtime. Engines name
files through virtual roots: one for packaged content, one for per-user data that version
control never sees, others for mounted packages. A personal `local` layer belongs in the
per-user root, and the project file should be able to say so:
`(local "user://baker/local.dta" optional)`. Baker folded `user://baker/local.dta` to
`user:/baker/local.dta`, and joined the project file's directory onto it.*

- **Scheme paths** (`src/data/text.cpp`). A path that begins with a scheme, `name://`, has
  that prefix as its root.
  - **What counts as a scheme:** a letter, then letters, digits, `+`, `-` or `.`, at least
    two characters in all. So `C:/data/a.dta`, and even `C://data`, stay a drive.
  - **What follows:**
    - `is_absolute_path` is true, so a project file's directory is not joined onto it, and
      an include of one is not searched for.
    - `normalize_path` keeps the `//`, and drops `..` at the root as it does for `/`.
    - An include beside the file resolves under the same root (`user://baker/inc.dta`).
  - **Where the path reaches.** Every path Baker handles goes through these helpers, so
    the path reaches the reader, the writer and `Source::file` exactly as written.
  - **Unreadable paths.** A reader that cannot open such a path reports a missing file, so
    an optional layer is empty.
- **`parent_path` keeps a root.** A root is now its own parent: `/a` → `/`, `C:/a` → `C:/`
  (it was `C:`), `user://a` → `user://`.
  - `find_project`'s stopping rule becomes one comparison, `up == dir`, for every kind of
    root.
- **Tests:**
  - `tests/data/test_parse.cpp`: normalizing, `..` at a scheme root, parents, joins, and
    three near misses (a drive with `//`, a space, a leading digit);
  - `tests/data/test_project.cpp`: a project file below the root names a `user://` layer.
    It is not joined; the Config reads it and an include beside it through a host reader;
    `source()` names it as written; and an unreadable one is an empty optional layer.
- **Docs.** The cookbook's project-file section.
- **Core:** 13,983 → 13,993 lines.

## D180. A Config lists the files its stack was read from

*The baker-godot session's requirement note 0001. An engine or editor already watches files.
A host that knows which files matter calls `reload()` only when one changes, with the
save's time as `ReloadRequest::origin_ns`, so edit-to-see is measured from the save. A host
knew only the files it named itself, the layers' own files. An included file's edit was
found only by calling `reload()` on a timer, late, with no origin time.*

- **API.** `Config::stack_files()` returns a span of `StackFile {layer, path, present}`.
  `Config::stack_files_epoch()` returns a number that moves whenever the list does.
  - **What is listed:** each file layer's dependencies, bottom to top. That is its own
    file, every file its `#include`, `#merge` or `#require` reached, and every file one of
    them looked for and missed (creating that file would change the layer).
  - **Paths** are as the session's reader was given them, so a host maps them as it maps
    reads.
  - **Not listed:** a layer pushed as text, which has no files, and an overlay.
- **Where it comes from.** It is built from what the Config already kept. Each layer's
  `deps` were the files `reload()` re-hashes.
  - **When it is rebuilt.** It is flattened at every merge (`refresh_files`, beside
    `refresh_read`) into a `Vec` the Config owns.
  - **The epoch.** A merge that read the same files, in the same order, with the same
    presence, keeps the list and its epoch: a reload of an edited file does not move it.
  - **Reading it allocates nothing.** A host compares one number a frame.
  - **Shipping builds** list what their reads opened, like any other build. The note
    allowed an empty list there; nothing is saved by giving one.
- **Cost.** A merge now also compares its layers' dependency paths with the list.
  - **Instructions:** cachegrind over 400 merges (a 3,000-key base, with a 300-key overlay
    pushed and removed 200 times, tree layers with no files) gives 160,066,127 →
    160,094,355, about 70 instructions a merge, or 0.02%.
  - **Time:** `bench_layers`' `push_layer (tree), no policy` read 94.4 and 95.9 µs on
    main, and 100.9 and 101.5 µs on this branch. The instruction count says that gap is
    layout, not work. `push_layer_text` was 183.3/179.2 µs against 184.2/181.6 µs.
- **Tests** (`tests/data/test_config.cpp`):
  - a layer and its include, a missing optional layer, and a text layer with no files;
  - a reload that reads the same files keeps the epoch;
  - one that reaches a new include moves it, and lists the new file;
  - a missing layer file appearing moves it, and removing the layer drops its file.
- **Docs.** The cookbook's reload section, "Watching files yourself".
- **Core:** 13,993 → 14,027 lines.

## D181. `script_functions` takes the commands, so it serves a Config

*The editor session's requirement note 0011, from using D178. `script_functions(session)`
read `session.autorun()`. A Config reads each file layer with a session of its own, and
keeps the enabled layers' `#autorun` commands in `Config::autorun()`. Its `read_session()`
has only the top layer's, since each layer's session starts its commands afresh. So for
data loaded as a game loads it, the call found nothing below the top layer. The editor
walked `Config::autorun()` itself.*

- **The change.** `script_functions(std::span<const Node> autorun)` replaces the session
  overload: `script_functions(session.autorun())` or
  `script_functions(cfg.autorun().items())`.
  - **The same walk and result:** nested `{func}`s and ones a macro made, at the command's
    file and line, in load order, duplicates kept.
  - **Disabled layers.** A disabled layer's commands are not in `Config::autorun()`, and so
    not listed.
- **Tests** (`tests/script/test_reference_json.cpp`): two text layers' functions, in order,
  with the second's file and line; with the second layer disabled, one.
- **Docs.** `docs/reference-json.md` names both calls, and says why a Config's come from
  `autorun()`.
- **Core:** 14,027 → 14,026 lines.

## D182. A stack's game can offer its console write-back, when asked to

*The editor session's requirement note 0012. Its server shows a running game's live values
in hover, over the loopback console. It offers "write the live value here" through the
game's own `config.write_back`, so the edit is Baker's one-line diff with exact
provenance, not text the editor makes up. The stacks never bound the Config's write tools
(D156's opt-in): writing files stayed with the person at the panel. The owner chose an
opt-in for this as well.*

- **`--console-write`** (`AppOptions::console_write`, `LiveOptions::console_write`) makes
  `Live::open` bind `bind_config_tools(ctx, cfg, {.allow_write = true})`, so
  `config.write_back` and `config.promote` answer on the console.
- **Off by default**, as before: on only when the person starting the game asks.
- **Nothing else about the games changes.** The console stays on 127.0.0.1.
- **Tests.** `stacks/tools/test_commands.py`'s `console_write`, on a copy of Duel's data:
  - without the option, `config.write_back` after a `config.set` is refused, and
    `default.dta` is untouched;
  - with it, the live value is written to its line, and the file keeps its line count.
  - The helper that starts a headless game and connects is now shared with
    `headless_idle`. The console separates replies with blank lines, which the test
    skips.
- **Docs.** The `--console-write` row in `stacks/README.md`'s table.

## D183. Write-back keeps an integer token's form when the new value is whole

*The baker-godot session's requirement note 0003, from plan C's editor loop. Engines and
editors hold most tunable numbers as floats: an inspector's field, a script's float
property, a slider. A designer who tunes a value the data wrote as `96` expects the diff to
read `96` → `120`. It read `96` → `120.0`, which looks like a type change in review. Every
host whose live edits come from float fields meets this, so it belongs where the token is
replaced, which knows what the old token was.*

- **The rule** (`as_written` in `config_write.cpp`): when write-back replaces a token
  one-for-one, an old `Int` and a new `Float` that is finite, whole and within `int64`'s
  range is written as an integer.
  - **Where it applies:** `write_back`, `write_back_to` over an existing value, and
    `promote`, which all plan through the same replacement.
  - **Where it does not:** a new entry, a float token, a fraction, a NaN, an infinity, a
    whole value beyond `int64`, and a replacement that changes the number of values are
    written as before.
- **The same number writes nothing.** The comparison that skips an unchanged value now uses
  the value as it would be written, so `(lives 3)` tuned to `3.0` is not an edit.
- **Reads are unchanged.** The scratch value stays the float until the write-back re-reads
  the layer. A float lookup or tweak reads the same either way, and an int lookup now
  works too.
- **Tests** (`tests/data/test_config.cpp`), one promote over six paths:
  - a whole float over an integer becomes an integer;
  - over a float it stays a float (`3.0`);
  - the same value is not edited;
  - a fraction, `1e30` and an infinity are written as floats;
  - then `write_back` alike.
  - The corpus write-back test (every corpus value as one line) still passes.
- **Docs.** The write-back paragraph in `config.hpp`.
- **Core:** 14,026 → 14,036 lines.

## D184. Three tooling layers, written down

*The owner asked where the line falls between development tools in Baker, tooling outside
Baker, and the game itself, and whether there are three clear layers. There were, in
practice, but the rules were scattered (D153, D156, `INTEGRATIONS.md`, `stacks/agent.md`,
the integration plans), and each requirement note was placed by judgment.*

- **`dev/tooling-layers.md`** defines the three layers:
  - **Baker:** what needs Baker's meaning of the data, as data and hooks, with no I/O of
    its own and nothing paid until it is called.
  - **The host:** the operating system, the game's own code, and policy. The stacks'
    `base` is the reference host.
  - **External tools:** a separate process and repository that talks to a game only
    through the project file, the versioned JSON documents, the console and the game's
    commands.
- **The placement test**, three questions asked in order:
  - Would a second host have to copy Baker's rules? Then it is Baker's.
  - Does it need the operating system, the game's code, or a policy choice? Then it is
    the host's.
  - Otherwise it is the external tool's.
  - A need that seems to be both splits, as `stack_files` and the watcher that uses it
    did (D180).
- **Baker's own tiers**, as a table: always, shipping included; development builds; and
  writing on request (`allow_write`). The table lists the Config tools that bind in each.
- **An open question for the owner:** a host kit. The file watcher, the loopback console
  server and the tool commands' shared code touch the operating system, so they are not
  core. Every host rewrites them: the stacks, the Godot integration, and
  `examples/remote-console`. The note lays out three options:
  - leave them in hosts, which is what holds until decided;
  - an optional host-kit library beside the core;
  - the commands' shared code only.
- **Users' half.** `docs/tools.md`, linked from the README, gives the user-facing part:
  - the three parts and how to place a feature;
  - what Baker gives tools, tier by tier;
  - what the host does: watching through `stack_files`, carrying requests through
    `eval_request` on loopback, commands that need the game's functions, and policy;
  - how an external tool talks to a game.

## D185. Project options hold their skipped names

*The baker-godot session's requirement note 0004, from plan C's step 3: a fault in 0.1.0.
`ProjectOptions::skip` was a `std::initializer_list`, whose array lives only to the end of
the full expression that wrote it.*

- **The fault.**
  - **The failing code.** Options built in one statement and passed in the next read freed
    memory: chosen by a condition, kept in a member, or returned from a helper, as in
    `ProjectOptions o = skip_local ? ProjectOptions{.skip = {"local"}} : ProjectOptions{};`.
  - **Why it went unseen.** No compiler warned. A debug build usually read the stale array
    correctly.
  - **What it cost.** An optimized export's scenario runs kept the `local` layer they
    should have left out, so their results depended on the machine, which the option
    exists to prevent.
- **The fix.** `skip` is a `LayerNames`: up to eight `std::string_view`s held in the options
  themselves.
  - **Building it:** from a braced list, so `{.skip = {"local"}}` reads as before, or with
    `add(name)`.
  - **Lifetime:** the options are valid for as long as the strings the names view are.
  - **Cost:** nothing allocates.
  - **The default member initializer** is `LayerNames()`, not `{}`, which MSVC refuses
    to list-initialize (C2797). D173's comment about it goes.
- **Past eight names** a name is dropped, `add` returns false, and `open_project` refuses
  the options before changing anything (`Refused`). Opening a stack with a layer it was
  told to leave out would be the same fault again.
- **Tests** (`tests/data/test_project.cpp`):
  - options chosen by a condition in one statement and passed in the next;
  - options returned from a helper, both ways;
  - nine names refused, with nothing pushed.
  - Under ASan, the first case is the use after scope the old type allowed.
- **0.1.0 has the fault.** The next release's changelog says so: build the options inside
  the call until then, as the published documentation shows.

## D186. A host kit, `baker::host`, beside the core

*The owner's decision on D184's open question. Option 2: an optional library in this
repository, for the host code that every game rewrites.*

- **The first version holds four pieces:**
  - a watcher over `stack_files()` and the project file;
  - the loopback console, moved from `examples/remote-console`;
  - the live loop, from the stacks' `Live`, made general;
  - the tool commands (`check`, `reference`, `diff`, `promote`, `eval`), with hooks for
    the game's own functions and commands.
- **Shipping.** Under `BAKER_SHIPPING` the watcher and the console are inert. The live loop
  and the reading commands work.
- **Where it lives.** `baker::host`, in `src/host/` and `include/baker/host/`, beside
  `baker::shape`.
  - It is under the core's rules, and its public headers pass the same gate.
  - It ships in every release.
  - `baker::baker` does not link it.
- **The plan** is `dev/host-kit-plan.md`: six steps, from the watcher to moving the stacks
  onto the kit, with tests, measurements and acceptance criteria. The stacks' JSON is kept
  byte for byte.

## D187. The host kit, step 1: the target and the watcher

*Step 1 of `dev/host-kit-plan.md` (D186).*

- **The target.** `baker::host` (`BAKER_BUILD_HOST`, ON) is built when `baker::script` is,
  and is not in `baker::baker`. Its pieces:
  - `src/host/` and `include/baker/host/`;
  - `tests/host/` and `baker_host_tests`.
  - Its headers are under the header gate: `check_headers.py` now walks subdirectories,
    and the header-alone test compiles `host/*.hpp` too.
  - `tools/count_lines.py` reports its size apart from the core's. The core count does not
    change.
- **`baker::host::Watcher`** watches exactly what it is given: `watch(cfg.stack_files(),
  more)`, where `more` is the project file, say.
  - **Notifications on directories.** It watches each file's directory through the
    operating system, without recursion: inotify on Linux, `ReadDirectoryChangesW` on
    Windows. It reports only the files in the list, so a swap file, or a data file nothing
    reads, reloads nothing. That is the stacks' watcher, moved and narrowed.
  - **Stamps.** A file whose directory does not exist yet is checked by its write time and
    size, at most every 100 ms, as is every file on systems without notifications.
    - If a watched directory goes away, its files move to stamps.
    - A path with a scheme (`user://`) goes through the host's `StampHook`.
  - **What a poll gives:** `poll()` once a frame, then `changed()` and `newest_write_ns()`,
    on `file_clock_now_ns()`'s clock (since 1970), which a host also gives its Config as
    its time source.
  - **Watching again:** the host re-calls `watch` when `stack_files_epoch()` moves, and a
    directory already watched keeps its handle.
  - **It cannot fail:** a directory the system refuses falls back to stamps. So `watch`
    returns nothing.
  - **Under `BAKER_SHIPPING`** it watches nothing, and `poll()` never reports a change.
- **Tests** (`tests/host/test_watcher.cpp`, six cases):
  - an included file saved;
  - a swap file and an unused data file ignored;
  - a missing optional layer's file appearing;
  - the project file saved, and a file removed;
  - following the stack to an include in another directory after the epoch moves;
  - a directory that does not exist yet, by stamp;
  - the stamp hook for `user://` paths;
  - shipping inert.
  - **A quiet frame allocates nothing**, by the allocation counter, with a stamp check
    falling due within it.
- **One save may report more than once.** Windows reports one save as several
  notifications (the truncate, the write, the size), and they can complete in separate
  polls. The second report costs one more reload, which finds the content unchanged and
  does nothing. The tests collect every report of a save before they check for quiet,
  which CI's Windows jobs showed was needed.
- **Building on MSVC and libc++.**
  - The code that runs in one build only sits in an `if constexpr` block, not after an
    early `return`, which MSVC's `/W4 /WX` calls unreachable.
  - libc++ has no `clock_cast`, so there a file time reaches the system clock through the
    two clocks' offset now.
- **Next:** the console (step 2). The stacks keep their own watcher until step 5 moves them
  onto the kit.

## D188. The host kit, step 2: the console

*Step 2 of `dev/host-kit-plan.md` (D186).*

- **`baker::host::Console`** (`<baker/host/console.hpp>`) is `examples/remote-console`'s
  console, moved into the kit:
  - `listen(port)` on 127.0.0.1 only, with port 0 for any free port, and `port()`;
  - `poll()` once a frame on the Context's thread;
  - `clients()`.
  - **The two kinds of line:** a request, `(ID {command})`, gets `eval_request`'s one line
    of JSON; any other line gets the human reply.
- **The protocol is written down as it was.** Every reply is its lines, then an empty line.
  - The plan meant to drop the empty line after JSON replies. That would leave a client
    that reads up to it (the example's own) waiting forever, while keeping it costs a tool
    a skipped empty line.
  - `\r\n` ends a line too.
- **Changed from the example:**
  - **Pending output.** Each client keeps its unsent replies and the console sends them
    over the next polls. The example dropped a client whenever one `send` did not take a
    whole reply, which a large reply (2 MB in the test) does.
  - **No `SIGPIPE`.** On Linux, `send` passes `MSG_NOSIGNAL`, so a client gone mid-reply is
    not a `SIGPIPE` that ends the game.
  - **Winsock** starts and stops inside the kit, counted across consoles. A host no longer
    calls `sockets_start`/`sockets_stop`.
  - **The socket helpers** (`src/host/sockets.hpp`) are in `baker::host::net`, not the
    global namespace.
  - **One socket a console:** `listen` refuses a second time, and fails cleanly when the
    port is taken.
- **Under `BAKER_SHIPPING`,** `listen` returns false, so a shipped game opens no socket.
- **A quiet poll allocates nothing:** a connected client sending nothing.
- **Users.**
  - `examples/remote-console` links `baker::host`. It keeps a client-side copy of the
    socket helpers, since an example does not reach into `src/`, and its expected output
    is unchanged. Built for shipping, it says it opens no console and exits, and its test
    is registered only for other builds.
  - The stacks' app links `baker::host` and uses the kit's console. Before, it compiled the
    example's `console.cpp`. All 30 stacks tests pass, `test_commands.py`'s console cases
    included.
- **Tests** (`tests/host/test_console.cpp`):
  - a person's line, a tool's request, and an error;
  - a line arriving in pieces, and two lines at once;
  - two clients, and one leaving;
  - a 2 MB reply arriving whole;
  - listening once, and a taken port;
  - a quiet poll allocates nothing;
  - inert under shipping.
- **Docs.** The cookbook's console section and `docs/tools.md` name the kit's console, and
  the plan's note on the separator is corrected.

## D189. The host kit, step 3: the live loop

*Step 3 of `dev/host-kit-plan.md` (D186).*

- **`baker::host::Live`** (`<baker/host/live.hpp>`) is the stacks' `base::Live`, made
  general. It owns a Config, and `open(LiveOptions)` does the rest:
  - **Finding the stack.** It finds the project file with `find_project` from a path at or
    below the project's root, or takes a `Project` the host built (`built`), as a packaged
    game does. With neither it is a `NotFound` error.
  - **Opening it** with the host's `ProjectOptions`: `skip`, and `go_on`, whose problems go
    to `load_errors()`.
  - **Validators:** the check validator, and the shape validator when `baker::shape` is
    built (`BAKER_HOST_SHAPE`).
  - **Tools:** `bind_config_tools`, writing only with `console_write`.
  - **Autorun:** it runs every enabled layer's `#autorun`, then calls `changed`.
  - **Watching and the console:** it watches `stack_files()` and the project file, and
    serves a `Console` on `console_port` if one is given.
- **Each frame.** `begin_frame()`:
  - answers the console;
  - reloads with the watcher's newest save time as the origin;
  - watches again when `stack_files_epoch()` moves (a new include, a layer pushed or
    removed);
  - after any change to the stack (`on_reload_complete`), runs `#autorun` again and calls
    `changed`.
  - `end_frame()` marks the frame visible. The Config's clock is `file_clock_now_ns`, so
    edit-to-see runs from the save.
- **Generalized from the stacks:**
  - The stacks' `data/../baker-project.dta` rule is replaced by `find_project`.
  - Their `local`/`agent` layers and `packs/` directory are whatever the project file says.
  - Logging goes to a `Callback<void(const Error&)>` rather than a list of strings.
  - The host's `reader` and the watcher's `stamp` hook carry an engine's virtual roots.
  - `{live.loop}` stays the stacks' own: `config.loop` already gives the same numbers.
- **A changed project file is reported, not applied.** Re-opening the stack means removing
  every layer and resetting the session's levels, include directories and defines, which
  the Config does not offer as one step. The log says to restart; a reopen can follow if a
  host needs it.
- **Cost of a quiet frame.** It allocates nothing (the allocation counter, with a console
  and a watcher). It is 247 instructions in a release build, by cachegrind: 1,000 frames
  against 11,000 in a small driver, 2,636,614 against 5,106,634, with one console and three
  watched files. Its only system calls are the console's non-blocking `accept` and the
  watcher's non-blocking `read`.
- **Tests** (`tests/host/test_live.cpp`, seven cases):
  - opening from a path below the root, with `#autorun` and the tools working;
  - a built stack, and none at all;
  - a broken layer stopping `open`, and reported with `go_on`;
  - `skip`;
  - a saved file reloaded with its origin, and `#autorun` redefining a function;
  - a new include in another directory watched from the next frame on;
  - a changed project file reported;
  - the console answering, refusing `config.write_back` unless `console_write`, then
    writing the line;
  - a quiet frame allocating nothing;
  - shipping opening the stack with no console.
- **The stacks still use `base::Live`.** Step 5 moves them onto the kit.

## D190. The host kit, step 4: the commands

*Step 4 of `dev/host-kit-plan.md` (D186).*

- **`<baker/host/commands.hpp>`** gives a game's binary the tool commands the stacks run:
  `check`, `reference [--json]`, `eval [--seed N] [--json] "{command}"...`,
  `diff [--layer L]` and `promote [--from L] [--to T] [--write | --patch FILE]`, each with
  `--project PATH`. They live in the game's binary because only it has its script
  functions; an editor, a CI gate or an agent with a shell calls them and reads Baker's JSON.
- **The command line.** `parse_command_line` reads the command, the kit's flags and the
  `{...}` arguments into a `CommandLine` of views into argv. Everything else goes to
  `rest`, in order, so the host reads its own flags (a scenario file, say) from there. A
  flag missing its value, or a seed that is not a number, is an error.
- **What the game gives** (`CommandHooks`):
  - `bind` and `unbind`, its script functions on a fresh Context;
  - `changed`, its read of the structured data, as Live's;
  - `reset`, its state from a seed, before `eval` runs;
  - `extra_trees`, files it wants checked beside the data, or the located problem that
    stops them reading;
  - `built` and `open`: the stack without a project file, and how it opens (a check
    leaves out one person's `local` layer).
- **`run_command`** returns the exit status: 0, `kCommandFailed` (1) when something failed,
  `kCommandError` (2) when it could not run. It returns -1 for a command that is not the
  kit's, so the host runs its own; `command_help()` gives the lines for its usage text.
- **Each command** opens the stack through `Live` without watching, so it reads exactly
  what the running game reads.
  - `check` writes baker.check/1.2. A call to an undefined function fails it (a typo, in
    a tool's or an agent's edit) and is named on stderr. The shapes are checked over the
    merged data when `baker::shape` is built. Data that does not load is still a report,
    with exit 2.
  - `reference --json` writes Baker's three documents as one object:
    `{"reference", "tweaks", "shapes"}`.
  - `eval --json` writes one baker.reply/1.1 line a command, numbered from 1.
  - `promote --patch` writes the change as a unified diff for `git apply`, and nothing
    else. Its names are relative to `patch_root`, else to the project file's directory.
- **Shipping.** `diff` and `promote` refuse with exit 2; the others run.
- **Tests.** `tests/host/game.cpp` is a small game binary over the kit, with a script
  function, a global the reset sets, a `--scenario` flag through `rest` and
  `extra_trees`, the `local` layer skipped, and a command of its own. Its stack is
  `tests/host/stack/`. `tests/host/test_commands.py` (ctest `baker_host_commands`) runs:
  - check: clean data, an undefined call, a value out of its shape's range, a layer that
    does not load, the game's extra trees, and the skipped layer;
  - reference, as Markdown and JSON;
  - eval: on the game reset with the seed, and an error as a reply;
  - diff, `promote --patch` (one line, its comment kept, nothing written) and
    `promote --write`;
  - the game's own command, an unknown command, a bad flag;
  - under shipping, the refusals.
- **Size.** `baker::host` is 1,231 lines of its 1,500, from 773.
- **The stacks' commands are unchanged** until step 5 moves them onto the kit; their
  `test_commands.py` then compares the JSON byte for byte.

## D191. The watcher maps virtual paths to disk files; every live edit moves the epoch

*Requirement notes 0005 and 0006, from the Godot integration.*

- **Mapping a host's paths to the disk (0005).**
  - **The need.** Engines name files through virtual roots (a project root, a per-user
    root) that are ordinary directories during development. A host whose stack names its
    layers that way had to route every path through the stamp hook, so each file was
    polled at most every 100 ms and the system's notifications went unused.
  - **The hook.** `Watcher::set_disk_path_hook(DiskPathHook)`, where `DiskPathHook` is
    `Callback<bool(std::string_view path, TextSink out)>`, the shape of the session's
    reader. It writes the file on the disk a path is, or declines (a packaged archive's
    file has none). A declined path goes to the stamp hook, or to the disk as given, as
    before.
  - **When it runs.** It is asked in `watch()`, never in `poll()`, so a quiet frame still
    allocates nothing.
  - **What is reported.** The watcher names a change by the path the host gave (in
    `changed()`, and so in sources and reload records), not by the disk path.
  - **In Live.** `LiveOptions::disk_path` passes the hook to Live's watcher, beside
    `reader`.
- **Every live edit moves `Config::epoch()` (0006).**
  - **What was wrong.** The epoch moved only when the Config merged, so no `set()` moved
    it: neither the first one into a path, which adds a scratch entry without a merge, nor
    the fast path. The comment said only the fast path was left out.
  - **Now.** Both increment it: one increment, with no allocation and no other work on
    the fast path. `clear_scratch`, write-back, `promote` and `restore` already merged,
    and so already moved it.
  - **What a host does with it.** It compares `epoch()` once a frame to tell that what it
    shows or caches is stale. That covers edits it did not make: a tool's
    `{config.set ...}` through the console, or a bound tweak's.
  - **Cost.** `bench_cache`'s fast-path set, three runs each (two samples a run), on the
    same machine against a worktree of main: before, 60.8 to 68.4 ns; after, 61.8 to 67.1
    ns. That is within the noise.
  - **Independent of the journal.** It moves whether the edit journal is on or off. Under
    `BAKER_SHIPPING`, where live edits are refused, they do not move it.
  - **Telemetry is unaffected.** Each `ReloadRecord` keeps the epoch after its own change,
    and `mark_visible` matches records by their stored epoch, so edits between a reload
    and its frame do not disturb it.
- **Live's `changed`.** `begin_frame()` calls `changed` once when the epoch moved without
  a change to the stack, however many edits there were. It notes the epoch after `changed`
  and `#autorun` return, so a value they set themselves does not call `changed` again.
- **Tests.**
  - The watcher: a `res://` path mapped to a temporary file is watched by notification
    (`by_stamp()` counts only the archive's file), and its change is reported by the
    `res://` name.
  - The Config: every kind of live edit moves the epoch with the journal off, and taking a
    snapshot does not. The existing fast-path test now expects one increment.
  - Live:
    - `changed` fires once a frame for edits made directly, through the fast path and
      through script, and not on a quiet frame;
    - a stack named by `res://` paths, read through the reader and watched through the
      disk-path hook, reloads on a save, and its source still names `res://`.

## D192. The host kit, step 5: the stacks run on the kit

*Step 5 of `dev/host-kit-plan.md` (D186).*

- **`base::Live` is now the stacks' conventions over `baker::host::Live`.** The kit's Live
  leaves those conventions out on purpose (plan §3.3), so the stacks keep them in a
  wrapper:
  - **The stack.** `data_stack(data_dir)` gives two things. One is the path the kit finds
    `baker-project.dta` from: the data directory, when the file is beside it, so a broken
    project file is still reported as `baker-project.dta`. The other is the built stack
    (`default`, optional `local` and `agent`, pack levels `engine`, `game`, `task`) for a
    packaged game without one.
  - **Leaving out `local.dta`** for a simulation or a check.
  - **`{live.loop}`.**
  - **The log as lines** for the panels and stderr.
  - The class keeps its interface, so the app, `sim` and the stacks' Live tests are
    unchanged. It is 202 lines against 252.
- **`base::Watcher` is gone.** The kit's watcher watches exactly the files the stack read,
  packs and includes among them, where the stacks' watched the data and packs
  directories. Its tests went with it; the kit's own watcher tests cover the same cases,
  on Windows too. The `Wine` note in the base README went with it.
- **The console comes through Live.** `base::LiveOptions::console_port` passes the port to
  the kit, which serves the console from `begin_frame()`. The app prints the port it
  listens on, as before.
- **The commands.** `base::main` now parses the line with `parse_command_line`. It reads
  its own flags (`--data`, `--sim`, `--metrics`, `--out`, `--scenario`, `--seeds`,
  `--step-hz`, compare's directories) from `rest`, and refuses anything else, as before.
  `sim` and `compare` stay the stacks' own; everything else goes to `run_command`:
  - **The hooks:** the `Game` (bind, unbind, load, reset); `extra_trees` (the scenarios and
    objectives check reads, an objective that does not load being a located load
    problem); the built stack; and `local` left out.
  - **Paths:** the data directory is the project path and the patch root, so a patch
    still names `default.dta` and applies from `data/`.
  - `tools.cpp` is 301 lines against 576: check, reference, eval, diff, promote and the
    unified diff moved out.
- **Changes a person sees:**
  - `diff`'s heading reads `layer 'agent' changes:` where it read `agent.dta changes:`.
  - `promote --write` ends `layer 'agent' is unchanged`.
  - An objective file that does not parse now gives check's JSON with the problem under
    `load` (exit 2), where it printed only the message.
  - `diff --layer` and `promote --from` name another layer.
  - The kit's `command_help()` no longer names `--project`. A host names its own location
    flag; the stacks' is `--data`, and the kit's test game prints `--project` itself.
- **Tests.** All 30 stacks tests pass unchanged, `stacks_duel_commands`
  (`test_commands.py`) included.
- **The same bytes.** The duel from main and from this change, Release builds, each on its
  own copy of the stack, ran the same 13 cases: check (clean, an agent layer, an undefined
  call, a shape error, a broken file), reference and `--json`, eval and `--json`, diff,
  promote, `promote --patch` and `sim --json`. Exit status, stdout, stderr and the patch
  are identical, except `diff`'s heading.
  - **A gap the comparison found.** The reference lost `{live.loop}`: `base::Live` bound it,
    and the kit's commands do not go through `base::Live`. The stacks now bind it in the
    commands' `bind` hook too, through one `bind_live_loop`.
- **Edit-to-see on the cube.**
  - **The method.** A Release build, headless at 60 frames a second, with 30 saves of
    `local.dta` 250 ms apart, read through `{live.loop}`. Three runs, before and after.
  - **Medians:** before 6.8, 11.2 and 3.8 ms; after 3.8, 7.0 and 7.7 ms.
  - **Worst:** about 17 ms in every run, one frame.
  - **Reading it.** The spread is which part of a 16.7 ms frame a save lands in; the move
    changed nothing measurable.
- **Size.** The stacks' live, watcher, tools and app files are 803 lines, from 1,397.
  `baker::host` is 1,251 of its 1,500.

## D193. The console's sockets send at once; `config.clear` drops one live edit

*Requirement notes 0013 and 0014, from the editor integration.*

- **Pipelined requests (0013).** The note measured 60 pipelined requests at 48–60 ms on
  the Duel stack. It describes a console that sends each reply as its own small write,
  which Nagle's algorithm holds for the client's delayed acknowledgement. That was the
  example console the stacks used before the host kit (D188). The kit's `Console` already
  answers every complete line of a poll and sends the replies in one write.
  - **Measured on the kit's console.** Duel, Release, headless at 60 Hz, ten batches of
    `config.explain` requests. Sent in one write: 60 or 200 requests take 16 to 17 ms,
    one frame; 1,000 take 14 to 20 ms; 4,000 take 18 to 38 ms. Sent as one write each,
    60 or 200 take 33 ms, two frames. That delay is the client's own Nagle: its second
    write waits for the first one's acknowledgement, and the requests land in two polls.
  - **`TCP_NODELAY` on each client socket** anyway (`net::set_nodelay`, at accept), as the
    note proposes. Then a later poll's write never waits on the acknowledgement of an
    earlier one: the case of a batch whose replies outrun the socket's send buffer and
    finish over several polls, or a client that holds acknowledgements longer. On Linux
    loopback it measured no change (1,000 requests 15 to 20 ms against 14 to 20; 4,000, 18
    to 38 against 24 to 36), since a client that keeps reading keeps acknowledgements
    flowing. It costs nothing without a client.
  - **No test.** A timing test would be as noisy as these numbers.
- **`{config.clear PATH}` (0014)** drops one path's live edit, as `clear_scratch(path)`
  does, so the value is the files' again, and the journal records the edit reverted.
  - **What it returns.** 1 if there was an edit to drop, 0 if not; a path with no live
    edit, or no value at all, is not an error.
  - **No edit, no change.** A path with none changes nothing: `clear_scratch` would merge
    and move the epoch, so the tool looks in `unsaved()` first.
  - **No path, no wipe.** Clearing all of scratch is not offered; `{config.clear}` with no
    path is an arity error, so a tool probing whether the command exists cannot drop every
    edit.
  - **Where it is bound.** In development builds, beside `config.set`, and not behind
    `allow_write`, since it writes no file.
  - **Its test:** dropping one of two edits, the journal's `reverted`, 0 twice with the
    epoch unmoved, and the bare call failing with the other edit kept. The shipping test
    checks it is not bound.

## D194. The host kit, step 6: docs, the example, the integrations

*Step 6 of `dev/host-kit-plan.md` (D186); the plan is done.*

- **`examples/host`** is the acceptance's small host: one `main` of 64 lines, comments
  included.
  - **Commands.** With a command it runs the kit's commands, with `bind` its only hook;
    `play [--frames N] [--console-port N]` is its own command.
  - **Play.** It runs `Live` with the console, and its `changed` prints a tweak and how
    many times the data's `#autorun` called the game's `spawn`.
  - **Its stack:** a project file, a default layer with a shape, and an optional `local`.
  - **Tests.** Two CTest cases: `check` writes a passing report, and three frames of
    `play` print `player speed 4.5, 3 spawned`. Both run in shipping builds too, where the
    stack still opens and no console listens.
  - **A lesson it taught.** Its first `spawn` printed to stdout, which put a line ahead of
    `check`'s JSON. A game's functions must keep stdout clean for the commands, so the
    example counts instead, and `docs/tools.md` says a game's functions must print nothing
    to stdout while a command runs.
- **`docs/tools.md`** has a section on the host kit:
  - what it is, how it is built (`BAKER_BUILD_HOST`), and what shipping turns off;
  - a short part for each piece: `Live`, `Watcher` (with the disk-path and stamp hooks),
    `Console`, and the commands, with a table of them;
  - "What the host does" now says each duty has a ready-made form there.
- **Elsewhere in the docs:**
  - **The cookbook's watching-files bullet** points at `Live` first, then says how to
    watch the files yourself.
  - **The README** lists `baker::host` among the targets, `BAKER_BUILD_HOST` among the
    options, and the kit among the features.
- **The integrations are told** what they can drop once 0.2.0 ships:
  - **The editor session:** a game that links the kit serves its console and its commands
    the same way the stacks do, so the server can count on `config.clear` and on prompt
    pipelined replies.
  - **baker-godot:** it can replace its own watcher with `Watcher` and the disk-path hook
    (0005), its console with `Console`, and its change tracking with `epoch()` (0006),
    keeping its own file access through its reader.

## D195. The kit's commands read through the host's reader and write where it says

*Requirement note 0007, from the Godot integration.*

- **The need.** An engine runs the game's own binary as its tool, but names its files
  through its own roots and owns the process's stdout: it prints its banner and messages
  there. The kit's commands read the stack from the disk alone, and wrote only to stdout.
- **`CommandHooks::reader`** is the same `LoadSession::Reader` Live and the Config take. The
  commands open the project file and the layers through it, and `promote --patch` reads the
  text it compares against through it, so a stack named under a virtual root reads the
  same in a command as in the game. A patch's names are still relative to `patch_root`;
  with a virtual root, a host sets `patch_root` to the directory on its disk the patch
  applies from, or the "apply it from" hint names the root (`game:`).
- **Where the output goes.** In order:
  - `--output FILE` (`CommandLine::output`) writes it to a file; a failure to write it is
    exit 2, as a patch that cannot be written already was.
  - Otherwise `CommandHooks::output`, a sink the host routes.
  - Otherwise stdout, as before.
  - Messages for a person still go to stderr.
- **How.** `run_command` gathers the output while the command runs (`out` appends to a
  thread-local buffer) and sends it once the command is done. The exit statuses are as
  they were. The commands' output is small (a report, a diff, a reference), so gathering
  it costs nothing that matters.
- **Why `--output`, not `--out`.** The note's integration uses `--out FILE` of its own,
  and the stacks already read `--out DIR` for `sim`. The kit's flag must not take a name
  hosts use, since `parse_command_line` consumes it before the host sees `rest`.
- **Tests** (`tests/host/test_commands.py`, a new case; the test game has `--root DIR`, a
  reader under `game://`, and `--to-stderr`, a host sink):
  - check reports a shape error located in `game://data/agent.dta`;
  - eval reads through the reader;
  - `promote --patch` compares against what the reader reads;
  - `--output` writes the report with stdout empty, and exits 2 for a path that cannot be
    written;
  - the host's sink gets eval's output.
  - The 30 stacks tests pass unchanged.

## D196. A symbol literal interns once per literal

*From a reading of the book Game++ (sections 0x21–0x27): interning a literal at every
use is the string-pool trap.*

- **What was wrong.** `"price"_sym` called `Symbol(std::string_view)` on every
  evaluation: the table's mutex, a hash and a probe. On `bench_lookup`'s 20-child array
  that is 17 ns a lookup, beside 6.5 ns with a Symbol held in a variable. Code written
  the natural way paid it every frame, and so did an off-thread `LayerChecker` (D167)
  queueing on the same mutex.
- **Now.** `operator""_sym` is a literal operator template over `detail::SymbolLiteral`
  (C++20 class-type template arguments). Each distinct literal is one instantiation,
  which holds its Symbol in a function-local static, interned on the first call (one
  static per distinct text, shared by every site that spells it); after
  that a call is the static's guard and one load. Call sites are spelled as before.
  `Symbol(text)` still interns on every call, for text made at run time.
- **Measured** (`bench_lookup`, release, this container, best of 7 × 2M calls):

  | row | before | after |
  |---|---:|---:|
  | `find_float(key)`, a held Symbol | 6.47 ns | 6.5 ns |
  | `find_float("key19"_sym)` | 17.03 ns | 9.30 ns |
  | `find_float("key19")`, by `std::string_view` | 17.09 ns | 18.33 ns (noise) |

  The 2.8 ns the literal still costs over a held Symbol is the guard check; a loop that
  looks up the same key millions of times should still hold the Symbol.
- **Compilers.** GCC 13, Clang 18 and MSVC 2022 accept the form; the matrix (C++23,
  EASTL, shipping, sanitizers) and CI (MSVC, libc++, TSan) are the check.
- **Tests.** The row above is in `bench_lookup`; the existing tests use `_sym`
  throughout and exercise it.

## D197. The symbol table reads without its lock

*From a reading of the book Game++ (sections 0x40–0x47, and a parse profile prompted by
0x20): remove the shared point rather than lock it faster.*

- **What was wrong.** Every `Symbol(text)` took the table's mutex, to read as well as to
  insert. Under callgrind a text parse spent 13% of its instructions interning (7.4% hashing
  and probing, 4.2% in the mutex, 1.4% comparing), and with the symbols already interned
  from the previous parse. From threads, interning serialized: 24 ns alone, 80 ns a call
  with two threads, 193 ns with four (`intern_threads` driver, this container).
- **Now.** The table is append-only and its entries immutable, so a read needs no lock:
  a reader loads the current table, probes it, and either finds the entry or reaches an
  empty slot; only then does it take the mutex, probe again (another thread may have
  inserted it) and insert. Growth builds the new table under the lock and publishes it
  whole; the old table is leaked, since a reader may still be probing it, and geometric
  growth bounds the total. Slots are `std::atomic` pointers with acquire loads and release
  stores; an entry is complete before the store that publishes it.
- **Measured** (release, this container, best of 10 or 7, three runs each):

  | | before | after |
  |---|---:|---:|
  | `bench_parse`, 4.2 MB of config text | 200–202 MB/s | 207–209 MB/s |
  | `bench_lookup`, `find_float("key19")` by text | 17.1–18.3 ns | 14.6 ns |
  | `bench_lookup`, `find_float("key19"_sym)` (D196) | 9.3 ns | 9.0 ns |
  | `Symbol(text)` of an interned name, 1 thread | 23.7 ns | 8.4 ns |
  | the same from 2 threads, per call per thread | 80.5 ns | 6.9 ns |
  | the same from 4 threads | 193.3 ns | 7.3 ns |

  Allocations per parse are unchanged (43). The table grows by leaking the old slots
  array: for a program that interns 100,000 names, about 3 MB of slots over the lifetime,
  against the names' own 64 KB blocks that were never freed either.
- **Tests.** `test_core`: four threads intern shared and private names while the table
  grows; shared names are one symbol, every name reads back; TSan in CI runs it.

## D198. A tweak's callbacks may change the Config, and cannot loop

*From a reading of the book Game++ (sections 0x2D and 0x55): a listener that changes the
list while it is walked, and listeners that notify each other back.*

- **What was wrong.** `TweakBase::notify` walked `on_change` by reference. A callback that
  added a callback to the same tweak moved the table under the walk (undefined behaviour,
  though no test did it). A callback that set a tweak whose callback set this one back
  recursed until the stack ran out; the header said nothing about either.
- **Now.** `notify` walks by index over the count at entry, so a callback added from
  inside one runs from the next change; and a tweak being notified is not notified again
  until its callbacks return, so two tweaks whose callbacks set each other each notify
  once. The value still changes; only the second notification is elided. One `bool` in
  the tweak's `Extra`, which only tweaks with callbacks have; one branch in `notify`, which
  runs on a change, never on a read.
- **Reload callbacks** already ran over a copy (`on_reload`) or by index with the count
  re-read (`on_reload_complete`); a test now says so.
- **Tests** (`test_config`): a callback sets another tweak, which notifies once; two
  callbacks set each other and each runs once; a callback added from inside runs next
  time; a reload callback removes itself and another while notified, and a completion
  removes itself.

## D199. The lexer's atom-end test is a table

*From a reading of the book Game++ (section 0x20): a class table beats a chain of
compares for a byte scan.*

- **What changed.** `is_atom_end` (`src/data/text.hpp`) tested nine conditions a byte;
  it indexes a 256-entry `constexpr` table. `lex_atom`'s loop is one load and a branch a
  byte.
- **Measured** (`bench_parse`, 4.2 MB, release, this container): 207–209 MB/s before
  (after D197), 209–213 MB/s after, three runs each; under cachegrind the parse runs
  4,072,722,831 instructions before and 3,926,411,030 after, 3.6% fewer. Allocations
  unchanged.
- **What remains** in the lexer, from the callgrind profile that found this: `lex_token`,
  `lex_atom` and `classify_number` are 40% of a parse, `classify_number` scanning each
  atom a second time. A one-pass lexer that classifies while it scans is the next
  experiment, and a larger change.

## D200. A new watch list keeps an edit made since the last poll

*Requirement note 0008, from the Godot integration.*

- **What was wrong.** `Watcher::watch()` took a fresh stamp of every file. An edit made
  between the last poll and the new list counted as already seen, and the live loop never
  reloaded it until the next save. The list changes exactly when someone is busy with the
  files:
  - a write-back creates a missing layer's file, then the person edits it;
  - an `#include` is added and the included file saved a moment later;
  - a tool writes several files at once.
  It shows first on a fresh machine, where a per-user layer's file and its directory do
  not exist when the game starts.
- **Now.**
  - **A file that stays in the list keeps the stamp last seen of it.** If the file differs
    from that stamp now, it is marked pending and reported at the next poll, with its write
    time as the origin. This covers a file whose directory appeared, so that it moved from
    stamps to the system's notifications, and a path the stamp hook answers for.
  - **A file new to the list is stamped as now.**
  - **The stamp follows what was reported.** A file watched through notifications updates
    its stamp when a change to it is reported, so the comparison is against what was
    reported, not against what `watch()` saw. A change both pending and notified is
    reported once.
- **Cost.** The comparison happens in `watch()`. `poll()` checks one flag before its usual
  work, and a quiet frame still allocates nothing, per the existing test.
- **Tests** (`test_watcher`, one case; both subcases fail on the previous watcher):
  - a stamped file whose directory appears with its first save between two lists is
    reported, and a file new to the list is not;
  - a hooked path changed between the last poll and a new list is reported at the next
    poll, once, with its write time.

## D201. The Game++ reading's designs: instruction counts, threading docs, drop-in layers

*The designs of the Game++ reading that D196 to D199 did not build, with the owner's
decision on each.*

- **Instruction counts: a local tool, not a CI gate.** The reading found cachegrind's counts
  deterministic, run to run. But counts move with the compiler, so a committed baseline would
  break whenever a CI runner's compiler is upgraded. Instead:
  - **`tools/count/`** is a small CMake project, a driver of fixed workloads built against any
    Baker tree, so both sides run the same driver source. The workloads:
    - `parse`: 16 KB of config text;
    - `lookup` and `lookup_text`: `find_float` on a 20-child array, by Symbol and by text;
    - `set`: `Config::set`'s fast path;
    - `frame`: a quiet frame of the host kit's `Live`.
  - **`tools/count_instructions.py`** builds the driver against a base commit, in a worktree,
    and against the working tree. It runs each case under cachegrind with N and 2N operations
    and prints the difference over N as a Markdown table.
  - **Deterministic.** On this commit against itself, every case is identical (parse
    1,849,845; lookup 203; lookup_text 365; set 631; frame 197 instructions per operation).
    A run takes about a minute.
  - **A lesson from building it.** The first lookup case read its array with `find_array`,
    which returns the value after the tag, so every lookup took the error path and counted
    1,657 instructions. The driver now checks each case's first lookup and refuses to run
    if it fails. Natively the corrected case takes 14 ns a lookup, against
    `bench_lookup`'s 11 ns for the same key.
  - **CLAUDE.md's Benchmarks rule** now names both tools.
- **Threading docs.** The cookbook's new "Threads" section collects what was said only in
  headers:
  - read through references;
  - copy a Node to keep it, on the game's thread: one count per load contends across
    threads, as the reading measured: 11.6 ns a copy on one thread, 85 on two, 158 on four;
  - a reload is the frame's swap point: a raw reference across it dangles, and a `Ref`
    keeps the old tree;
  - tweaks are read atomically one by one, not as a set;
  - checks off the game's thread take `checker()`;
  - symbols may be made from any thread;
  - `set_stack_budget` on a thread with a small stack.
- **Drop-in layers: deferred.** `dev/drop-in-layers-note.md` stays as the proposal, marked
  deferred. The explicit list (the project file, `#include`, `push_layer`) remains the only
  way a file joins the stack, until a host or an integration asks with a requirement note.
  No one has asked, and the note's own main risk is a stray file joining the game.
- **The one-pass lexer** is run as an experiment, with the bar the reading set: kept only if
  a parse runs at least 10% fewer instructions, with an agreement test holding its number
  grammar to `classify_number`'s. Its D-entry gives the result either way.

## D202. The one-pass lexer: not built, its ceiling is under the bar

*The experiment D201 started, from the Game++ reading: classify numbers during the atom
scan instead of in a second pass, kept only if a parse ran at least 10% fewer instructions.*

- **The profile first** (callgrind, `tools/count`'s `parse` case: 200 parses of 16 KB of
  bench_parse's config text, RelWithDebInfo). Each function's own instructions:
  - `lex_token`: 13.2%, of which the whitespace and comment skip is about 3.8%, about ten
    instructions a byte of whitespace;
  - `lex_atom`, the scan to the atom's end: 8.6%;
  - `classify_number`: 5.8%;
  - fast_float, the float conversion: 3.9%.
  The tree-building half is the rest: `Parser::run` 12.1%, `read_string`'s own 11.8%,
  `push` 6.6%, the arena, interning.
- **The ceiling.** The proposal removes `classify_number`'s second pass and could put the
  whitespace skip on a class table. If both cost nothing at all, a parse would save 9.6%.
  A real version saves less:
  - integers must still be accumulated, in the scan instead of after it;
  - floats still go to fast_float;
  - a table for whitespace saves part of ten instructions a byte, not all of them.
  The bar cannot be met, so the experiment stopped at the measurement; nothing was written.
- **Real data has fewer numbers, not more.** The reading expected tuning files to be more
  numeric than the benchmark's text. Parsing the stacks' 20 KB of data, scenarios and
  objectives (`baker_parse_corpus`, Release), `classify_number` is 4.4% of the parse,
  against 6.5% on the benchmark's text.
- **What remains true:** a number is read twice, once to find its end and once to classify
  it. If a later profile (a larger, number-heavy load) puts `classify_number` above 10% of
  a parse, the proposal is the right shape, with an agreement test against
  `classify_number`'s grammar over the corpus and the fuzz regressions. The proposal's
  text stays on the `gamepp-reading` branch.

## D203. A field's allowed symbols: `(one_of ...)`

*Requirement note 0015, from the editor integration.*

- **The need.** A symbol field is the data's enumeration: a button, a damage type, a
  behaviour, a material. Its allowed values lived in prose (`desc`) or in the code that
  switches on them. So:
  - a typo passed `check` and failed, or did nothing, in the game;
  - an editor could offer only the values the data already used;
  - an agent had to read the code to learn the choices.
- **Shapes.** A `symbol` or `(list symbol)` field may list what it allows:
  `(button symbol (one_of light heavy kick special))`.
  - **Checking.** `check` reports a value outside the list as an error, as it reports one
    outside a range: `'button' is 'lite', not one of light, heavy, kick, special`, located
    by file, line and path. A list of symbols checks each element. Commands and variables
    are not checked, as before.
  - **Cost.** A list is checked by comparing interned symbols, a pointer compare each. A
    field without a list pays one emptiness test per value.
  - **Declared again.** A field adds the new list's symbols to the old, in the order
    written, as the note asks ("a later layer may add a symbol").
  - **Packs.** Adding a symbol to a harder pack's list loosens it (D145): a warning, and
    the harder list holds.
  - **Mistakes.** A list on a field of another type, or holding something other than
    symbols, is a located declaration error.
  - **`Field::one_of`** is a `List<Symbol>`, kept in the written order, and
    `baker.shapes/1.1` writes it.
- **Tweaks.** `TweakMeta::one_of`, a span of names in code, or `(one_of ...)` after the
  value in data, whose list wins, as the data's range does. `TweakBase::one_of()` reads it,
  `baker.tweaks/1.1` writes it, and the value's metadata strips it, as it strips the other
  keys.
  - **Metadata only, as a tweak's range is.** Nothing checks a tweak's value against its
    range today; checking is the shapes' work. A tweak's list is for panels and editors to
    offer, and a shape's list is what `check` enforces. The editor session is told so.
- **Versions.** Both documents gain the `one_of` field, so both take a new minor version,
  `baker.tweaks/1.1` and `baker.shapes/1.1`, by the documents' rule.
  `docs/reference-json.md` describes the field.
- **Duel** declares its enumerations instead of describing them:
  - `button` lists `light heavy kick special` in place of a `desc` that named them in
    prose;
  - `guard` lists `mid low overhead`.
  The data uses only these, as `fight.cpp` reads them; `(button lite)` in the agent's layer
  now fails Duel's `check` with the error above. All 30 stacks tests pass.
- **Measured** (`tools/bench_compare.py --bench layers_shape --runs 5`, against main):
  every row of the shape-checking benchmark was the same or 2 to 4% faster, three of them
  beyond the noise. Under cachegrind the whole benchmark runs 18,524,674,000 instructions
  against 19,054,221,298 on main. That count is deterministic: main twice differs by 545
  instructions. The fall is the compiler's arrangement of the check's value loop after the
  change; the added work is one test per value. Not traced further.
- **Tests:**
  - shapes: a value and a list element outside their lists; values inside and a command,
    which pass; a redeclaration adding in order; the JSON; the two declaration errors;
    a softer pack adding a symbol;
  - tweaks: the code's list and the data's, with the value read without its metadata;
  - the two JSON documents' expected bytes at 1.1.

## D204. Layers the project file marks for development only

*Requirement note 0009, from the Godot integration.*

- **The need.** Development layers sit beside the shipped data: one person's tuning, an
  agent's proposal awaiting review. A packaging step that takes the data directory whole
  takes them too, and an agent's proposal left on the machine that builds a release then
  ships, unreviewed, above the default layer, and wins. `optional` is not the same thing:
  an optional layer whose file is present loads in every build.
- **`dev_only`** is a layer flag in the project file, beside `optional` and `disabled`, in
  any order after the path: `(agent "data/agent.dta" optional dev_only)`.
  `ProjectLayer::dev_only` carries it, and a Project built in code sets it the same way.
  - **Shipping builds.** `open_project` never pushes such a layer under `BAKER_SHIPPING`,
    whatever its file says. Development builds load it as before.
  - **Packaging.** A packaging step lists the marked layers' files from `read_project`
    alone, no Config: `for (l : project.layers) if (l.dev_only) exclude(l.path)`. The paths
    are as the project names them; a file such a layer only `#include`s is the step's to
    know, which the docs say.
  - **Tools.** `ProjectOptions::skip_dev_only` leaves every marked layer out, as a shipping
    build does: one option instead of a name each.
- **The stacks** mark `local` and `agent` dev_only, in each project file and in
  `base::data_stack`'s built stack for a packaged game.
  - **Commands are unchanged.** They still leave out only `local`, by name: `check` and
    `sim` exist to judge the agent's layer, so they do not use `skip_dev_only`.
  - **One test line.** `stacks/tools/test_commands.py`, which rewrites the project file by
    replacing the agent's line, matches the line's new text.
  - **Packaging, not changed here.** The stacks' CI packaging step still copies `data/*`
    whole into a Release build. That build is not a shipping one, so its marked layers
    still load if their files ship; making that step read the project is a stacks change
    for the owner to call.
- **Docs.** The cookbook's project-file section gives the flag, the packaging pattern and
  `skip_dev_only`, and `project.hpp`'s comment shows the loop.
- **Tests** (`test_project`):
  - the flag is read in either order after the path;
  - the files to leave out are listed from the project alone;
  - in a development build the marked layers load; under shipping they do not, with
    their files present (the shipping matrix runs the same test);
  - `skip_dev_only` leaves them out;
  - the error for an unknown flag names `dev_only`.

## D205. The stacks' packages leave out their development layers

*The owner's call on the follow-up D204 named.*

- **What was wrong.** The CI step that packages each stack for Windows copied `data/*` whole.
  An `agent.dta` or `local.dta` present on the machine that built the package would ship,
  and the packaged game (a Release build, not a shipping one, with the stack built in code
  for want of a project file) would load it above the default layer.
- **`stacks_<game> dev-files`** prints the files of the layers the project marks
  `dev_only`, one a line, as the project names them (`data/local.dta`, `data/agent.dta`).
  It reads the project with Baker's `read_project`, as the game does, so the packaging step
  needs no parser of its own and follows the project file as it changes.
- **The package step** removes those files from the package after copying the data. It
  first plants an agent layer, an agent's proposal left on the build machine, and fails if
  the package still carries it. Simulated locally for Duel: a planted `agent.dta` and
  `local.dta` are left out, and `default.dta` stays.
- The command is in `stacks/agent.md`'s list.

## D206. `check` holds the data to the tweaks the game declares

*Requirement note 0010, from the Godot integration.*

- **The need.** A tweak declares a tunable: its path, its type, often its range or list.
  `check` held data to shapes but not to tweaks, so a game declared each tunable twice or
  its gate passed proposals that could not work. Three edits each passed `check` with exit
  0: `(height "tall")` for a float tweak, `(height 1000)` against a range of 16 to 320, and
  `(hieght 120)` beside `height`. The game then played on a default, or on a value its
  designer ruled out, with nothing on the record.
- **`check_tweaks(root, registry)`** (`<baker/tweak.hpp>`, the data library) holds a merged
  tree to the registered tweaks. It changes no tweak: conversion goes through the tweak's
  own `assign` without applying. It returns `TweakFindings`.
  - **Errors.** A value that does not convert to its tweak's type (located, as the bind
    warning was); a number outside the tweak's range; a symbol outside its `one_of`. The
    data's own `(range ...)` and `(one_of ...)` after the value win over the code's, as they
    do for panels.
  - **Warning: a tweak whose path the data lacks.** The tweak keeps its default; a default
    in code is a choice, so this never fails.
  - **Warning: a key beside a group's tweaks that no tweak reads**, as a misspelled key
    looks: `'hieght' in 'jump' is read by no tweak; its tweaks read air, buffer, height`.
    - **Which groups.** Only groups below the top level, where some tweak reads a sibling,
      so structured data and scenarios stay quiet.
    - **Which keys count as read.** A child that leads to a deeper tweak (`air` for
      `jump.air.time`) is read.
    - **Order.** The names are sorted, so the message does not depend on the order of
      registration.
- **In the report.** `check()` of a Config fills `CheckReport::tweak_errors` and
  `tweak_warnings` from the registry that Config binds (`Config::tweak_registry()`, new).
  Tweak errors fail `ok()`. `baker.check/1.3` adds the two lists, the text form prints them
  as `tweak:` and `tweak warning:` lines, and `docs/check-json.md` describes them. The
  kit's and the stacks' `check` commands get them with no change of their own.
- **Cost.** Nothing new on a tweak's path: the work is in `check`, which resolves each
  tweak's path once and lists each group's children once.
- **The stacks.** Their committed data passes their own tweaks. Stuntline has three
  warnings: `chase_distance`, `chase_height` and `patience` have no value in the data and
  run on their code defaults. That is the finding the warning exists for, and the stack's
  to settle.
- **Tests:**
  - in `test_tweaks_json`: clean data, top-level structured data quiet, the note's three
    edits (a conversion error, a range error located at its line, a misspelled key), a
    missing tweak, the data's own range and list winning, and a list violation;
  - in `test_check`: `check()` of a Config filling both lists, failing on the error, the
    JSON's new list, and a Config without a registry staying quiet;
  - the expected JSON documents moved to 1.3.

## D207. Plan A, the agent bridge, is closed

*The owner's decision.*

- **What happened.** The owner archived `baker-mcp` and its session. The MCP server showed
  no benefit over what an agent already has: the game binary's commands and the
  stacks-agent skill.
- **Why that settles it.** This is the comparison the plan itself made its kill criterion
  (`dev/integration-plans.md`, Plan A, A3): the server had to earn its place against the
  CLI and the skill.
- **What stays in Baker.** Everything the plan asked of Baker is used by the commands, the
  editor integration and the stacks:
  - `eval --json` and `baker.reply`;
  - check's report and its gate;
  - the reference JSON;
  - `promote --patch`;
  - the host kit's `run_command`.
  Nothing in Baker depended on the server, so nothing is removed.
- **The record.** Plan A's section and the summary table are marked closed. The
  remaining integrations are the editor (B), Godot (C) and published overlays (D).

## D208. Scenarios a tool can find and run: the kit's `sim` and `compare`

*Requirement note 0016 (`dev/scenario-runner-note.md`); the owner's answers: the host kit,
the stacks move onto it, `compare` included.*

- **The need.** A tool (an editor's test view, CI, an agent) should find a game's scenarios
  and objectives, run one by name with a seed, and read a located, versioned result,
  without knowing the game. Until now only the stacks could, in their own format.
- **The project file** gains three optional entries, read by `read_project`, ignored by
  `open_project`, each relative to the project file: `(tool PATH)`, the binary that answers
  the commands (`Project::tool`, `tool_at`); `(scenarios PATH...)` and
  `(objectives PATH...)`, files or directories (`Project::scenarios`, `objectives`).
- **The host kit's runner** (`src/host/scenarios.{hpp,cpp}`, internal):
  - the stacks' `(scenario ...)` and `(objective ...)` forms, each kept with its file and
    line, and a malformed form an error at its line;
  - a run reset with the seed (`$seed`), its start commands, fixed steps through the new
    `CommandHooks::step` with the scheduler ticked and each `(at ...)` run on time, then
    each objective's measure and pass. Steps are counted from integer nanoseconds per
    step, so a scenario takes the same steps everywhere;
  - `(over median)` objectives judged once per scenario on the median over the seeds.
- **Commands.** `sim [--scenario NAME]... [--seed N | --seeds A-B] [--step-hz N] [--json]
  [--results DIR]` and `compare --before DIR --after DIR`. `--scenario` takes a scenario's
  name or its file's stem. `--results` writes `results.json` and `results.dta`; `compare`
  reads the `.dta` back, so the kit needs no JSON reader. Exit codes 0, 1, 2 as the other
  commands.
- **JSON.** `baker.sim/1` and `baker.compare/1` (`docs/sim-json.md`). Every run, objective,
  median and compared objective carries `file` and `line`; a failed command or measure is a
  problem in check's shape (code, file, line, column, path, message).
- **`check`** reads the project's scenarios and objectives as extra trees, so their
  commands are checked with the data (an agent writes them as it writes data). The test
  game's own flag moved from `--scenario` to `--extra`, since the kit now owns the name.
- **Size.** The runner is about 790 lines, not the note's 450: located errors, compare's
  median verdicts and the results data it reads back. After trimming (a JSON error and
  bool helper, one way to note a change in compare, a table of text options in the
  parser), `baker::host` is 2,106 lines.
- **Tests.** `tests/host/test_scenarios.cpp` ports the stacks' runner tests onto a counter
  game: steps and judging, start and `at` times, repeatability, located errors, a measure
  that gives no number, a path that does not exist, results that read back located, and
  medians with compare. `tests/host/test_commands.py` runs `sim` and `compare` through the
  test game, whose stack gains a scenario and two objectives.
- **The stacks** move onto it, as they moved onto the kit's other commands (D192):
  - their project files name `(scenarios "sim")` and `(objectives "metrics")`, and the
    stack built in code for a packaged game names the same directories beside its data;
  - `base::Game::step` is the kit's `step`; `stacks/base`'s own runner (`sim.cpp`,
    `sim.hpp`, `test_sim.cpp`, about 800 lines with its tests) is gone, with
    `stacks.sim/1.1`, `stacks.compare/1.1`, and the `--sim`, `--metrics` and `--out`
    flags. `compare` takes `--before` and `--after`;
  - they name no `(tool ...)`: the binary's path is the build directory's, which a project
    file in the source tree cannot know. A tool that builds the stack knows it;
  - every stack's `sim` and `check` tests pass on their own data, and `test_commands.py`
    checks the new schemas and that runs and broken objectives are located.

## D209. A scenario run the host advances from its own loop: `SimRun`

*Requirement note 0011, from the Godot integration (`dev/stepped-sim-note.md`).*

- **The need.** `sim` stepped a game through `CommandHooks::step`, in a loop inside one
  call. An engine that owns its main loop advances its physics only inside that loop, a
  frame at a time, with no call that runs one step and comes back. A game in it could not
  write `step` faithfully: stepping its systems from inside one call skipped the engine's
  physics, and the runs were wrong and not repeatable. Such a game kept its own runner and
  its own result format.
- **`baker::host::SimRun`** (`<baker/host/commands.hpp>`) is a `sim` the host advances:
  `wants()` says `Reset`, `Steps` or `Done`; the host resets its world with `seed()` over as
  many frames as it takes and calls `ready()`; then it calls `step()` once per fixed step of
  `step_seconds()`; at the end `status()` is the exit status and the output has gone where
  `run_command` sends it. `stop()` ends early.
- **One runner, two drivers.** The runner became `sim::Stepper` (`begin`, `advance`,
  `judge`, `stop`); `simulate` is a loop over it. `sim` through `run_command` is a `SimRun`
  driven with the hooks' `reset` and `step`, so both paths give the same runs, bytes and exit
  status; a test checks the bytes, with a reset that takes three frames.
- **Reset.** `SimRun` sets `$seed` and waits; it never calls `reset` or `step` itself.
  Waiting counts no steps.
- **Stopping.** The run in progress is kept with its steps, not finished and not judged;
  runs not started are left out; status 2. `baker.sim/1.1` adds `finished` to each run and
  `"stopped"` as a status; `results.dta` writes `(finished 0)` and `read_results` reads it.
- **Cost.** A step with nothing due is a scheduler tick, a count and a compare; a test holds
  it to no allocation. The kit is 2,299 lines.
- **Output.** `run_command` and `SimRun` share one `send` for `--output`, the host's sink or
  stdout. A `SimRun` call gathers what it prints while it runs, so calls spread over frames
  write one output.

## D210. A tool registers tweaks from their descriptions: `DescribedTweaks`

*Requirement note 0017, from the editor integration.*

- **The need.** Since D206, `check` holds data to the game's tweaks. A tool that checks data
  without the game (a language server, a CI checker, an agent's pre-flight check) has the
  reference but not the code. It could make a `Tweak<T>` for each of Baker's types by
  switching on the type name, but not for a type of the game's own: `(aim 1)` where a `vec2`
  is wanted passed in the editor and failed in the game's `check`.
- **Value types.** A converter may declare `values`, Baker's type of each value it reads:
  `static constexpr std::string_view values[] = {"float32", "float32"}`. `TweakBase` gains
  `value_types()`, from that, or the type itself for Baker's single-value types, else empty.
  `baker.tweaks/1.2` writes it as `values` (null when empty). A type the game does not
  describe keeps working as before.
- **`DescribedTweaks`** (`<baker/tweak.hpp>`) owns tweaks made from `TweakDescription`s
  (path, type, values, default as Baker text, range, step, desc, kind, group, dev_only,
  one_of) and registers them with a registry. `add` is one call for every type. A described
  tweak reads each value with `Values::read` into Baker's type, as a game's converter does,
  so its findings are the game's: a test runs the note's edits against a game's registry and
  a described copy and compares every message.
- **Errors.** A type that is not Baker's with no `values`, a value type that is not
  Baker's, or a default that does not read as its types is an error naming the tweak; the
  tweak is not added.
- **Not covered.** A list's count of values is the data's, so a list tweak has no
  `values` and cannot be described yet.
- **Cost.** Nothing on a tweak's read path: `value_types()` is a virtual used by the JSON
  and tools. A game that does not use `DescribedTweaks` gains one vtable entry per tweak
  type. The core is 14,492 lines.

## D211. A tool declares the game's types, objects and value types from the reference

*Requirement note 0018, from the editor integration (`dev/declared-types-note.md`).*

- **The need.** A tool declares the game's functions from the reference (D175), but not its
  types or named objects, so `{scheduler delay_task 2 {...}}` was not checked at all; and a
  parameter of a game type (`vec2`) could not be declared, or took any value.
- **Value types of a parameter.** A parameter's `values` come from `detail::value_types<T>()`
  (D210, moved to `array.hpp`), an optional's from its value's. `baker.reference/1.2` writes
  them on each parameter, `null` when the type does not say. `ParamDescription::values`
  lets `declare` take a type it does not know; `check` holds a literal argument to the types
  through `detail::reads_as`, reading an array as its contents as `Values::read` reads a
  compound value. A declared parameter of one of Baker's types gets that type as its value
  types, as the native has, so a declared function's reference entry stays the game's.
- **Types and objects.** `Context::declare_type(name, bases, methods)` builds a type record
  from `MethodDescription`s (each method's overloads built as `declare` builds a function's,
  through one `build_described`), inherits its bases, which must be known, and registers it;
  the Context owns and frees it. `Context::declare_object(name, type)` keeps a name and a
  type, which `check` reads after live objects. A call on either fails at run time.
- **The call path.** Putting `values` beside `match` grew `ParamInfo` from 32 to 48 bytes,
  and the promoted overload row of `bench_call` slowed by 8.9% (47.8 to 52.0 ns, nine runs
  a side, ranges apart), twice. So a parameter's type name and value types moved behind a
  pointer, `ParamInfo::text` (a `ParamText`, static for natives), read through `type()`
  and `values()`; `ParamInfo` is 32 bytes again. Against 3270a23, nine runs a side:
  `{+ 1.5 2}` 47.9 to 46.8 ns, `{add 1 2}` 32.0 to 32.4, `{bob grow 0}` 62.0 to 61.8, all
  within their ranges. `handle_all` moved 427 to 375 ns (ranges apart) and the no-Context
  `handle` 8.6 to 7.5; the message path reads no parameter table, and `count_instructions`
  has no message case to settle it, so it is recorded, not claimed. The parse, lookup,
  set and frame instruction counts are unchanged.
- **Tests.** A game with a type, a derived type, a named object and a `vec2` function, and a
  tool declaring the same from descriptions, check one tree to identical errors and demand;
  the refusals name the type, method, base or object.

## D212. Fixed-size lists describe their values; the console's epoch and port

*Requirement notes 0019 and 0020, from the editor integration.*

- **0019: fixed-size lists.** `Convert<std::array<T, N>>` declares `values`: N of T's value
  type when T is one of Baker's single-value types (`std::array<float, 3>` is three
  `float32`s), at compile time. A T of the game's own leaves `values` empty: its values
  nest in each element, `((0 1) (2 3))`, and a flat list would describe the wrong layout.
  The reference writes them (`baker.tweaks/1.2`, `baker.reference/1.2`, no new field), so a
  tool registers such a tweak with `DescribedTweaks` and declares such a parameter. A test
  checks the note's edits, `(color 0.9 0.5)` and `(color red 0.5 0.2)`, against a game's
  tweak and a described copy, errors and warnings alike. A difference remains: the
  converter takes exactly N values and a described tweak at least N, so a fourth value
  passes the tool and fails the game. `std::vector` still declares none.
- **0020: `{config.epoch}`.** A config tool answering `Config::epoch()`: a tool polls it
  and asks for values again only when it moved. Nothing is kept that was not kept before.
- **0020: `(console PORT)`.** `read_project` reads it into `Project::console_port` (0 when
  absent) with its position; a port outside 1 to 65535, or not a number, is an error at its
  line. A game may use it as its default; Baker does not open a console from it.
- **The stacks** name a port each, Cube 4555 to Wayfarer 4561, and the base uses it unless
  `--console-port` is given, so the seven run at once. `stacks/tools/console.py --stack DIR`
  reads the port from a stack's project file. A packaged game has no project file and keeps
  4555.

## D213. A function with a body and a described signature

*Requirement note 0012 of the Godot integration (`dev/godot-notes-2-note.md`).*

- **The need.** A host with a scripting language of its own binds that language's functions
  at runtime, with no C++ signature to deduce; taking `Args` reads as "values...", so
  `check` passed a call with any arguments.
- **`Context::declare(name, overloads, body)`** is `declare` with a body: the description is
  checked as `declare` checks it, `check` and the reference see it, and a call runs `body`
  (`Callback<Expected<Node>(Args&)>`, kept in the declared function's own callable, so
  nothing is added to a native's path).
- **At a call.** Arity is the overload's, as for any function. Without a raw parameter, each
  argument is evaluated once and held to its parameter, by its match or by the value types
  of a type only described; a mismatch is the native's message ("argument 1 of 'f' is
  symbol, not int") and the body does not run; the body gets the evaluated `Args`. With a raw
  parameter, the body gets the arguments as written. The evaluated arguments sit in eight
  stack slots and spill to the default allocator, as the call path's do, not in a `Vec`.

## D214. Scenario directories listed through the host

*Requirement note 0013 of the Godot integration.*

- **The need.** The kit read a single scenarios file through the host's reader, but listed a
  directory with the disk's calls, so in a game whose files are in an archive a directory
  read nothing, and the shipped build's `sim` ran nothing.
- **`CommandHooks::list`** lists a directory of the host's own files; the kit keeps the
  `.dta` names, sorts them, and reads each through `reader`. Without it, or when it says
  `dir` is not one of its directories, the disk's directory is read as before. An entry can
  already name several files.
- **Tests.** A book read through a lister serving files in any order reads them in name
  order; without the lister the same directory reads nothing; the test game lists its
  `game://` directories, and `sim --root` runs the stack's scenario directory through them.

## D215. Allowed values for string and integer tweaks

*Requirement note 0014 of the Godot integration.*

- **The need.** Engines offer a choice among names in two forms, a string from a list or an
  integer with named values. Only a symbol tweak carried a list, so a misspelled
  `(attack "hevy")` passed `check`.
- **Strings** take `TweakMeta::one_of` as symbols do, or `(one_of "light" "heavy")` after the
  value. **Integers** take `TweakMeta::choices` (`TweakChoice{value, name}`), or
  `(one_of (0 easy) (1 normal))`, a bare number being a choice without a name. The data's
  list wins over the code's.
- **`check_tweaks`** holds a symbol or a string to the texts and an integer to the choices,
  located, naming the choices with their names; the tweak still takes any value.
- **`baker.tweaks/1.3`.** `one_of` also lists a string tweak's strings; `choices` lists an
  integer tweak's `{"value", "name"}`s. `TweakBase::choices()` gives them in code, with
  names interned. `TweakDescription` takes `choices`, so a tool's described tweak checks
  alike (a test compares them).

## D216. The live loop's console on a free port

*Requirement note 0015 of the Godot integration.*

`LiveOptions::console_any_port` listens on a free port (`Console::listen(0)`), which
`console_port()` reports, for a tool that starts several instances. A `console_port` of 0
keeps meaning no console, and a shipping build opens none. A test opens two loops and gets
two ports.

## D217. The project's tool with arguments

*Requirement note 0016 of the Godot integration.*

`(tool "path" "argument"...)`: `Project::tool` is the binary, joined with the project
file's directory as before, and `Project::tool_args` the arguments as written, interned, in
order. A tool runs them from the project file's directory, so a relative path among them
names what it names there; Baker cannot tell which arguments are paths, so it joins none.
An argument that is not a string is an error at its line.

## D218. Baker's metadata and color rules, callable on any value

*Requirement note 0022, from the editor integration.*

- **The need.** A tool presenting data decides for every value whether its trailing arrays
  are metadata, and whether it is a color. Baker decided both only for registered tweaks, so
  a tool repeated the rules from the documentation and could differ.
- **`split_metadata(values)`** (`<baker/tweak.hpp>`) gives the value and the trailing
  metadata arrays as a tweak reads them (range, step, desc, note, kind, group, one_of, from
  the end); `(ball (kind ball) (pos 1 2))` is all value. It returns views and allocates
  nothing.
- **`presented_kind(values, kind, range)`**: the data's `(kind ...)`, else `kind`; else
  "color" for 3 or 4 numbers ranged 0..1 by the data's `(range ...)` else `range`.
  `TweakBase::kind()` now calls the same rule (`kind_of`), so they cannot disagree; a test
  compares a tweak's kind with the function's on the same data.

## D219. Errors a tool tells apart without reading their words

*Requirement note 0023, from the editor integration.*

- **The need.** A tool matched words: "already" in `declare_type`'s refusal, quoted names in
  `check_tweaks`'s findings.
- **Codes.** `declare_type` and `declare_object` refuse a name already taken with
  `ErrorCode::Refused`; everything else they refuse stays `ErrorCode::Type`.
  `Context::has_type(name)` answers before asking.
- **Paths.** Every `check_tweaks` finding carries its subject as its path: the tweak's, or
  for a stray key the key's own, group then key. The messages are unchanged.

## D220. A tolerant read of text, for tools

*Requirement note 0021, from the editor integration.*

- **The need.** An editor needs the structure of text that rarely parses: `(kestrel (hea`.
  Each tool wrote its own lexer, a second copy of Baker's syntax that no test held to it.
- **`read_structure(text, file)`** (`<baker/parse.hpp>`) runs the parser's own `Lexer` in a
  tolerant mode (`tolerate`): each problem goes to a list and the lexing goes on; an
  unterminated `/*` comment, string or quoted symbol runs to the end; an out-of-range
  number and a lone `$` are tokens still. Comments are reported by span. On top, a
  bracket walk records each bracket's parent, its tag (its first token when that is a
  symbol), and whether it closed; an unclosed one runs to the end, a stray close is left
  out, and a close of the wrong kind closes the innermost. A symbol this text defines as a
  macro at the top level, `[NAME ...]`, is a `Macro` token where it is used. Nothing is
  expanded and no include followed. It returns `List`s of tokens, brackets, comments and
  errors, located as the parser's.
- **The parser's path.** The lexer gains two pointers, tested only on a comment and on the
  error paths. The parse instruction count went from 1,849,845 to 1,845,499 per document
  (-0.23%, `count_instructions.py` against 47ee1fa); lookup is unchanged.
- **Cost of a read.** 2,097,260 bytes, 549,454 tokens: 25.2 ms (best of seven, Release, this
  machine); the editor's own lexer took about 30 ms for 2 MB.
- **Tests.** The tokens, brackets and comments of text that parses; text being typed; an
  unterminated string and comment; stray and mismatched closes; out-of-range numbers; a
  macro and its uses; every corpus file that parses reads with no errors and every bracket
  closed.

## D221. A check after an edit reuses the layers whose text did not change: `reload()`

*Requirement note 0024, from the editor integration; no new API, the owner's choice.*

- **The need.** An editor checks the stack on every pause; on a 2 MB `default.dta` a check
  read the whole stack each time, though the person typed in a ten-line `local.dta`.
- **Already there.** A Config records, for each layer, the content hash of every file it
  read through the reader (`Dep`). `reload()` reads each layer's files through the reader,
  compares the hashes, and reads again only from the first layer whose text changed,
  upward, since macros flow up. So a tool that keeps one Config and calls `reload()` after
  each edit gets reuse keyed by text, with no file times; the Config is the cache, and the
  tool bounds it by keeping it or not.
- **Numbers.** A 2 MB `default.dta` with a one-line `local.dta`, read through an in-memory
  reader: a fresh load 57.2 ms, a `reload()` after an edit to `local.dta` 2.0 ms (best of
  five, Release); `default`'s tree is the same object after it.
- **A cache across fresh Configs** was weighed and not built: it would have to fingerprint
  the macros and defines each layer reads from the layers below, for the case of a tool that
  cannot keep a Config, and none needs that yet.
- **Tests.** After an edit to the top layer, the kept Config's merged tree and sources are a
  fresh load's and the bottom layer was not read again; text that does not parse gives the
  fresh load's error, and the next edit reads.

## D222. A digest of a Config's data

*Requirement note 0017 of the Godot integration; 64 bits, not cryptographic, the owner's
choice.*

- **The need.** Lockstep peers, replays, dedicated servers and saves must agree on the data.
  A host hashing its own files differs from a host reading the same data another way, misses
  live edits, and cannot tell two stacks that merge to the same values.
- **`baker::digest(tree, seed)`** (`<baker/array.hpp>`) hashes a tree by value: each node
  folds a type word, then its words (an integer's bits; a float's IEEE bits with -0.0 as 0.0
  and every NaN as one; a text's length and its bytes eight to a word, little-endian,
  zero-padded; an array's count and its elements), each into the state as
  `state = splitmix64(state ^ word)`. Nothing depends on addresses, interning order or
  byte order, so it is the same on every platform; a test pins one tree's value.
- **`Config::digest()`** digests the merged tree; when scratch moved since the last merge,
  it merges afresh, so a live edit counts. **`Config::stack_digest()`** chains each enabled
  layer's name and tree, in order, then scratch's as "scratch". **`{config.digest}`** gives
  the first as 16 hex digits.
- **Cost.** Linear in the tree; what it allocates (a fresh merge, a name array) it frees.

## D223. A scenario that ends on the game's own state, in the game's own steps

*Requirement note 0018 of the Godot integration; `(steps N)` with the step's name as
presentation, the owner's choice.*

- **The need.** A turn-based or event-stepped game has no fixed length for a scenario and no
  seconds: a match ends when a side loses. Its scenarios ran past their end, at a step rate
  of one to make a second a turn, and could not say how long the outcome took.
- **Forms.** `(steps N)` gives a length as a count, in place of `(seconds N)`; giving both is
  an error. `(at step N {...})` runs before step N + 1, beside `(at SECONDS {...})`; a run
  works out each `(at ...)`'s step once, by the same half-step rule as before, and orders
  them by it. `(until {command})` is evaluated after each step, with `$steps` set; nonzero
  ends the run (`Run::until`), a failure ends it as an error; the length is the ceiling.
  `$steps` is set before the objectives are measured.
- **The step's name.** The project's `(step_name turn)` (`Project::step_name`) labels the
  results' `step_name` and `sim`'s text; it changes no count.
- **`baker.sim/1.2`** adds `ended` (`"until"` or `"length"`) to each run and `step_name` at
  the top; `results.dta` keeps `(until 1)`.
- **Cost.** A step with no `(until ...)` is as before (the quiet-step allocation test still
  holds); with one, one command a step.
- **Size.** The core is 15,080 lines; the host kit 2,360.

## D224. A read of a record or table sees the live edits beneath it

*Requirement note 0019 of the Godot integration; `apply_edits()` and reads above an edit,
the owner's choice.*

- **The need.** After `set("units.tank.price", 45)`, a read of the field gave 45, but a read
  of `units.tank` or `units`, and `root()`, gave the old record until the next full merge.
  A game that builds a unit from its record, or lists a table in a menu, ran on two versions
  of its data at once.
- **`Config::apply_edits()`** merges the pending edits into `root()`; nothing to do when
  there are none. `Live` calls it before `changed` after a live edit, so the game's reads of
  its structured data, whole or not, see the edit on the next frame.
- **Reads above an edit before that.** `get<T>(path)`, while an edit waits beneath `path`,
  reads from a fresh merge (`edits_beneath`, `with_edits`), so a record or table read gives
  every edited field and nothing else changed. A `T` that keeps views into the tree must be
  read after `apply_edits()` instead, which the header says. Const reads never change the
  Config, so reads from other threads stay as safe as before.
- **The fast path.** `set()` of a path already in scratch is as before: it retunes its
  tweaks with no merge and no allocation. A `get` with no edit pending is unchanged; with
  one pending, a read of the edited path itself is as before, and only a read above it pays
  the merge.
- **Cost.** `apply_edits()` on a 2 MB tree: 1.99 ms (best of seven, Release); on a small
  tree, 0.4 µs. A person dragging a slider in a 2 MB game pays it once a frame while they
  drag.
- **Tests.** A record above an edit holds it and its other fields; a record with no edit
  beneath is read from `root()`; `root()` is the last merge until `apply_edits()`; a clear
  reverts it everywhere; `Live` applies before `changed`.

## D225. A test of development alone says so, and a gate finds one that does not

*Step 1 of `dev/tools-library-plan.md`.*

- **The need.** A test of what shipping refuses (a live edit, a reload, toggling a layer,
  write-back, promotion) passed in development and failed only in the shipping leg, after a
  full matrix run. D221's test was one.
- **`BAKER_DEV_TEST_CASE(name)`** (`tests/support/dev_only.hpp`): a `TEST_CASE` with
  `doctest::skip(baker::kShipping)`. It compiles in every build, and shipping reports it
  skipped. The eleven tests that began `if constexpr (kShipping) return;` use it (the plan
  counted ten; `test_stats` was the eleventh).
- **`tools/check_tests.py`**, run by `ctest` as `baker_tests_handle_shipping`. It fails a
  plain `TEST_CASE` that calls `set`, `set_layer_enabled`, `toggle_layer`, `reload`,
  `clear_scratch`, `write_back`, `write_back_to` or `promote` without handling shipping:
  inside an `if constexpr` or `#if` on shipping, of either sense, or after an early return
  on it.
  - It is lexical. A `set(` whose first argument is not a literal or a path is taken for an
    `Array`'s, and a helper's calls are not followed, so it misses some; a fixed test file
    of the bad and good forms is caught as expected.
  - On the tree it found one test that guarded a lambda's use and not its definition,
    which now sits inside the guard, and one false positive (a `reload()` expected to
    return false in both builds), marked `check_tests: ok`.
- **`tools/local_matrix.sh --quick`** builds and tests shipping, and runs clang-tidy, alone.
  Those two failed after the rest passed in most of this period's extra runs. It does not
  replace the whole matrix before a commit.

## D226. A number is written as the same text on every platform

*Requirement note 0020 of the Godot integration.*

- **The need.** Where the standard library lacks a double `std::to_chars` (Apple's, for
  older deployment targets), `format_double_fallback` writes every number: write-back,
  promotion, patches, JSON, the reference. It printed the shortest `%g` that reads back,
  and `%g` takes an exponent when the precision is below the digits before the point, so
  120.0 was written `(height 1.2e+02)` on a Mac and `(height 120.0)` elsewhere. The value
  read back the same; the data's text changed form with whose machine wrote it last.
- **The fallback now writes `std::to_chars`'s plain form**, byte for byte:
  - the fewest significant digits that read back, and of those the nearest. At each count
    `%.*e` gives the nearest digits, and when they do not read back, their neighbours one
    unit away in the last digit are tried. Where the doubles around a value are unevenly
    spaced, at a power of two, a neighbour can read back where the nearest does not
    (7.1202363472230444e-307 is one);
  - fixed or scientific, whichever is shorter, fixed on a tie, with an exponent of at least
    two digits (`1e-05`);
  - a whole number in fixed form written with its exact digits (`%.0f`), as `to_chars`
    writes it: 2^60 is `1152921504606846976`, not the shortest digits and zeros.
  - The digits are read from `%e`'s output whatever the locale's decimal point, and `%.0f`
    prints none, so the text stays locale-independent.
- **Tests.**
  - Wherever `std::to_chars` has doubles, the fallback must give the same text for each
    whole number to ±20,000 (also over 100, over 8, and times 1,000 and 10^15), each power of
    two and its neighbours, each power of ten times 1 to 9 and its neighbours, and 100,000
    random doubles. That is every CI platform: GCC, Clang, libc++ and MSVC.
  - Fixed strings run on Apple too: `120`, `1e-05`, `1e+16`, `1152921504606846976`.
  - Before the change, the comparison fails at 120. A prototype matched libstdc++'s
    `to_chars` on 3.8 million values.
- **Cost.** Up to 17 `snprintf` and parse rounds a number, as before, plus one `%.0f` for
  a large whole number. It is used only where `to_chars` is missing, and only for writing,
  never on a read path.

## D227. Tweak findings in one order

*Step 2 of `dev/tools-library-plan.md`.*

- **The need.** `check_tweaks`, and so a `CheckReport`'s `tweak_errors` and
  `tweak_warnings`, listed findings in the order the tweaks were registered, which two
  builds of one game need not share. An editor showing them, and a test comparing more than
  one, saw them move; tests sorted them first.
- **What the plan had wrong.** It said `check --json` would diff cleanly after this. It
  already did: its writer sorts every list of problems by file, line, column, then message
  (`docs/check-json.md`). The gap was only in the C++ lists.
- **The change.** Both lists are sorted in that same order, so a host reading them and a
  tool reading the JSON see one order. A finding with no place (a tweak whose path the data
  lacks) comes first. It is a cold call over a handful of entries.
- **Tests.** Five tweaks registered in one order and in its reverse give the same errors and
  warnings, in that order. The two tests that sorted findings no longer do.

## D228. `and_then` on `Expected`

*Step 3 of `dev/tools-library-plan.md`.*

- **The need.** Two `push_layer` calls in a row, or a read and then a push, took an early
  return or a lambda for each step, because Baker's own `Expected` (C++20, where the
  standard library has no `std::expected`) had no `and_then`. A C++23 build had it, so code
  that used it built in one and not the other.
- **The change.** `and_then(f)` on `Expected<T>` (`&`, `const&`, `&&`) and `Expected<void>`
  (`const&`, `&&`), as `std::expected` gives it: `f` runs on the value, or with none for
  `void`, and returns an `Expected` with the same error type; an error passes through and
  `f` does not run. A different error type is a compile error, as in the standard. Header
  only. `transform` and `or_else` wait for a caller.
- **Tests.** One test runs in both builds (C++20's own, C++23's `std::expected`): a chain of
  `void` steps that stops at the first error, an `int` chain that halves until odd, a
  `const&` call to another value type, and a value to `void`.

## D229. Clearing a live edit has one name: `clear_scratch`

*Step 4 of `dev/tools-library-plan.md`; the name is the owner's choice.*

- **The need.** C++ has `Config::clear_scratch(path)`; the console had `{config.clear
  PATH}`. Every other console command takes its C++ name, so a person moving between them
  reached for the one that did not exist.
- **The change.** The console's command is `{config.clear_scratch PATH}`; `config.clear` is
  gone, with no alias (breaking changes are allowed). "Scratch" is the live-edit layer's
  name in `explain` and `layer_effect` already. Its tests, the cookbook and the header's
  list of commands follow. A tool that sent `config.clear` (an editor, an agent's server)
  sends the new name from the release that carries this.

## D230. Instruction counts for script calls and messages

*Step 5 of `dev/tools-library-plan.md`.*

- **The need.** `tools/count` counted parse, lookup, set and a quiet frame, nothing of the
  script path. D211's promoted-overload slowdown (8.9% by wall clock) was settled only by
  repeating the benchmark, and its faster message rows were recorded as unexplained.
- **New cases.** `call` (`{add 1 2}`, a native of two ints), `overload` (`{+ 1.5 2}`, the
  built-in set, promoted), `declared` (`{add 1 2}` declared from a description with a body,
  D213), `message` (a typed message from C++ to an object in a Context, its handler two
  types up the chain), `message_loose` (the same in no Context) and `handle_all` (one call
  to 64 objects).
- **Counts stay put as cases are added.** Each case's loop is a function of its own, never
  inlined: with the loops in `main()`, adding two cases moved `message` from 154 to 167
  instructions on the same commit, as the compiler inlined differently. A comparison was
  still fair (both sides build the same driver), but a count should not depend on its
  neighbours.
- **The tool.** `--head REV` counts a commit in place of the working tree, so two old
  commits compare; a case one side's tree cannot build (`declared` before D213) shows as —.
- **D211, settled.** Against its parent 3270a23:

  | case | 3270a23 | d30389d (D211) | change |
  |---|---:|---:|---:|
  | call | 307 | 307 | 0 |
  | overload | 784 | 788 | +0.51% |
  | message | 135 | 135 | 0 |
  | message_loose | 114 | 114 | 0 |
  | handle_all | 4,772 | 4,772 | 0 |

  The overload's final cost is four instructions (the `ParamText` indirection of D211 put
  the rest back). The message rows run the same instructions on both commits, so D211's
  faster `handle_all` and no-Context `handle` were code layout, not a change to their path.
  From D211 to 28fe7c7 none of these cases moves. Instructions per operation, cachegrind,
  Release, GCC 13.

## D231. `baker::tools`: what only tools call is a library of its own

*Step 6 of `dev/tools-library-plan.md`; the owner's choice of a separate library (§12 Q2),
its design note §6, held to acton-review there.*

- **The need.** Much of the core's recent growth was code a game never runs: the
  reference, the layer tools, the console's commands, the vocabulary a tool declares from a
  reference, the tolerant read of text. D100 had accepted tooling in the core, and costed
  this library as its option C.
- **The rule.** `baker::tools` holds what only a tool, or the host kit on a tool's behalf,
  calls. A game links it only with the kit; a tool links it directly.
- **What moved,** into `src/tools/`, `<baker/tools/...>` and `namespace baker::tools`:
  - `reference`, `write_reference`, `write_reference_json`, `write_json(const
    CheckReport&)` and `script_functions` (`reference.hpp`), from `reference.cpp`, whose
    `check` stays in the script library as `check.cpp`;
  - `explain`, `layer_effect`, `diff` and `ExplainEntry`, `Standing`, `DiffEntry`
    (`layers.hpp`), Config methods before, free functions now (`LayerEffectEntry` stays in
    the core, which `check_layer`'s report uses);
  - `bind_config_tools` (`console.hpp`);
  - `DescribedTweaks`, `TweakDescription`, `MethodDescription`, `declare_type`,
    `declare_object`, `has_type` (`described.hpp`), Context methods before;
  - `read_structure` and its `Text*` types (`structure.hpp`);
  - `to_json(report)` and `reference(ctx)` as strings (`std_tools.hpp`).
- **What stayed,** and why: the tweaks' JSON, which a data-only program writes and cannot
  link the tools for (the docs promise it); `split_metadata` and `presented_kind`, which
  share their rule with `TweakBase::kind()`; `value_type_known` and `reads_as`, which a
  declared function's call uses; `check` and its text report, which a game runs on what it
  loads.
- **The internals.** `detail::ToolsAccess` (`src/tools/access.hpp`) is the one friend of
  `Config`, `Context` and `TweakBase`, as `SessionAccess` is `LoadSession`'s: inline
  functions returning what the methods reached through the same pointer. `build_described`
  is declared in `script/internal.hpp` for `Context::declare` and `declare_type` both.
- **The lexer** moved to `src/data/lexer.hpp` for `parse.cpp` and `read_structure`. With
  external linkage the parse ran 1.52% more instructions (1,845,498 to 1,873,501); inside an
  anonymous namespace in the private header it keeps the internal linkage it had, and the
  count is equal again (plan B of the review). The comment spans it records are its own
  `LexComment`, so the core names no tools type.
- **Counts.** Core 15,146 → 13,783 (data 10,011 → 9,590, script 5,135 → 4,193);
  `baker::tools` 1,477; the kit 2,361 → 2,365 (includes).
- **Instructions** (`count_instructions.py --base HEAD`): parse, lookup, set, call,
  overload, declared, message, message_loose, handle_all and frame equal. `lookup_text` ran
  8 fewer (374 → 366, −2.1%); its loop is in the driver's `main()`, not isolated as the
  script cases are, and nothing on its path changed: the driver's code generation.
- **Size.** D100's minimal shipping game (load, read, a tweak, a function, an object,
  `eval`; GCC 13, static libraries), the program's text:

  | flags | before | after | change |
  |---|---:|---:|---:|
  | `-O2` (D100's) | 801,568 | 776,828 | −24.2 KB |
  | `-O2`, function sections, `--gc-sections` | 522,365 | 521,733 | −0.6 KB |
  | `-O3` (CMake's Release) | 907,486 | 889,306 | −17.8 KB |
  | `-O3`, function sections, `--gc-sections` | 578,850 | 586,042 | +7.0 KB |

  As D100 expected: smaller with default flags, about the same with sections. At `-O3`
  with sections it grew: `context.cpp`'s and `parse.cpp`'s error paths (`type_error`
  +1,587 bytes, `arity_message` +1,020, `add_overload` +1,011, `too_deep` +896) inline
  more of the file-local helpers that now have fewer callers. Recorded, not chased: error
  paths only, and the instruction counts are equal.
- **No `BAKER_BUILD_TOOLS` option:** the name already switches the command-line utilities.
  The library builds with `baker::script`, as the kit does.
- **Tests.** `baker_tools_tests` holds the tests of what moved (the reference JSON, the
  console's commands, `explain`, the layer tools, the described vocabulary, the text read,
  the readiness loop). The data tests link no tools and still pass in the data-only build;
  the script and allocation tests link `baker::tools`, since they read the reference. The
  header gates cover `include/baker/tools/`. `docs/script-reference.md` is regenerated
  (its header names `baker::tools::reference()`).
- **Also fixed:** the release manifest did not ship `tools/check_tests.py` (D225), which
  `ctest` runs, so the published repository's tests would have failed; it does now.
- **For hosts and tools,** every caller changes: `tools::explain(cfg, path)`,
  `tools::declare_type(ctx, ...)`, `tools::write_reference_json(...)`,
  `#include <baker/tools/...>`, and link `baker::tools` (the kit brings it).

## D232. The kit's flags begin `--baker-`

*Step 7 of `dev/tools-library-plan.md`; the prefix is the owner's choice, and command names
keep theirs (§12 Q3).*

- **The need.** The kit read `--project`, `--seed`, `--seeds`, `--step-hz`, `--scenario`,
  `--results`, `--before`, `--after`, `--json`, `--layer`, `--from`, `--to`, `--patch`,
  `--write` and `--output` wherever they appeared on a game's command line, so a game could
  not use those names for its own flags: the test game and the stacks renamed theirs when
  `sim` arrived, and the stacks' own `--step-hz` (the game's fixed rate) shared a name with
  the kit's.
- **The change.** Each is now `--baker-NAME`. `parse_command_line` hands every argument
  that does not begin `--baker-` to the host in `rest` (or, `{...}`, to `commands`), and
  refuses a `--baker-` flag it does not know: `unknown flag --baker-sede`, so a misspelling
  is an error rather than a flag the game silently ignores. Command names (`check`, `sim`,
  ...) are unchanged; a command the kit does not know already falls through to the game.
- **Everything that wrote a flag follows:** the kit's help text and header, the test game
  and its Python test, `SimRun`'s test, the host example, the stacks' CTest commands,
  `write_reference.cmake`, `test_commands.py`, their READMEs and `agent.md`, the
  stacks-agent skill, and `docs/tools.md` and `docs/sim-json.md`. The stacks' own flags
  (`--data`, `--step-hz`, `--frames`, ...) keep their names.
- **Tests.** `test_command_line.cpp`: the kit's flags read and the game's (`--seed`,
  `--step-hz`, `--json` unprefixed) left in `rest`, in order; an unknown `--baker-` flag, a
  missing value and a bad seed range are errors naming the flag. The stacks' 30 tests and
  the kit's command tests pass with the new names.
- **For tools.** An editor, a CI job or an agent's server that runs a game's commands passes
  `--baker-json`, `--baker-seeds` and the rest from the release that carries this.

## D233. How many values a described value takes: exact, at least, or any

*Step 8 of `dev/tools-library-plan.md` (its items 5 and 6).*

- **The need.** A converter's `values` named one type per value, and a tool read that as
  "at least these": `std::array<float, 3>` takes exactly three, so `(color 0.9 0.5 0.2
  0.1)` passed a tool's check and failed in the game (D212). And `std::vector<T>` had no
  `values`, so a list tweak or parameter could not be described or checked at all (D210).
- **`baker::ValueCount { Exact, AtLeast, Any }`**, beside `Convert<T>::values`: a converter
  says `static constexpr ValueCount count = ...;`, and one that gives `values` and no count
  takes exactly them. `Any` is any number of the one value type (or of groups of the
  types), zero included.
  - `Convert<std::vector<T>>` declares its element's value type, for an element of one
    value of Baker's, with `Any`: `{"symbol"}` for `std::vector<Symbol>`. An element of
    several values still gives none: they nest in each element and cannot be listed flat.
  - `std::array<T, N>` keeps its N types and is now held to exactly N.
- **Where the count goes.** `detail::reads_as(types, count, values)` takes it, and so does
  every caller: `check`'s literal-argument check, a declared function's call, and
  `DescribedTweaks`. `ParamText` (what the reference and check read, never the call) gains
  `count`, so `ParamInfo`, the table a call reads, stays at 32 bytes. `TweakBase` gains
  `value_count()` (one virtual beside `types()`; no tweak read calls it).
  `ParamDescription` and `TweakDescription` take `.count`.
- **The JSON.** Each parameter (`baker.reference/1.3`) and each tweak (`baker.tweaks/1.4`)
  has `"count"`: `"exact"`, `"at_least"` or `"any"`, `null` with no `values`. New fields,
  so new minor versions.
- **Behaviour that changes.** A game's own converter that declares `values` and reads more
  than them must now say `AtLeast` (or `Any`), or a tool calls the extra values wrong; the
  game itself is unchanged, since only tools read the count. `check` now holds a literal
  list passed to a native `std::vector` parameter to its element's type. The stacks' 30
  tests pass unchanged.
- **Tests.** D212's fixed-size list now includes the four-value case it had to leave out,
  and tool and game agree on it; a `std::vector<int>` tweak is described, written and
  checked as the game's, a non-integer inside the list included, with the same JSON; a
  declared parameter with `Any` takes `(1 2 3)` and `()` and refuses `(1 x)` in `check` and
  at a call, and an exact `vec2` refuses three values.
- **Instructions.** Every case of `count_instructions.py` equal against 36b2bb8.

## D234. The tool's path may name the build directory: `$build`

*Step 9 of `dev/tools-library-plan.md`; the design is the owner's choice (§12 Q4).*

- **The need.** A project file's `(tool ...)` names the binary that answers `check`, `sim`
  and the rest, but the binary is inside a build directory the project file does not know:
  each developer, CI job and editor builds somewhere else. The stacks left `(tool ...)` out
  (D208), so every tool had to be told each stack's binary.
- **The change.** A tool path may begin `$build`: `(tool "$build/bin/my_game")`. The project
  keeps it as written (`Project::tool`), and `Project::tool_path(build_dir)` resolves it:
  the caller's directory if it passes one (a tool's flag or setting), else the project's
  `(build "dir")`, joined with its directory, else `build` beside the project file. A path
  without `$build` is joined as before and returned as it is. `(build ...)` is a new entry
  (`Project::build`, `build_at`); `(build)` without a path is an error naming the form.
- **The stacks** fill in `(build "../../build-stacks")` (the README's build) and `(tool
  "$build/bin/stacks_<name>")`. Their command test checks that the binary it runs ends in
  the project's `$build` path, whatever the build directory is called. (The plan had the
  test find the binary through the project file; the Python test cannot call
  `tool_path`, so it checks the agreement instead.)
- **Not done:** `$build` in `(reference ...)` and in the tool's arguments. The stacks write
  the reference under the project's own directory, so nothing needs it yet.
- **Tests.** `(build ...)` resolved, a tool's own directory winning, the default beside the
  project file, a path without `$build` unchanged whatever the directory, and the error.
- **Also:** `tools/local_matrix.sh` (and `--quick`) runs `clang-format --dry-run --Werror`
  over every source file first, as CI's format job does: step 7's commit failed CI on
  formatting alone, which no build of the matrix sees.

## D235. A shape field may name a key of a table: `(key_of TABLE)`

*The design is `dev/key-references-note.md`, agreed with the owner.*

- **The need.** Game data refers from one record to another by key: a unit's weapon, a
  card the card adds, a move a move cancels into. A mistyped key passed `check` and failed
  only when the game looked it up. A `(one_of ...)` list does not follow the table, so a
  layer adding a weapon had to edit every list of weapons too.
- **The field.** `(weapon (key_of weapons))` holds a symbol that must be a key of the table
  `weapons`; `(list (key_of weapons))` holds several. `Type::Key` is a new field type, and
  `Field::table` keeps the path as written. `(key_of)` with no path or with a segment that
  is not a symbol is a declaration error. A softer pack declaring the field again with
  another table loosens it (D145).
- **The table.** A dotted path, resolved by its first segment outward from the record that
  refers to it, the root last: the innermost record (or the root) that holds the first
  segment is where the rest of the path is followed. So each fighter's move names that
  fighter's own moves, and another fighter's key is an error. A table that nothing encloses
  is an error naming the field: `'w' names a key of gear, and no table gear encloses it`.
- **Checked on the merged tree,** so a key a layer adds may be named, and one a layer
  removes (`#remove`) is an error at each record that still names it. The message names the
  table and, within two edits, the key most likely meant: `'lazer' is not a key of weapons
  (laser?)`. A non-symbol is a type error: `'backup' is int, not a key of weapons`.
- **Packs.** `check()` takes the `LoadSession`, and the shape validator passes it. A harder
  pack's field naming a softer pack's key is a warning (`ErrorCode::Refused`), naming both
  packs and levels, as a call across the one-way rule is (D80).
- **The JSON: `baker.shapes/1.2`.** A key field's `type` is `"key"`, a list of keys has
  `element` `"key"`, and every field has a new `"table"`: the path, dotted, or `""`. The
  note had the type as an object, `{"key_of": "weapons"}`. A string `type` keeps every 1.1
  reader working, so the table is a field of its own beside `shape`.
- **Cost.**
  - Each table a check names is indexed the first time (a hash map of its keys), so N
    lookups into a table of M keys cost M + N, not M × N.
  - The ancestors a lookup walks are kept only when some shape has a key field. `walk` is a
    template on that, a field's own array is never pushed (its children are its values), and
    a nested shape's instance is entered through one out-of-line function, so a set without
    keys pays nothing per array. The type test for a key sits in the failure branch of the
    existing type switch, and the lookup is out of line.
  - **How it got there.** On `bench_layers_shape`, which declares no keys, the first version
    (ancestors kept for every array and field, a key test on every value) ran 4.2% more
    instructions than main. A runtime flag brought that to +1.8%. Templating `instance` and
    `value` as well made GCC stop inlining `Array::tag()` (+5.9%), so only `walk` is a
    template. With instructions then 0.18% under main, the wall clock was still 8 to 11% up
    on `push_layer (tree), no policy`: guarding the ancestor pushes in `value()`, on a path
    this benchmark never takes, changed how GCC laid out the inlined field loop (21 pinned
    runs: 192.2 us, at least 187.0, against main's 175.0). Entering a nested shape out of
    line removed it. Cachegrind's branch simulation still counts 15%
    more mispredicts than main, and the timings below do not show them; its predictor is
    not this machine's.
  - **Instructions:** the whole benchmark binary under cachegrind runs 18,353,710,733
    against main's 18,466,445,141 (−0.61%).
  - **Wall clock:** `bench_layers_shape` 21 times a side against main (7244485),
    alternating, pinned to one CPU, medians with (min–max). The machine is bimodal, which
    is why 7 runs (`bench_compare.py`) had read 3 to 9% slower before the last change:

| row | main (7244485) | key-references | change |
|---|---:|---:|---:|
| read_string | 62.9 us (61.7–71.0) | 61.2 us (60.3–70.8) | −2.7% |
| check_layer (tree) | 402.3 us (396.0–456.4) | 401.3 us (395.7–445.3) | −0.2% |
| check_layer_text | 474.5 us (464.6–530.1) | 473.8 us (465.2–521.0) | −0.1% |
| push_layer (tree), no policy | 176.8 us (171.1–200.9) | 174.5 us (171.8–201.1) | −1.3% |
| push_layer (tree), policy | 592.5 us (583.0–645.8) | 591.1 us (582.2–612.8) | −0.2% |
| push_layer_text, no policy | 240.5 us (237.1–263.9) | 242.7 us (237.7–263.5) | +0.9% |
| push_layer_text, policy | 669.8 us (661.8–679.6) | 673.5 us (665.6–690.3) | +0.6% |
| push_layer (tree), policy, report held | 176.6 us (173.1–181.9) | 177.9 us (173.8–200.3) | +0.7% |
| push_layer_text, policy, report held | 243.2 us (239.8–266.9) | 244.2 us (239.6–268.3) | +0.4% |
| checker() | 0.2 us (0.2–0.3) | 0.2 us (0.2–0.3) | 0.0% |
| LayerChecker::check_text | 470.2 us (462.4–524.2) | 467.4 us (463.3–516.1) | −0.6% |
| push_layer_text, policy, checker's report | 244.2 us (241.3–248.8) | 245.4 us (242.3–269.2) | +0.5% |

  Every range overlaps main's. `bench_layers`, without the shape validator, does not run
  this code.

- **Tests.** A typo with its suggestion, a value outside the table, a non-symbol, a list of
  keys, an `(optional)` key; a dotted path from the root, a path whose first segment
  resolves to a nearer record without the rest, a table nothing encloses, and malformed
  declarations; a fighter's move naming its own fighter's move, and another fighter's key
  refused; through a Config, a key a layer adds accepted and one a layer removes an error at
  its referrer; a harder pack naming a softer pack's key warned; and the JSON for a key and a
  list of keys.

## D236. A layer as text for a peer: `layer_text` and `set_layer_text`

*The design is `dev/layer-text-note.md`, agreed with the owner; `set_layer_text` is the
owner's choice, made while building it.*

- **The need.** A server holds a match's settings as a layer, and a lobby's host may edit
  them live before the match starts; every client must hold the same layer.
- **`Config::layer_text(name, sink)`** writes the layer's own tree with `write_dta`: as
  read (includes spliced in, macros expanded, `#remove` kept), without comments or layout.
  `"scratch"` writes the live edits as a layer, from the tree the stack digest already
  builds of them (`scratch_root`); empty scratch writes nothing. Commands are written as
  they are, and the receiver's policy decides. `NotFound` for an unknown layer.
  `<baker/std_interop.hpp>` gains `layer_text(cfg, name)`, returning a `std::string`, and
  includes `<baker/config.hpp>` for it.
- **Deviation: receiving again.** The note said a receiver's reload of the same text is a
  no-op "as D221 makes it". D221 is about `reload()`, which never reads a text layer again,
  and `push_layer_text` refuses a name that is taken, so a client could only
  `remove_layer` and push: the layers above read twice and two changes for every resend.
  Asked, the owner chose a new call:
  - `Config::set_layer_text(name, text, policy)` replaces a text layer's text in place.
    The layer keeps its place and options, and the layers above are read again with its
    macros, as `remove_layer` reads them.
  - Text identical to what the layer holds returns at once: no read, no merge, no reload
    record, the same root.
  - With a policy, the new text is checked against the layers below it without the version
    it replaces (`check_candidate` takes a count of layers, merging those anew when it is
    not the whole stack), and refused, changing nothing, if the policy refuses. It takes
    no held report: a `check_layer_text` report was made against the whole stack.
  - `NotFound` for an unknown layer; `Refused` for a file layer (`reload()` reads one) and
    for scratch.
  - `push_layer_text` still refuses a taken name, so a name clash that is a mistake fails.
- **Located in the text received.** A refusal on the client names the line of the text it
  received, which keeps none of the server file's layout: one line for a short layer.
- **Cost.** Nothing until called: `layer_text` is one walk of the tree, allocating only the
  text (and scratch's tree, built from the edits as a merge is). The candidate check's new
  count leaves the common path as it was: `bench_layers` under cachegrind runs
  9,169,444,926 instructions against main's (7244485) 9,170,571,961 (−0.01%).
- **Tests.** A file layer with a macro, a removal, `1e-300` and `0.1` sent and pushed by a
  peer: the same tree, digest and values, and the same bytes written twice; scratch after
  three `set`s and a `clear_scratch` carries exactly the other two, a tuned `0.7f`
  exactly; a layer with a command refused by a `data_only` receiver at the received line;
  `set_layer_text` with the same bytes keeping the root and the reload record, new text in
  place re-reading the layer above that tested its define, a policy judging against the
  layers below without the old version and its refusal changing nothing, and the errors.

## D237. A list describes its elements

*Requirement note 0025, from the editor integration. The design is
`dev/list-elements-note.md`; the JSON's shape, the name `length`, and covering parameters too
are the owner's choices.*

- **The need.** D233 described a list of one-value elements (`std::vector<float>`: `values`
  `["float32"]`, `count` `"any"`). A list of the game's own type, `std::vector<vec2>` or
  `std::array<vec2, 4>`, nests each element in parentheses, so its values cannot be listed
  flat and the reference wrote `values: null`: a tool could not make the tweak, and a point
  given one number passed every tool and failed in the game.
- **The converter says what its element is.**
  - A list converter declares `using element = T;`, and a fixed-size one also
    `static constexpr size_t length = N;`. `Convert<std::vector<T>>` and
    `Convert<std::array<T, N>>` do, and a game's own list converter may.
  - `detail::list_element<T>()` reads them at compile time into a `baker::ListElement`:
    `type`, `values`, `count` and `length` (0: any number).
  - `TweakBase::list_element()` gives a tweak's, through one more virtual that no read
    calls. A parameter's is in its `ParamText`, which only the reference and `check` read.
- **The JSON.**
  - `baker.tweaks/1.5` and `baker.reference/1.4` give each tweak and parameter
    `"element": {"type", "values", "count"}` (or `null`) and `"length"` (or `null`), beside
    the value's own `values` and `count`, which are unchanged.
  - `json_list_element` writes both, for tweaks and parameters alike.
- **Behaviour that changes.** A list tweak's `default` and `value` are written in
  parentheses however many elements the list has: `((0.0 0.0))` for one `vec2`, `(3)` for
  one int. Before, one element was written bare, and `(0.0 0.0)` read back as two numbers.
  A 1.4 reader already unwraps parenthesized text for a list (its `count` is not
  `"exact"`).
- **Without the game.**
  - `TweakDescription` and `ParamDescription` take `.element`.
  - `DescribedTweaks::add` makes a tweak that reads a list by its elements
    (`detail::reads_list`): a fixed-size list needs `length` of them; an element of one of
    Baker's types is read bare; one of the game's own is read from its parentheses, as
    `Values::read` reads it.
  - An element type that is neither Baker's nor given its values is refused, naming the
    tweak.
  - `check` holds a literal list argument to a parameter's element, for a native's
    parameter too, unless one of the list's elements is evaluated (left to the call).
  - A declared function's call holds it in `has_type`.
- **Range and `one_of` apply to each element.** `check_tweaks` judges every number and
  symbol inside each element of a list of the game's own type, one level down.
- **Found while building:** an untagged element, `(40 0)`, must be read with `nodes()`.
  `values()` skips the first node as a tag, which hid the 40 from the range.
- **Cost.**
  - `tools/count_instructions.py` against main (7244485): `lookup` 205, `set` 624, `call`
    307 and `frame` 197, all unchanged.
  - `declared` went from 520 to 524 (+0.77%). The first version reached through each
    parameter's text for its element and fetched the argument's array first: 538, then
    526 with the list check moved out of line (`BAKER_COLD`).
  - `ParamInfo` now carries `listed`, a byte in what was padding beside `raw`, so it stays
    32 bytes and the test is one byte load from the line the call already reads.
- **Tests.**
  - The JSON of `std::vector<vec2>`, `std::array<vec2, 4>`, `std::vector<float>` and a plain
    `vec2`, with a list bound to one element written `(1.0)`. (Constructing a one-element
    `std::vector` from a braced list in a test trips GCC 13's `-Warray-bounds` false
    positive at `-O2`, so the one element comes from the data.)
  - Tweaks described from the JSON's fields alone, judged as the game's against: good data,
    a point given one number, a point outside the range, three points of four, an element of
    the wrong type, and a symbol outside `one_of`.
  - The refusal of an element type with no values.
  - A native and a declared `std::vector<vec2>` parameter, both refusing a bad point in
    `check` and passing a list with an evaluated element, the reference describing the
    native's element, and a declared call refusing the bad point.

## D238. Rules between values, declared in shapes

*The design is `dev/data-rules-note.md`, agreed with the owner. Where rules are evaluated,
how a rule reads another table, what a failure shows, and the table-wide form are the
owner's choices, made while building it.*

- **The need.** Some rules span several values: a unit starts at or below its maximum
  health, loot weights sum to 100, a card's power is near its tier's ideal. Games kept them
  as assertions in code or a spreadsheet, and shapes checked one field at a time.
- **The declaration.** A shape may hold `(rule "message" {expression} (warn))`.
  - `shape::Rule` keeps the message (a view into the declaration, which the Set keeps),
    the expression as written, `warn`, and where it is declared. `Shape::rules` lists them.
  - Malformed rules are located errors: no message, no expression, a value that is not an
    `{expression}`, or anything but `(warn)` after it.
  - `rule` is now a reserved word in a shape, as `at` and `keyed` are, so no field may be
    named `rule`.
  - Layers replace a rule by its message. With packs, a softer pack may make a harder
    pack's rule an error, but softening it to `(warn)` or changing its expression is refused
    with a warning, and the harder declaration holds (as D145 does for fields).
  - The shapes JSON is `baker.shapes/1.3`: each shape has `rules`, each with `message`,
    `expression` (as Baker text), `warn`, `file` and `line`.
- **Deviation: where rules are evaluated.** The note put the evaluation in `check()` and
  `check_validator`, in `baker::script`. Those take a `const Context&`, script does not
  link shape, and a rule binds `$variables` and calls functions. Asked, the owner chose
  `baker::tools`, which now links `baker::shape` when it is built:
  - `tools::check_rules(tree, shapes, ctx, report)` evaluates every rule over the records
    its shape governs.
  - `tools::rules_validator(ctx)` is the same for `Config::add_validator`, on the game's
    thread. It reads the stack's shapes as `shape::validator()` does and leaves their
    declaration errors to that validator.
  - The host kit's `Live` adds it beside `shape::validator()`, and its `check` command
    reports a broken rule as a shape error, failing the check.
  - `shape::each_ruled(tree, shapes, visit)` finds the governed records, as `check()` finds
    instances: by tag, or at a keyed shape's path. It has its own walk, so that
    `Checker::walk` compiles as it did (see D235's layout cost). A list of nested shapes'
    untagged elements is not visited.
- **What a rule reads.**
  - Its record's fields as `$variables`: one value is itself, several an array. A field the
    record lacks is unset, so reading it fails to evaluate.
  - Every `$variable` the expression mentions is saved first and restored after, so the
    Context's own are untouched.
  - **Deviation:** `{data SEGMENT ...}` takes its path as arguments, each evaluated, so
    `{data tiers $tier ideal}` follows a key. A dotted symbol is one or more segments. The
    note had `{data tiers.$tier.ideal}`, expanding `$tier` inside a symbol, which script does
    nowhere else; the owner chose segments.
  - `{data.sum PATH [FIELD]}`, the owner's choice for a rule over a whole table, sums each
    child's FIELD, or each child's first number. It is an int when every addend is.
  - Both read the tree under check (a thread-local set by `check_rules`), never a live
    Config, and fail outside a check. `tools::declare_rule_functions(ctx)` registers them,
    so a tool's `check()` knows `data`, and a game function in a rule is demand.
- **A failure.**
  - A false rule is an error, or a warning with `(warn)`, located at the record with its
    path. Its message lists each `$variable` the expression mentions that the record set,
    with its value: `starts at or below its maximum ($start_hp 12, $max_hp 10)`. The owner
    chose that over a rule naming them.
  - A rule that fails to evaluate, or gives something other than true or false (an
    integral number reads as a bool, as `if` reads it), is an error naming the rule and why.
- **A build without baker::script.** `baker_shape` gets `BAKER_SHAPE_NO_SCRIPT`, and
  `shape::validator()` says once per process that the shapes hold rules it cannot check.
- **Cost.** A scratch program pushed the shape benchmark's 2,000-record layer with
  validators (Release, best of 30, pinned):
  - with no validator, 1.7 us;
  - with `shape::validator()`, 173.1 us;
  - with it and `rules_validator`, no rules: 169.9 us, the same within noise;
  - with one rule (`{< $damage $price}`) on each record: 1110.5 us, about 470 ns a rule.
  - The first version took 665 ns: it re-scanned the expression, looked its variables up
    and built the message text on every record. Now the scan and the variable cells are
    found once per check, and the text is built only for a failure.
  - 3,000 records with two rules each is under 3 ms a reload. Nothing runs on a read or a
    frame.
- **Tests.**
  - In the shape library: rules read with their lines; one replaced and softened by a later
    layer, and one added; malformed rules located; a softer pack's softening and change
    refused and its hardening taken; `each_ruled` visiting keyed records and tagged nested
    ones with their paths; the JSON; and the no-script warning, in the data-only build
    only.
  - In tools: a rule holding, failing with its values, and `(warn)`; one calling an unknown
    function, one giving 4.5, and one reading a missing field; a key followed with
    `{data tiers $tier ideal}` and a table summed with `{data.sum}`; `{data}` failing
    outside a check; the Context's variables restored; a live edit to a file breaking a rule
    and warning at the reload; a layer softening a rule and adding one; and `check()`
    reporting a rule's game function as demand, `data` known.

## D239. Laying out text as Baker writes it, keeping its comments

*Requirement note 0026, from the editor integration. The design is `dev/format-note.md`; the
layout rule, alignment, blank lines and the kit's command are the owner's choices.*

- **The need.** Nothing laid out Baker text. People aligned brackets by hand, an agent's
  edit left whatever indentation it wrote, and each tool that writes a file wrote as it
  could. A formatter in each tool would be another copy of Baker's syntax and of its
  writer's rules.
- **`tools::format_text(text, out, options)`** reads the text with `read_structure` and
  changes only the gaps between its tokens and comments, so every token, comment, directive,
  macro and spelling is kept and the text reads as the same tree.
  - **The layout is `write_dta`'s:** a form on one line if its flat width fits the width
    less its indent; else its first item on the opening line and each later one a line
    deeper, the close after the last.
  - A form holding a `;` comment or a directive (but `#remove`, a value) is never put on one
    line.
  - A directive keeps its arguments on its line, and `#define N (` and `#autorun {` keep
    their bodies' openings there, as the parser requires.
  - A `;` comment that followed code stays on that line, and one on its own line stays so;
    a block comment stays inline or on its own line, as written.
  - One blank line stays where any was written, at the top level or between children of a
    broken form; none at the start or the end.
  - Text that does not parse is written unchanged, with the read's errors.
- **Alignment as written.**
  - A block of consecutive one-line sibling forms is aligned if two members' second items
    were at one column, one of them padded. Every member is then padded to the block's
    widest first item.
  - The note had each run join only lines at the run's column. That broke on the case
    alignment exists for: a longer key typed with one space in an aligned table split the
    run, and the table collapsed. The block rule re-aligns it.
  - Trailing comments on consecutive lines at one column, as written and in the output, are
    put one space past the longest line. The output condition was added after a narrow
    width broke forms between such comments, and the second pass then undid the first.
- **Edits.** Each edit is a gap `{begin, end}` replaced by `newlines` line ends and `spaces`
  spaces, so it needs no string. The text's line end (`Formatted::line_end`) is the one
  written: CRLF text stays CRLF.
  - A `;` comment's span excludes a CRLF's `\r`, or the formatter doubled it.
  - A byte order mark at the start stays.
- **A range:** only the top-level forms that `[begin, end]` touches are laid out; every
  other gap is kept as written.
- **The project file:** `(format (indent N) (width N))` fills `Project::format`, a
  `WriteOptions`, defaulting to `WriteOptions`' own. The stacks' project files say `(format
  (indent 3) (width 100))`. Their data files are not reformatted here: 62 of the 68 `.dta`
  files in the repository would change, mostly forms that fit the width joining onto one
  line, and that is a change of its own.
- **The kit's `format` command.**
  - `format [FILE...]` rewrites the files with the project's layout. With no file it takes
    the files the stack reads under the project file's directory.
  - `--baker-check` writes nothing and exits 1, listing each file that would change.
  - `--baker-json` gives `baker.format/1`: each file's `changed`, `line_end` and edits as
    `[begin, end, newlines, spaces]`.
- **Cost.** A 2 MB file in Release: `read_structure` 16.2 ms, `format_text` 57.8 ms in all,
  best of seven, pinned. That is within the note's 100 ms; the Debug test run takes about
  480 ms. It allocates a vector of children per form beside the lists and the output.
- **Tests.**
  - The writer's layout, wide and narrow, and agreement with `write_dta` on text a tree
    keeps whole.
  - Trailing, own-line and block comments, and a `;` comment breaking a form.
  - Directives with their arguments, `#define N (` joined, `#autorun`, `#remove` inline.
  - An aligned table kept, re-aligned after a longer key, and an unaligned one left
    unaligned; trailing comments re-aligned.
  - Blank lines kept once, collapsed and trimmed.
  - Text that does not parse unchanged; a range.
  - The edits applied give the text, with CRLF and a byte order mark.
  - Every `.dta` under tests, examples and stacks at three layouts: the same tokens and
    comments, and a second pass changing nothing.
  - Linear time as a ratio: 2 MB against 0.5 MB, under 8 times (a layout that looked back
    would take 16). The first version held a Debug run to 2 s, and TSan in CI took 2.4 s: a
    wall-clock bar is no test under a sanitizer, so the 100 ms is a Release measurement
    here, not an assertion.
  - The project's `(format ...)` and its error.
  - The `format` command's `--baker-check`, `--baker-json`, rewrite, and no-file form.
- **Found at the 0.6.0 release.** The corpus test walked `stacks/`, which the released tree
  lacks, and the directory iterator threw: every verify job failed and nothing was
  published. It skips a root the tree lacks and requires more than 20 files, which the
  released tree's 29 meet; the development tree adds the stacks' 39.

## D240. Tweaks that agree across a change: `read_consistent`

*The design is `dev/tweak-generation-note.md`, agreed with the owner.*

- **The need.** A reload, a live edit or a layer change updates tweaks one at a time on the
  game's thread. Each read is atomic, but a worker reading several mid-update could see the
  new gravity with the old jump speed, and an engine whose workers run across the frame's
  swap point cannot keep those reads on the game's thread.
- **A seqlock per registry.** `TweakRegistry` holds a `std::atomic<uint64_t>` generation,
  odd while its tweaks change.
  - The writer: `begin_change()` stores generation + 1 (relaxed) then fences (release); the
    tweaks' own relaxed stores follow; `end_change()` stores + 1 again (release).
  - **Where:** the commit's bind pass (every reload, merge, layer push, removal, toggle,
    restore), `retune` (`Config::set`'s fast path and `clear_scratch`), `Config::bind` (a
    tweak made while a Config is up), and `set_values` without a Config. In each, `on_change`
    callbacks run after `end_change()`, so changes never nest.
  - The reader: `read_consistent(fn)` loads (acquire), waits while odd, runs `fn`, fences
    (acquire), and loads again (relaxed); it returns when the two are equal.
  - It spins 64 tries, then yields (`detail::wait_a_moment`, out of line so the header needs
    no `<thread>`).
- **Which tweaks.** Atomic ones only: a T trivially copyable and lock-free. `fn` is opaque,
  so a non-atomic tweak read inside it cannot be refused at compile time, which the note left
  open. The header and the cookbook say a `std::string` or `std::vector` tweak is read on the
  game's thread only.
- **Deviation: the `Config::set` test.** The note asked for a worker to see two tweaks
  agree through `Config::set` on both. Two `set` calls are two changes, and a reader between
  them rightly sees one. The test instead sets one value, `(span k k)`, whose two elements
  two tweaks read (`span.0`, `span.1`): one change that moves two tweaks, seen whole.
- **The tests show what they guard.** A worker reading two tweaks that 400 replacements of a
  text layer keep equal, and two that 2,000 `set`s keep equal, never saw them differ. The
  same workers reading without `read_consistent` saw them differ 456 times in 126,656 reads
  and 44 in 2,163 (Release). TSan in CI runs them.
- **Cost.** `tools/count_instructions.py` against main (12df7e2): `lookup` 205, `set` 624 to
  623, `frame` 197, `call` 307. On x86 a release fence is a compiler barrier, and the two
  stores the set path gained were absorbed by its code layout. A tweak's read is unchanged:
  one relaxed load.

## D241. Scenarios: named endings and repeated commands

*The design is `dev/scenario-outcomes-note.md`, agreed with the owner; it follows D223.*

- **Named endings.** `(until {command})` gives 0 to go on, a symbol to end the run with
  that name, or any other nonzero value to end it named `until`.
  - `sim::Run::ended` is a symbol, `until`, or `length`. It replaces the `bool until`,
    which went with every reader of it: the kit's text line, the results' JSON and `.dta`,
    and `read_results`.
  - `$ended` is set before the objectives are measured, beside `$steps`.
  - `sim`'s text names it: `siege seed 1: passed (victory at turn 15)`; `until` reads as
    before, `(ended at turn 12)`.
- **The results: `baker.sim/1.3`.** A run's `ended` may be any name, so a 1.2 reader that
  knew only `until` and `length` must allow others: a new minor version. The `.dta` results
  write `(ended NAME)` where they wrote `(until 1)`.
- **Deviation: where the tally goes.** The note put the tally of endings in `summary`, as
  `"endings": {"victory": 7}`. `summary` is a list of per-objective tallies, and a
  per-scenario entry in it would mix two kinds. The tally is a top-level list instead:
  `"endings": [{"scenario": "siege", "endings": {"victory": 7, "defeat": 3}}]`, in scenario
  order.
- **Repeated commands.** `(every SECONDS {...})` and `(every step N {...})` run at each
  multiple of their period, from step 0.
  - A period in seconds is due at each multiple by the half-step rule, as `(at ...)` is,
    each multiple worked out on its own so the steps never drift.
  - At one step, the `(at ...)`s due run first, then the `(every ...)`s, each in the order
    written.
  - A period of zero or less is an error at the form, from the scenario's read, which
    `check` reports.
  - Each `(every ...)` keeps its next due step and multiple in the `Stepper`, set when it
    is made, so a step with nothing due still allocates nothing. The quiet-step test now
    steps before an `(every 0.5 ...)` is due.
- **Tests.**
  - A run ended `victory`, its `$ended` read by an objective, and the results' `ended`,
    their `endings` tally and the `.dta` round trip. A nonzero number still ends a run as
    `until`, and the ceiling as `length`.
  - `(every step 5 ...)` over 20 steps running at 0, 5, 10 and 15, after the `(at step 5
    ...)` at step 5.
  - `(every 0.25 ...)` at 10 Hz due at steps 0, 2, 5 and 7.
  - Zero and negative periods refused.
  - The `SimRun` stack gained an `(every ...)`: the frame-driven run's output is still
    `run_command`'s, and its quiet steps still allocate nothing.

## D242. Defines a host supplies, who made each, and changing them live

*The design is `dev/host-defines-note.md`, agreed with the owner.*

- **Who made each define.**
  - `LoadSession::define(name, DefineFrom)` records the origin: `Host` by default,
    `Project` for a project file's `(defines ...)`, `File` for a `#define` (with its file
    and line).
  - `active_defines()` lists the flags that stand, in the order made, less those
    `#undef`'d.
  - Macros stay in `macro_definitions()`, and a flag redefined as a macro leaves the list.
- **`ProjectOptions::defines`**, a span of names, are defined by `open_project` as the
  host's, beside the project's own.
- **`Config::set_defines(names)`** replaces the host's flags on an open stack.
  - Each read now records the names its `#ifdef`, `#ifndef`, `#define` and `#undef` named
    (`LayerState::tested`).
  - A layer that touched a changed name is read again in place, with the sessions below it.
  - Every other layer keeps its tree. Its session takes each changed name as the session
    below now has it, so a lower file's own `#define` of the name still stands when the
    host drops it.
  - A cache's replay parses nothing and records no tests. A session counts the files it
    parses, and a layer whose read parsed none is read again.
  - One merge follows, recorded with the trigger `defines`. The same set changes nothing.
    If a layer does not read, the host's defines are put back and nothing changes.
  - It needs no development build: a shipping game decides a mode too.
- **Deviation: what "keeps the rest" costs.** The note said the rest are kept. Layers
  above a re-read one keep their trees, but their sessions are copied to carry the change,
  so the layers above them read with the right defines. That copy is per layer, per
  `set_defines`, and nothing on a read.
- **The JSON.**
  - `baker.check/1.4` and `baker.reference/1.5` gain `defines`: each flag's `name`,
    `origin` (`"host"`, `"project"`, `"file"`), `file` and `line`.
  - A field added, so a new minor version of each. The kit's example, the stacks' agent
    guide and every test that pins a version follow.
- **`explain`.**
  - Each session records the `#ifdef` or `#ifndef` branches its reads took
    (`conditional_sections()`): name, `#ifndef` or not, the `#else` or not, and the lines.
  - `ExplainEntry::section` is the innermost one around the line a layer's value was read
    at, and `config.explain` writes it as `(chosen_by server ifdef)`.
- **Tests.**
  - The host's, the project's and a file's defines listed with their origins, the host's
    seen by `#ifdef`.
  - `set_defines` re-reading only the layer that tested the name: the others keep the same
    tree objects, and the value moves.
  - The same set changing nothing, and a second set bringing the first back.
  - A file's own `#define` standing when the host drops the name.
  - A layer that does not read under the new set leaving defines and value as they were.
  - `explain` naming the `#ifdef` and then its `#else` after a change.
  - Check's JSON listing the host's define. The data tests run in the shipping build too.

## D243. A directory of layers: mods, DLC, plugin packs

*Built 2026-10-23, from `dev/layer-directory-note.md`.* A host with mods, plugin packs or
DLC names a directory, not each file: `Config::push_layer_dir(name, dir, options)`, or
`(mods (dir "mods"))` in a project's layers.

- **What it finds.** A layer for each `*.dta` file directly in the directory, named by its
  file name, and for each subdirectory that holds a `layer.dta`, named by the subdirectory.
  They stand in the order `order.dta` lists, then the rest in name order. A name it lists
  that the directory lacks is a warning located in `order.dta`. An `order.dta` that does
  not parse, or holds anything but `(order NAME ...)`, fails the push or the reload, which
  then changes nothing. A found name already taken (by another layer, `scratch`, or a
  file and a folder of one name) is left out with a warning naming its file.
- **Listing.** `LoadSession::set_lister` replaces the disk's listing as `set_reader`
  replaces reading; the default lists with `opendir` or `FindFirstFileA`, in
  `src/data/list_dir.cpp` so the system headers stay out of the parser, and still without
  `std::filesystem` (D22). The lister gives paths, not kinds: an entry with no extension
  that is not hidden is looked into for a `layer.dta`. A folder named with a dot is not.
  The kit passes `CommandHooks::list` to Live's new `LiveOptions::lister`, falling back
  to the disk as its scenario directories do.
- **Deviations from the note.**
  - *The entry is a layer.* `name` is a layer that holds nothing, with the found layers
    directly above it. It anchors placement (`.above = "mods"` goes above all of them; a
    found layer cannot be an anchor), `remove_layer("mods")` and `pop_layer` take the
    whole directory, and `set_layer_enabled("mods", b)` sets every found layer. A found
    layer cannot be removed alone: removing its file removes it. The note left the entry's
    own identity open; a layer was the least new machinery, since placement, snapshots and
    `stack_files` already work in layers.
  - *A found layer that does not read stands empty*, rather than being refused. Its error
    goes to the warning handler, located, and it is read again when its files change, as
    `changed()` already notices for any layer, so a modder's fix takes effect at the next
    reload without a listing change. It stays in `layers()`, so a mod menu still shows it.
    Its `#autorun` is skipped.
  - *The reference does not list layers.* It lists none today, so there is no place for
    the directory; `stack_files()` names it.
- **Reload.** Each reload asks every directory whether its listing (a hash of its sorted
  entries) or its `order.dta` changed, and lists a changed one again into a copy of the
  stack that replaces it only if every layer reads. A layer that stays keeps its state,
  its enabled flag among it; a new one takes the directory's. In shipping, reload is off,
  so the directory is listed only at the push.
- **Watching.** `StackFile::directory` marks the directory's own entry in `stack_files()`,
  followed by its `order.dta` and each subdirectory's absent `layer.dta`. The watcher
  watches such an entry whole: any name reported in it changes it. It now also reports a
  directory created in a watched one (inotify `IN_CREATE` with `IN_ISDIR`; on Windows,
  `FILE_NOTIFY_CHANGE_DIR_NAME`), so a mod dropped in as a folder is seen.
- **Cost.** A scratch program, Release, pinned, best of 31, three runs:
  - an unchanged reload of 100 file layers, 137 to 168 us; of a directory of 100 layers,
    162 to 205 us. The difference, 25 to 40 us, is the listing, its hash and the read of
    `order.dta`.
  - pushing 100 file layers one by one, 3.9 to 4.7 ms (a merge each); pushing the
    directory, 0.65 to 0.78 ms (one merge).
  - A stack without a directory adds one test of an empty string per layer to a reload's
    scan. Nothing runs on a read or a frame.
- **Tests.** Discovery and order, with a folder that includes beside itself, a hidden
  folder and a text file ignored, and the missing name located; name order without an
  `order.dta`; `stack_files()`; a layer that does not parse, names taken, a bad
  `order.dta`, a missing and an optional directory; placement, removal and popping, and a
  policy refused; reloads that add, remove and reorder, a folder that gains a `layer.dta`,
  a broken `order.dta` that changes nothing, and a broken layer fixed; a layer turned off
  across a rescan and the whole directory turned off; a host's reader and lister; the
  project entry, `dev_only` in shipping and `skip_dev_only`, and a malformed entry
  located; and Live noticing a file added, a folder added, and a file removed.

## D244. A directory as the children of one array: `#include_dir`

*Built 2026-10-23, from `dev/include-dir-note.md`.* A game with a record per file names the
directory instead of each file:

```dta
(cards
   #include_dir "cards"
   (starter_deck fireball fireball shield))
```

- **What it reads.** Each `.dta` file of the directory becomes a child named by its file
  and holding the file's nodes, `(fireball (cost 3) (damage 6))`, and each subdirectory a
  child named by it and holding its own, `(fire (ember ...))`. Hidden entries and
  entries with any other extension are skipped. A name that `is_bare_symbol` refuses, or
  that holds `.` or `/`, is an error at the directive, as are a file and a folder of one
  name. The order is D243's: `order.dta`'s names, then the rest in name order, a missing
  name warned in the session's warnings. D243's ordering and listing moved into
  `detail::directory_order` and `detail::list_with`, which both use.
- **Where.** The path resolves as `#include`'s does: beside the file, then each include
  directory, the first that lists. Each file counts as an include toward
  `max_includes`, and reads as an included file, so it may declare a pack or an origin.
- **Provenance and write-back.** A record is an array whose file is the record's file, at
  line 1, and its nodes keep their own lines, so `source()` names `cards/fireball.dta:2`.
  In edit mode the record's span is its whole file, so `write_back` edits a value in place
  in the record's file. A subdirectory's table is written in no file: `write_back_to`
  refuses a value added under it, in it or in one of its records, located at the
  directive, and writes nothing. The refusals that named `#merge` alone now name
  `#include_dir` too.
- **Change.**
  - *The cache* records each directory listed, as a file entry with size -2 and its
    listing's hash, or -3 for a candidate that did not list; `cache_fresh` lists it again
    through the session's lister.
  - *A Config* records a load's listings as deps marked `directory`, through a lister it
    wraps around the session's as it wraps the reader. `changed()` lists such a dep again,
    and `stack_files()` reports it with `StackFile::directory`, so the kit's watcher
    watches it whole (D243). D243's directory of layers now records its directory the same
    way, instead of a hash of its own. A poll lists each directory a stack depends on, into
    a kept buffer; the listing's strings still allocate, so a stack with a directory no
    longer polls without allocating.
- **Deviation: packs.** The note put each file in the pack of the file holding the
  directive. A file `#include`d is in no pack unless it declares one, and a file read by
  `#include_dir` is read the same way; changing what a pack covers for both is a change of
  its own, if a host needs it.
- **Cost.** Load time only. A scratch program, Release, pinned, best of 21: 500 records of
  three values, by `#include_dir`, 1.53 to 1.69 ms; by 500 written `(cardN #include ...)`
  lines, 1.51 to 1.62 ms. Under callgrind, five loads take 44.6 M instructions by
  `#include_dir` and 50.0 M by the written list. The first version took 2.04 ms: its check
  for two records of one name compared each with every other, a quarter of the time; it
  now compares neighbours after the sort. `tools/count_instructions.py` against D243's
  commit: parse +0.02% (one more directive name to compare), lookup unchanged.
- **Tests.** Files wrapped by name beside other children, with their own files and lines;
  a subfolder as a nested table, `order.dta`'s order with a missing name warned, a text
  file and a hidden folder skipped; a layer above retuning a record and adding one, and
  `source()` at the record's file and line; `stack_files()` naming the directory; a host's
  reader and lister; the cache stale after a file is added, removed or edited, or
  `order.dta` is written; errors for a name with a space, a file and a folder of one name,
  a file that does not parse, a missing directory, and text that may include nothing; the
  include directories searched; a Config's reload adding and removing a record;
  write-back into a record's file, and a value added under a folder's table refused;
  and Live noticing a new record's file.

## D245. A curve as a value

*Built 2026-10-23, from `dev/curve-note.md`.* A curve is a function designers tune, such as
reward by stage or falloff by distance: `(falloff (0 1) (5 3) (10 8))`.

- **Deviation: the syntax.** The note wrote `(falloff (curve (0 1) ...))`. An array whose
  first node is a symbol is a key in Baker, so `(curve ...)` would be the key
  `falloff.curve`, with `falloff` holding no values: explain, write-back and
  `layer_effect` would name the inner path, and a layer that left out `(extend ...)` would
  keep the one below it. The owner chose to make the curve the key's own values: the
  points, after up to two bare symbols, the interpolation and the extension, in either
  order. The extension's names are `clamp`, `extrapolate` and `loop`; the note's
  `(extend linear)` became `extrapolate`, so no name is both an interpolation and an
  extension. A layer then replaces the whole curve as it replaces any key's values.
- **Interpolation.** `monotone` (the default) is Fritsch and Butland's: flat at a key that
  is a peak or a valley, else a weighted harmonic mean of the two secants, which keeps each
  segment within its keys. `catmull-rom` takes the secant across the two neighbours. Both
  take the one-sided secant at the ends. A point's own slopes, `(x y in out)`, replace the
  computed one on each side; a `linear` segment with one becomes a cubic Hermite through
  it, and `constant` ignores them. `extrapolate` goes on along the end key's slope.
- **C++.** `baker::Curve` (`<baker/curve.hpp>`, baker::data) views the tree's nodes, or
  points a host keeps, which is how a host builds one to set a tweak. `read_curve` says why
  values are not a curve without allocating, and `Convert<Curve>` makes `get<Curve>` and
  `Tweak<Curve>` work; the tweak keeps its tree, so its curve stays valid until the next
  reload. Writing one leaves out the defaults, and a whole number is written as an int.
- **Script.** `{curve.sample path x}`, bound with `config.get` by `bind_config_tools`, in
  every build.
- **Checking.** A shape field type `curve`, its `(range lo hi)` on every y. A tweak's range
  holds a curve's y alone in `check_tweaks`, and `DescribedTweaks` takes the type `curve`
  with no value types. The tweaks JSON names the type `"curve"`; the shapes JSON is
  `baker.shapes/1.4` for the new field type. The reference lists no tweaks, so it has
  nothing to name.
- **A fix found on the way.** A described tweak whose default did not read was destroyed
  unattached, and `TweakBase::detach` took a tweak with no previous one for the head and
  emptied the registry: every tweak a tool had described before it was lost. `detach` now
  unlinks only a tweak that is in the list.
- **Cost.** A scratch program, Release, pinned, best of 15; a curve's x spread over its
  span:

  | points | read | monotone | catmull-rom | linear | constant |
  |---:|---:|---:|---:|---:|---:|
  | 4 | 21 ns | 65 ns | 61 ns | 30 ns | 25 ns |
  | 16 | 70 ns | 72 ns | 68 ns | 31 ns | 26 ns |
  | 64 | 272 ns | 78 ns | 77 ns | 35 ns | 30 ns |

  The cubic modes read the four keys around the segment for their slopes; the search reads
  only x, which took 64-point monotone from 101 ns to 78. Reading checks every point once.
  `tools/count_instructions.py` against main: lookup, set and frame unchanged.
- **Tests.** Each interpolation at its keys, between them and beyond them under each
  extension; one point and no points; monotone within its keys where catmull-rom
  overshoots; a point's slopes, and a kink; every refusal `read_curve` gives; writing a
  curve and reading it back, and a host's own points; `Tweak<Curve>` from data, a layer
  replacing a curve whole, `set`, `check_tweaks` with a range on y alone, and the tweaks
  JSON; the shape type with its range and refusals located; `curve.sample`; and a
  described curve tweak, with a refused one leaving the registry whole.

## D246. A name's stable ID: `symbol_hash` and `"x"_hash`

*A spec from the owner, by way of a research session.* Games give names stable integer IDs,
to dispatch in a `switch` and to write into saves, network messages, replays and crash
dumps. `Symbol::hash()` was already such a value, but its function was in `detail::` and
nothing promised it.

- **The API** (`<baker/symbol.hpp>`): `constexpr uint64_t symbol_hash(std::string_view)`
  and the `consteval` literal `"jump"_hash`, both equal to `Symbol("jump").hash()`.
  `detail::hash_symbol_text` is gone; its callers (the empty entry, the intern table,
  `Hash<Str>`, a test) use `symbol_hash`.
- **The promise.** FNV-1a 64 over the bytes as written, UTF-8 for a non-ASCII name, with
  no normalisation; the same on every platform, compiler and build mode. A change of the
  algorithm is a breaking change and needs a changelog entry. `symbol.cpp` holds golden
  `static_assert`s (the empty string, FNV's own vector "a", "jump", and "épée" in UTF-8),
  so the library does not build if it changes; the tests assert them again, and through
  `_hash` too.
- **`"x"_sym` interns with its compiled hash** through `detail::intern_hashed(text,
  hash)`, so its first call does not hash. `Symbol(text)` keeps its own direct path: routing
  it through the exported function cost `lookup_text` 2 instructions a call, which the
  first version did.
- **Cost.** `tools/count_instructions.py` against main: lookup, lookup_text and parse
  unchanged. `tools/bench_compare.py` (lookup and parse, 7 runs a side, pinned) moved rows
  the change does not touch, by up to 35% (`try_find` over 1,000 children, 302 to 198 ns),
  and `find_float("key19")` by +5.3%, with no change in instructions: code layout. The
  saving itself is the runtime hash of each literal, once per process: a scratch program
  times `symbol_hash` at 6.3 ns for 8 bytes, 12.4 ns for 16 and 26.8 ns for 32 (Release,
  pinned, best of 15).
- **Docs.** The cookbook's "Stable IDs for names": a hash for IDs that outlive the process,
  a `Symbol` for everything else, and data files and caches keep the text.
- **Tests.** The golden values; a `switch` with `_hash` labels over names interned from a
  literal, from runtime text, and from a data file, a non-ASCII one among them; compile
  time, run time, `_sym` and `Symbol` agreeing, and `_sym` interning the same Symbol as text
  does. The header gate compiles `symbol.hpp` alone.

## D247. Two names that share a hash are reported (builds that are not shipping)

*A spec from the owner, by way of a research session; the default's behaviour is the
owner's choice.* With games keying on `Symbol::hash()` (D246), two names of one 64-bit hash
would make a `switch` or a save lookup take one for the other, silently. Baker's own table
compares text and stays correct.

- **Where.** On the insert path alone: the lock-free probe that finds an interned name is
  unchanged (D197). A new name takes the lock and probes again; that probe, in a build that
  is not shipping, notes the first entry it passes with the same hash and other text. Every
  earlier name of that hash starts its probe at the same slot, so the new one passes it.
  The insert is out of line now (`add`), and `table()` forced inline: the first version cost
  `lookup_text` 15 instructions a call, from the larger function, and then 2, from
  `table()` no longer inlining.
- **The report.** After the lock is released, so a handler may intern: an `Error` with the
  new `ErrorCode::Collision` (named `collision` in the check JSON), naming both names and
  the hash in hex, and saying that only code keyed on the hash is at risk. Both names stay
  interned, distinct Symbols. `set_symbol_collision_handler(fn)` (`<baker/error.hpp>`) sets
  the handler, a function pointer in an atomic, and returns the one it replaces; null
  restores the default. The owner chose a default that writes the report to stderr and
  aborts, in every build that is not shipping. Under `BAKER_SHIPPING` the check and the
  report compile out.
- **Located.** A thread-local intern site, set once per file and not once per name: each
  parser sets its file and a pointer to its current line, and puts the includer's back when
  it ends; a binary cache's load sets the cache's name for its interning. A collision from
  a data file is reported at its file and line, an included file's at that file.
- **The test seam.** `detail::intern_hashed(text, hash)` (D246's, for `"x"_sym`) plants a
  name under another's hash, as no practical FNV-1a 64 collision exists. The spec asked for
  a seam only tests see; this one is in the public header's `detail`, documented as
  requiring the text's own hash.
- **Cost** (Release, this container):
  - `tools/count_instructions.py` against D246: lookup and lookup_text unchanged; parse +23
    instructions a file (the site, set and restored).
  - A scratch `intern_threads` driver, best of 5, per call per thread, before and after:
    interned names from 1, 2 and 4 threads, 9.3, 9.4 and 9.3 ns against 9.3, 9.6 and
    9.7 ns. New names, the insert path, from 1 thread, 119–135 ns against 119–124; from 4,
    900–940 against 903–989. From 2 threads, consistently slower: 518–589 ns against
    631–750 in three runs. The critical section does no more work, as one thread shows;
    two threads inserting at once contend differently. It is load-time only.
  - `tools/bench_compare.py` (lookup and parse, 7 runs a side): rows moved both ways, rows
    that never intern among them (`try_find` on an array −39%), with no change in
    instructions: code layout.
- **Not tested:** a collision from a binary cache. A cache cannot be written in the test's
  process without interning its names first, so a cache's names are never new there. Its
  load interns through the same constructor and sets its site.
- **Tests.** A planted collision reported once with both names, and in shipping not at all;
  interning either again reports nothing; both distinct, working Symbols; a collision in a
  data file at its line, through an `#include` at the included file's line and the
  includer's after it; four threads interning while one plants a collision, reported once,
  which TSan in CI runs.

## D248. Metadata by spelling: an `@` tag is never a value

*The at-metadata syntax idea, prototyped on `claude/fervent-cray-l1kyf0-syntax-at-metadata`
(its design note is that branch's `dev/syntax-at-metadata-design.md`), reviewed with the
owner on 2026-10-30, who chose the full change as built: the boundary in the tree and the
parse-time rule, not the lighter spelling-only pass. Revisits D88, D218 and spec §4.*

- **The need.** Metadata was told from data by its place and a word list: a tweak's value
  stopped before a trailing run of children tagged `range`, `step`, `desc`, `note`, `kind`,
  `group` or `one_of` (D88), a rule D218 had to export because tools repeated it and
  differed, and the shape grammar reserved its own eleven words. So `get<std::array<float,
  3>>` of `(tint 0.9 0.5 0.2 (range 0 1))` failed (D88's "Not changed"); a record's field
  named `kind`, `desc`, `step` or `at` read as metadata when it came last (133 such fields
  in the corpus, held apart by position); `(rnage 0 1)` was a field, silently; a shape
  could not describe itself; and a `{func}` body whose first form was `(status 1)` lost it.
- **The rule.** A child array whose tag is `@` and at least one more character is
  metadata, and nothing else is. A lone `@` is an ordinary symbol: the raw gate's corpus
  binds a cheat to the `@` key, `('@' "..." {fake_win 2})`, which the prototype refused.
  Metadata comes after the value: in a parenthesized array, every child after the first
  metadata child is a tagged array (a field or more metadata). A value there is a `Syntax`
  error at the array, "metadata comes after the value: move (@range 0 1) after 5". The
  prototype located the child by lexing again, which a macro's spliced nodes make wrong; the
  array's own place is always right, and the message names both children. A command's and
  a property's forms are positional and not checked.
- **The tree.** Nothing new in `Node`, `Array` or the arena.
  - `SymbolEntry::size`'s high bit is set at intern time for such text;
    `Symbol::is_meta()` reads it, and `str()` and the table's probes mask it.
  - The index of the first metadata child is kept in `Array::flags_`' 14 spare bits, by
    `finish()` (from the word the tag run's empty-tag test already loads, D125), `set()`
    and `sort_for_lookup()`, which sorts metadata after the other tagged children so the
    values and the boundary survive (D28). `find_sorted` searches the whole array in that
    order; it began at the boundary at first, and CI's lookup fuzzer found the miss: in an
    untagged array, `((@range 0 10) (@ssmall 1))`, slot 0 holds metadata's tag, which no
    boundary names. Metadata past child 16,383 is refused (`Limit`).
  - `values()` ends at the boundary, for every reader. `metadata()` lists the metadata
    children, skipping a field that follows them; `meta(tag)` finds one by the tag run.
    `split_metadata` and `ValueMetadata` (D218) are deleted: `values()` and `metadata()`
    are the same split, for any array.
  - The binary cache keeps the boundary in each array's image, so the format is 7: an
    older build's image of a text with `@` children has none.
- **The readers.**
  - Tweaks read `@range`, `@step`, `@desc`, `@note`, `@kind`, `@group`, `@one_of`; the
    trailing-run scan (`without_metadata`) is gone, its value is `values()`.
  - Shapes: `@at`, `@keyed`, `@optional`, `@range`, `@step`, `@kind`, `@desc`, `@note`,
    `@one_of`, and `(@rule "message" {expression} (@warn))`. `(key_of TABLE)` and
    `(list T)` are types, written where the type goes, and keep their spelling (the review
    had listed `key_of` among the words to change; it is not metadata). A word without the
    sigil after a field's type is an error naming the spelling to use; an unknown `@` word
    on a shape or a field is an error, where other words were ignored. A shape's own
    `(@desc ...)` and `(@note ...)` are accepted, not yet stored. A field may be named
    `at`, `kind`, `desc` or `rule`.
  - `{func}` and `{override}`: the leading `(@status ...)` and `(@doc ...)`; another `@`
    word there is an error, and a form without the sigil is the body's first.
  - `check`'s demand report reads `(@status stub)`; the harness's tooltip reads
    `path.@note`.
  - Scenarios' and objectives' `(desc ...)` and a scenario's `(at ...)` are fields of
    records with no value and stay as they are.
- **`check` warns**, once of each per layer, at the first: an array holding a value and a
  child tagged with one of the seven old words, anywhere among its children ("(range ...)
  beside a value reads as a field; if it is metadata, write (@range ...)"), and an unknown
  `@` word in data ("unknown metadata (@rnage ...)"). Shapes are left to their reader.
- **JSON.** No field changed; paths to metadata are spelled `box.width.@note`, so
  `baker.check/1.5` and `baker.reply/1.2`, minor versions, with no alias. `baker.tweaks`
  and `baker.shapes` print metadata as fields, unchanged.
- **The migration, in this change.** `tools/migrate_metadata.cpp`
  (`baker_migrate_metadata`, built with the tools) inserts the `@` and changes nothing
  else, over `read_structure`'s spans, so Baker's own lexer decides the tokens: D218's
  trailing run after a value, a shape's words, a field's words after its type, a `{func}`'s
  leading forms. `--cpp` migrates DTA in C++ string literals, `--md` in Markdown; `--report`
  lists the renames and the records it leaves for a person (an array with no value whose
  last child is tagged with an old word). Run over the repository: 379 renames in 23 of
  the 68 `.dta` files, 143 in C++ literals, and the user docs. Settled by hand:
  `tests/corpus/game_tuning.dta`'s phase note, written `(@note ...)`; the examples' and
  docs' prose; three expected texts (an example's output regex, two shape messages); the
  test fixtures of malformed rules. The bench drivers' `(limits (min 0) (max 100) (step
  0.5))` and a test's `(p (kind nope))` are fields and stay.
- **Cost.**
  - `tools/count_instructions.py` against main (`c5539ba`), Release, GCC 13:

    | case | main | D248 | change |
    |---|---:|---:|---:|
    | parse | 1,840,836 | 1,862,133 | +1.16% |
    | lookup | 205 | 210 | +2.44% |
    | lookup_text | 366 | 372 | +1.64% |
    | set | 634 | 636 | +0.32% |
    | call, overload, declared, message, message_loose, handle_all, frame | | | 0 |

  - The parse's cost, by callgrind over 400 parses: `finish()` about 10,600 instructions a
    parse (the sigil test per tagged child, and the boundary), the parser loop the rest
    (the test of each closed array). The first cut cost +1.43%: the placement check, which
    runs only for an array with metadata, had been inlined into the loop; made cold and out
    of line, +1.24%; testing the boundary and the child count in one branch, +1.16%. The
    prototype measured +1.01% against an older parser. D143's bar is +1.1%; the owner took
    the prototype's cost knowing it.
  - A typed read pays `values()`'s compare: five instructions on `find_float`.
  - `tools/bench_compare.py` against main, Release, 7 runs a side interleaved, pinned, with
    a niced fuzzer on the other cores; medians:
    - Typed reads pay the compare: `find_float` 9.47 → 9.86 ns (+4.1%), `find<float>` 9.48
      → 9.94 (+4.9%), `find_float("key19")` 20.6 → 21.6, `"key19"_sym` 12.0 → 13.4,
      `get<int>(Path)` of 4 segments 21.7 → 24.3, sorted `find_float` 18.2 → 19.2. Each is
      0.4 to 2.6 ns; `try_find` of an array, which reads no values, 6.40 → 6.39.
    - The parse of 4.2 MB, 31.1 → 29.8 ms (−4.4%), and the cache rows (−12% to +3%, their
      ranges overlapping) move inside this machine's noise; the instruction count (+1.16%)
      is the parse's number. `mark_visible` (−51%) and cold symbols (+25%, ranges 6 to 36
      ms on both sides) run no changed code: layout and load.
  - The core is 15,282 counted lines (15,149 before): data +129, script +4; `baker::shape`
    847 → 862. The prototype estimated +104; the two `check` warnings and the `metadata()`
    range are the rest.
- **The raw gate (D101).** 464 of 464 files parse and round-trip (the prototype: 456, the
  lone `'@'`); no raw file tags an array with an `@` word, so none reads differently.
- **Tests.** `tests/data/test_metadata.cpp`: the three-number color through `get<T>` and a
  path to its `@desc`; fields named like metadata in both orders, and fields between and
  after metadata kept out of `metadata()`; the placement error at its line and column, a
  tuple after metadata refused, a field after it accepted, a command unchecked; the lone
  `'@'`; the boundary through `sort_for_lookup`, `set()` in each direction, a layer
  restating the value, `(@step #remove)`, and the cache; the 16,383 limit, at and past;
  write-back growing a value before its metadata and inserting after it, the file
  reparsing; `check`'s two warnings, and a record with no value kept quiet. The shape
  tests: a shape describing itself with fields named `at`, `kind`, `desc` and `rule`, and
  the three located errors. The script tests: `(status 1)` as a body's first form, and an
  unknown `@` word refused.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job is, seeded with the
  corpus, the fuzz regressions and every `.dta` of the stacks and examples. The first run
  stopped after 349,913 executions on a defect of main's harness, a second `(origin "...")`
  held as data (D91), which the syntax branches had skipped; the harness's three fixes are
  the commit before this one. Resumed from its grown corpus on the same parser, it ran
  1,305,353 more executions with no failure: 1,655,266 in all. The owner set the bar for
  these adoption steps at one million executions, not spec §8's ten million. CI's lookup
  fuzzer found the one bug, in `find_sorted` (above), fixed in the commit after this
  one; the lookup fuzzer then ran 5.66 million inputs with no failure.
- **Not done here.** A bake that drops `@` children from shipped data is its own step,
  which the owner chose to follow this one. Storing and printing a shape's own description.
  Layer-markers' `(@was ...)` pin and promote's `(@note ...)` build on this rule in their
  own steps (dev/syntax-ideas.md).

## D249. Rows: a key by its path, `(/a.b.c 1)`

*The path-rows syntax idea, prototyped on `claude/fervent-cray-l1kyf0-syntax-path-rows` (its
design note is that branch's `dev/syntax-path-rows-design.md`), reviewed with the owner on
2026-10-30, who chose rows now, with the review's four edges fixed in the same change and the
sigil-free dotted form declined.*

- **The need.** A layer is a diff written as a tree: `(fighters (kestrel (moves (jab (startup
  5)))))` spends ten parentheses on one value, a miscounted bracket can land a value one level
  off and still parse, and every tool already prints the leaf as a path (`diff`'s
  `player.speed  3.5 -> 4.5`, errors' `'fighters/kestrel/health'`, D27). Agents' and live-ops
  layers are written and read in that loop.
- **The form.** A parenthesized form at a file's top level whose first atom is a bare
  `/`-led symbol of two or more bytes is a row: `(/fighters.kestrel.health 1100)` is
  `(fighters (kestrel (health 1100)))`. The key is a Path's text (D27): `.` or `/` between
  segments, a `'quoted'` segment for a name holding either, at most 16. What follows the key
  is what follows a tag: values, metadata (D248), children, `#remove` (D143).
  - **Recognised** in `Parser::symbol()`, the slot-0 test; the lexer is unchanged.
  - **Not a row:** a quoted `('/x' 1)`, a lone `/`, a `/`-led symbol in any other place. The
    printer quotes a `/`-led head, as it spells `#remove` only where the parser takes it.
  - **Located errors at the key:** an element segment (`(/a.0.b 1)`: rows name keys), an
    empty segment, a trailing separator, more than 16 segments, an unclosed quote, a segment
    that reads alone as something else (`1e5` must be quoted), a row below the top level.
- **What it builds.** The row's own array closes as any; `wrap_row` puts it in a two-node
  array a segment, in the load's arena (D64), with the row's file and line. When the file
  closes, if it held a row, `fold` joins the arrays sharing a tag in the order written, at the
  first's place, and folds the joined children in turn. No new node, flag or cache field: the
  tree is the nested one, and merge, lookup, provenance, shapes, `check`, the cache and the
  JSON documents see it.
  - **The joined array's values come first,** whichever row wrote them, then every tagged
    child in the order written: `(/a.b (@range 0 9))` and `(/a.b 5)` are `(b 5 (@range 0
    9))`, so a value never follows metadata. The prototype appended a later row's values
    after an earlier one's children, which D248's `values()` would have cut off.
  - **A file with rows holds each key once.** A value written twice, by two rows or by a row
    and a nested array, is an error at the second, at its row's key when a row wrote it; a
    removal joined with anything too. A file without rows keeps first-wins (D31).
  - **A row in a list of records.** One row in a file that repeats a tag, a file of
    `(scenario ...)` forms, makes the repeats errors. The prototype's error named the second
    record, unrelated to the row (the review's second edge). It now says why: "'scenario' is
    written twice; this file holds rows (the first at line 3), so each key is written once:
    a list of records is written without rows".
  - An `#include`d file's rows fold in that file; its nodes splice where the include stands.
  - A first form `(pack ...)` or `(origin "...")` held as data, which the reader would take
    as a declaration (D80, D91), is printed as a row, since a row never declares, when the
    top level repeats no tag. That spells the tree main's printer could not (D13), and the
    fuzz harness now skips only the repeated-tag case (`row_first_form_pack.bin`,
    `origin_repeated_tags.bin`).
- **Edit mode (D33, D128).** A key's token is split into per-segment spans, so each
  synthesized tag re-reads as its symbol. The arrays a key made are recorded as such in the
  source map: `SourceMap::row_made(a)`, one bit taken from the entry's 32-bit span count. The
  prototype marked them with `SourceSpan::macro = #row`, changing a public field's documented
  meaning (the review's first edge); `SourceSpan` is unchanged.
- **Write-back (D34, D132).**
  - A row's value is a token, replaced in place with its line's comment.
  - A key a file of rows lacks is added as a row after the last row under its deepest key
    the file has, beside its siblings (the review's third edge; the prototype appended at the
    end), or at the end when it shares none. A key a row's key made gets values, or a key
    under it, the same way: it has no brackets of its own.
  - A layer file write-back creates is rows: one line a value. A nested file stays nested.
  - `promote` carries a removal (D143): the key's array is deleted from the target, with its
    line when it stood alone, the closers that followed joining the line before. A key the
    target writes as part of rows' keys is refused, to be removed by hand. This lifts a
    refusal no test covered. A layer of rows promotes as its nested form does.
- **The tolerant read (D220):** `TextTokenKind::PathKey`, a row's key.
- **The kit (the review's fourth edge):** `diff --baker-rows` and `promote --baker-rows` (its
  dry run) print each change as a row with its old value in a comment: text a layer file
  holds. `--baker-patch` stays a unified diff of the files promote writes; the owner chose
  rows in the dry run over a separate patch-as-rows mode.
- **Not built.** The full rows printer (`WriteOptions::rows`, a base file printed as rows):
  the prototype measured base files 35% bigger as rows, and the decision was for layers.
  The stacks-agent skill still writes `agent.dta` nested.
- **Cost.**
  - `tools/count_instructions.py` against main (`cde9e14`): parse +0.91% with GCC 13
    (1,862,133 → 1,879,016), +0.42% with Clang 18 (1,767,299 → 1,774,641); lookup,
    lookup_text and set unchanged on both. Callgrind (GCC, 400 parses): `Parser::run` +7,900
    a parse (the slot-0 test and `close()`'s row flag), `open()` +880 (the flag's store), and
    `push()` +3,000, whose code did not change; a separate cold push for the row code moved
    nothing, so it was not kept. The prototype measured +0.47% with GCC on the older parser.
  - MSVC was not measured: no Windows machine or instruction counter is available to this
    session or to CI. CI builds MSVC (C++20, C++latest) and the stacks with it.
  - The core is 15,581 counted lines (15,282 before): data +299. The host kit 2,575 (+36),
    `baker::tools` 2,164 (+4).
- **The raw gate (D101).** 464 of 464 files parse and round-trip; no raw file has a `/`-led
  head.
- **Tests.** `tests/data/test_rows.cpp`: the fold, either separator, quoted segments,
  `#remove`, an empty row, a row with a nested array, values before metadata; what is not a
  row and the printer's quoting; every key error at its column and the twice-written errors;
  the list-file message; macros, conditionals, an include, `(/pack ...)` as data printed back
  as a row; edit-mode spans and `row_made`; write-back in place, beside siblings, at the end,
  into a nested file, and for a key a row made; promote's removal, and a rows layer promoting
  as its nested form; a layer's effect and `source` over three rows; a policy refusing a
  command in a row at the row's line. `tests/host/test_commands.py`: `diff --baker-rows` and
  `promote --baker-rows`. A created layer file's text, which is now rows, in
  `tests/data/test_m3b.cpp`, the ImGui harness's panel test and the config example's
  expected output.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, seeded with the
  corpus, the fuzz regressions, every `.dta` of the stacks and examples, and files of rows:
  1,000,003 executions, no failure. After 206,443 the run went on as four processes of
  198,390 on the shared corpus, because inputs whose nested macros expand into trees of tens
  of thousands of nodes cost the harness up to 400 ms each (it re-reads, caches and prints
  every tree); the cost is the harness's and main's macro expansion, not the rows'.

## D250. A review's findings: the clear fixes

*From a review of Baker made while revising the acton-review skill, measured on main at
77124a6 (GCC 13.2, Clang 18.1, x86-64). Nineteen findings. These are the defects and rules
built here; the owner chose the larger items (D251 on), and left a sorted lookup's key run,
debug-build tracking, an arena-owned read destination and a fallible allocator for later.*

- **Nine arguments allocated from the default allocator (finding 1).** An overload set and
  a declared function hold their evaluated arguments, eight on the stack and more in a
  spill, which came from `detail::default_alloc`: a 9-argument call made one allocation
  outside the Context's allocator, every call. `detail::ArgValues` holds them now, spilling
  from the Context's allocator. A test with a counting allocator calls a 9-argument
  overload set and a 9-argument declared function 1,000 times each: 2,000 default
  allocations before, 0 after, and 2,000 from the Context's allocator. The other inline
  capacities have tests one past them: a `ValueList` of 9 (`NodeBuffer`, whose default
  allocator is right, as it belongs to no owner), and a cache 256 arrays deep, past the
  loader's 256 inline frames, which already grew from the load's allocator.
- **RTTI (finding 7).** The review suggested building Baker with `-fno-rtti`. Measured
  first: a game that keeps RTTI and derives from `ObjectBase` then fails to link
  (`undefined reference to typeinfo for baker::ObjectBase`), since the typeinfo is emitted
  only where `~ObjectBase` is defined. So RTTI stays on by default, and the option
  `BAKER_RTTI=OFF`, the owner's addition, builds everything Baker builds without it
  (`-fno-rtti`, `/GR-`), for a game that has RTTI off or never derives from `ObjectBase`
  with it on. The libraries then emit no typeinfo (4 objects before) and their archives are
  5.3 KB smaller (Release, GCC 13); the review measured about 0.5 KB of code linked. The
  EASTL configuration, in the local matrix and CI, builds with it, so Baker cannot come to
  need RTTI: it builds clean and its 23 tests pass.
- **FMA contraction (finding 11).** GCC and Clang fuse a multiply and an add where the
  target has FMA (`-march=x86-64-v3`; AArch64 always), so a curve's sample, and anything
  computed from it, differed by compiler. Baker's targets build with `-ffp-contract=off`
  (`/fp:precise` on MSVC, which does not contract under it). A test pins eleven samples'
  bits over monotone, catmull-rom, extrapolated and sloped curves; compiled with
  contraction on, three of them change in their last bits.
- **`sim::number_text` followed the locale (finding 14).** It wrote `%.6g`, so under a
  comma-decimal `LC_NUMERIC`, 1.5 was "1,5" in sim's JSON and results. It writes through
  `detail::print_g` now (D136's, made visible). A test under `de_DE.UTF-8` failed before
  ("1,5") and passes after. The locale tests skipped wherever no such locale was
  installed, CI included: the Linux jobs now generate `de_DE.UTF-8`.
- **Dynamic initializers (finding 6).** `inline const Node kUnset` gave every script and
  tools file that included `internal.hpp` an initializer and an exit-time destructor: nine
  in all. It is a function, `unset_node()`, now. `VarRef::value()`'s function-local static
  zero, a guard check a call, is a constant-initialized holder that is never destroyed. A
  `Node` has a destructor, so no static of one can be free under GCC: GCC keeps one
  initializer, in `context.cpp`, registering the holder's empty destructor; Clang has none.
  Making `Node()` constexpr for it cost `Config::set` 12 instructions, so a tagged
  constructor, `Node(detail::ConstantZero)`, makes the constant instead.
- **Weak memory (finding 12).** CI was x86-64 only, where the symbol table's lock-free reads
  (D197) and `read_consistent`'s seqlock (D240) cannot fail, and TSan does not model the
  fence. baker-dev is public, so an `ubuntu-24.04-arm` job runs the whole suite, those
  tests among it. Its first run found the tweak codegen check written for x86: GCC 13 on
  AArch64 reads a `Tweak<float>` in five instructions, `adrp` and `ldr` for the address
  from the GOT, an `add` for the value's offset (its relaxed atomic load takes no immediate
  offset), `ldr w0` and `fmov s0, w0`. Still one load of the value, no branch or barrier;
  the check allows five there.
- **Doc rules (findings 3 and 13).** Read a tweak once into a local before a hot loop: an
  atomic load is never hoisted, so `v[i] *= speed` compiles to scalar `mulss`, and with
  `const float s = speed;` first to `mulps` (GCC 13 and Clang 18 at -O3, checked). And no
  fiber switch inside a Baker call, since its thread-local state may be cached across one.
  In the cookbook, and the first beside `Tweak<T>`.
- **Cost.** `tools/count_instructions.py` against 77124a6: call, message, lookup, set,
  frame and parse unchanged; overload −4 instructions (788 to 784); declared +3 (524 to
  527), the spill holder keeping its allocator.

## D251. Layer verbs: `(key #append v...)`, `(key #drop v...)`, and the `(@was v...)` pin

*The layer-markers syntax idea, prototyped on `claude/fervent-cray-l1kyf0-syntax-layer-markers`
(its design note is that branch's `dev/syntax-layer-markers-design.md`), reviewed with the
owner on 2026-10-30, who chose the verbs now, reworked as the review asked, with the pin as
at-metadata's `(@was ...)` (D248) rather than a `#was` marker in the value run. Promote's
removal was built once, with rows (D249).*

- **D138 and D142, revisited in light of D243.** Gap 36 decided that anything packages
  extend is a keyed table, with no new syntax, and D142 wrote that convention into the
  cookbook. It holds for a table whose entries have names: Wayfarer's objectives, the
  cottage's things. D243 then made a directory of mods a stack of layers anyone can add to,
  and the stacks show lists no convention keys: items, a move's cancels, a farmhouse with two
  beds, 16 of their 26 lists (the prototype's count). For those, two packages that each add an
  entry leave only the top one's, a title update that drops one entry restates and reverts
  the rest, and a list of one cannot be emptied. The cookbook now says: key what packages
  retune by name; mark what they extend in order.
- **The forms.** Each verb is a directive token, read only as a tagged array's first value
  (metadata's tags included, so `(@step #remove)` still removes a metadata child); the form
  is checked when the array closes, by `detail::verb_of`, the one rule the parser, printer,
  merge and tools share (`src/data/markers.hpp`):
  - `(key #remove)`, as D143, now with metadata after it: `(key #remove (@was 1))`.
  - `(key #append v...)` and `(key #drop v...)`: one or more operands, up to the metadata.
    An operand is any value, a tagged array among them, which is an element and not a key:
    `(things #append (lamp -2 4 0))`.
  - Anything else is a located `Directive` error whose hint is the form. A quoted verb in its
    slot is the verb, as D143's quoted `'#remove'` is; elsewhere the printer quotes it.
  - In a file of rows (D249) a key's verb rows stay apart, in order, where its other rows
    fold: `(/h.cottage.things #drop ...)` then `(/h.cottage.things #append ...)`.
  - A verb inside `(shapes ...)` is an error of the shape read: a shape is declared whole, and
    each layer's shapes are read alone (D145), so a composed one would pass the one-way rule.
- **The merge.** A verb row applies to the value run below in place of the Overwrite rule:
  `#append` inserts its operands after the values and before the run's metadata; `#drop`
  erases, per operand, the first value `structurally_equal` to it. The row's own metadata then
  merges key by key. A key the layers below lack is made from an `#append`'s operands, and a
  `#drop` of it adds nothing (`without_markers`, which shares a subtree it does not change).
  FillMissing (`#merge`) skips verb rows, as it skips `#remove`. No merged tree holds a verb.
- **The flag, set where a verb or pin is made.** D143's `kHasRemoval` is `kHasMarker`: set by
  `finish()` when slot 1 holds a verb's symbol (the test D143 made for `#remove`, now three
  identity compares when slot 1 is a symbol) or a child is tagged `@was`, and by `set()` when
  it writes either, so an overlay a tool builds with `make` and `set` composes (the review's
  invariant hole). No scan anywhere else: the prototype's scan in `make_from` cost a
  marker-free check +2.19% and is gone.
- **The pin, as metadata.** `(reaction 26 (@was 30))` names the value below the layer when
  the row was written. It is metadata, so `values()` and every reader read past it, the
  merged tree keeps it (a pinned row is shared into the merge as any row is, where the
  prototype's `#was` made the merge rebuild each one: +15% on a pinned check), and `@was` is
  one of the words `check` knows. A layer's leaves leave it out, so promote never writes a
  pin into its target.
  - `check_layer` and `check_layer_text` warn at a row whose pin is not the stack's value:
    "'cpu.easy.reaction' was 30 when this row was written; the stack has 32" (a refusal
    under `warnings_refuse`), and `LayerEffectEntry::stale` marks it.
  - A layer pushed without a policy sends the same warnings to the handler, after one merge
    of the layers below it, only when its root holds a verb or pin. A reload does not.
  - `write_back_to(path, layer, true)` writes `(@was v...)`, the stack's value below the
    layer, after the row's values or over the pin it has; `write_back` keeps a row's pin.
- **The tools.**
  - A composing row supplies no value: `supplier()` and `source()` skip it, and
    `write_back`, `write_back_to` and `promote` refuse a path a layer at or above their
    target composes, located at that row: "'.../cancels' is composed by layer 'agent':
    (cancels #append palm); write the layer below it, or promote the layer".
  - `LayerEffectEntry::op` names the verb; `DiffEntry::op_a`/`op_b`; `explain`'s new
    standing `Composes`, with `op`, for the row and for an element of the list it composes.
    The console's `config.effect`, `config.explain` and `config.diff` carry `(op ...)`,
    `(stale 1)` and `(op_a ...)`/`(op_b ...)` in their values; the envelope is unchanged, so
    the reply version is not bumped.
  - `check` warns at an `#append` operand the value already holds ("'items' already has a;
    #append adds another": an agent layer left in place after its promotion, the tool
    author's idempotence finding) and at a `#drop` operand it lacks ("'items' has no z to
    drop"), comparing against the whole run below, keyed tuples included.
  - The policy reads operands: `scalars_only` refuses a tuple operand, `existing_only` a
    verb on a key the stack lacks.
  - `promote` writes the list a verb makes, deletes a removed key with its line and its
    comment (`plan_removal`, D249, now also taking a trailing `;` comment), skips a `#drop`
    of a key the stack lacks, and refuses a verb that moves keyed tuples.
  - The kit: `diff` prints `loot  (coin gem) -> #append ruby` and `stale`; `--baker-rows`
    spells a verb in its slot with the row's metadata; `promote --baker-patch` starts with a
    `# path: note` line for each row's `(@note ...)`, which `git apply` skips.
- **Costs.** Instructions per operation (`tools/count_instructions.py --base 77124a6`, cachegrind,
  Release; five cases new to `tools/count`, which runs the working tree's driver on both
  sides: a 2,000-item table and an overlay of 400 of its prices, plain or with every row
  pinned `(@was v)`, merged with `baker::merge` or checked with `Config::check_layer`; and 400
  `(tags #append d)` rows, which the base cannot read):

  | Case | GCC 13: main | this | change | Clang 18: main | this | change |
  |---|---:|---:|---:|---:|---:|---:|
  | `parse`, 16 KB, no verb | 1,879,018 | 1,886,372 | +0.39% | 1,774,641 | 1,776,079 | +0.08% |
  | `lookup` | 208 | 208 | 0 | 180 | 180 | 0 |
  | `set` | 642 | 644 | +0.31% | 592 | 602 | +1.69% |
  | `merge`, 400 plain rows | 1,206,473 | 1,202,489 | −0.33% | 1,157,034 | 1,176,286 | +1.66% |
  | `merge_pinned` | 1,272,964 | 1,340,661 | +5.32% | 1,220,734 | 1,252,802 | +2.63% |
  | `merge_append` | — | 1,624,667 | | — | 1,500,013 | |
  | `check`, 400 plain rows | 3,786,598 | 3,834,250 | +1.26% | 3,520,605 | 3,571,680 | +1.45% |
  | `check_pinned` | 5,423,651 | 4,420,784 | −18.49% | 4,987,883 | 4,039,317 | −19.02% |

  - **Parsing.** The first version tested slot 1 of every array in `finish()` (three
    identity compares with a function-local static's guard) and the pin among every child:
    +0.99% on GCC. The parser now passes what it knows (`make_array`'s `verb`), the test of an
    array built elsewhere is out of line behind one type test, and a pin is looked for only
    in an array with metadata: +0.39%. The verb directive's name is compared as a literal.
  - **A check of a layer without verbs** costs +1.26% (GCC). Callgrind on both sides: `verb_of`
    was not inlined at first, so each of its flag tests was a call; it is now the flag test
    inline and the form check out of line (`verb_in`), and `row_warnings` and `stale` run only
    for a row whose flag is set (from +2.48%). What remains is in `collect_leaves`' string
    copies and symbol interning's `memcmp`, the same calls as on main costing more
    instructions: GCC's inlining of the larger function, not new work.
  - **A pinned layer** checks 18–19% cheaper than main reading the same text: main took each
    `(@was ...)` as a leaf of its own (`shop.item0.price.@was`), with its path parsed, interned
    and allocated, where a layer's leaves now leave pins out (callgrind: `collect_leaves`,
    `Path::parse`, `Symbol` and malloc −11.8M over 20 checks, `verb_in` and `stale` +3.5M).
    Merging one costs +2.6% to +5.3%, the out-of-line pin test on each rebuilt row. The
    prototype's `#was` cost a pinned check +15.3%.
  - **Clang's plain merge**, +1.66% where GCC's is −0.33%, is the verb test in the merge's
    loop over a source's children, one flag test a child; it was not taken apart further.
  - MSVC's counts are not taken: no Windows machine here, and CI runs no counter (D249).
- **Lines.** The core is 15,844 counted lines (15,582 before): `baker::data` +262. The host
  kit 2,609 (+34), `baker::tools` 2,195 (+31), `baker::shape` 880 (+18).
- **Tests.** `tests/data/test_layer_verbs.cpp`: the forms and their errors, a quoted verb, the
  flag from `make_from` and `set()`; `#append` and `#drop` in the merge, beside metadata, on a
  missing key, inside an operand; `#merge` and the cache; verbs in rows; two packages in stack
  order with placement and removal; the check's stale pins, verb warnings and push-time
  warnings; the policy; write-back's refusal and pins; promote's removal, composed lists, and
  refusals. `tests/tools/test_layers.cpp`: effect, diff and explain. The kit's
  `test_commands.py`: diff, rows and the patch's notes. The shape tests: a verb in a shape.
  Fuzz regressions `quoted_layer_verbs.bin` and `verb_rows.bin`; the harness skips a verb's
  token as it skips `#remove`'s.
- **Raw gate.** 464/464 files, 0 round-trip failures.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, seeded with D249's
  corpus, the fuzz regressions and files of verbs, pins and verb rows, toward the 1 million
  executions of each adoption step: 1,000,003 executions, with no crash, leak or
  sanitizer report, and a corpus of 13,450 inputs at the end.
- **The formatter.** `baker_format` read a verb as a directive, which keeps one argument on
  its line, so `(items #append rope\n torch)` kept `torch` on a line of its own; a verb is now
  a value, laid out with the operands after it (`test_format.cpp`).
- **Not done.** `#scale`, `#add` and `#prepend` are not built (the review held them), nor
  several verbs in one row. A reload does not repeat the push-time pin warnings. The stacks'
  agent skill still asks for a `;` comment; it can move to `(@note ...)` and `(@was ...)` in
  its own step.
## D252. A fatal error goes to the host's handler, with the script stack

*From the review of D250 (finding 18); the owner chose to build it.* Ten `std::abort()`
sites in `src/` had no hook: an engine routes fatal errors to its crash reporter, with the
script stack, and Baker's only replaceable handler was the symbol collision's (D247).

- **The API** (`<baker/error.hpp>`): `set_fatal_handler(fn)`, a function pointer taking the
  message, returning the one it replaces; null restores the default, which writes to
  stderr. The handler must not return; Baker aborts if it does. Every abort site calls
  `detail::fatal(what, more)` now: an allocator returning null (with the size asked), an
  array or a string past 4 GB, an alignment past the default allocator's, EASTL asking for
  an offset, a coroutine's unhandled exception, reading the value of an `Expected` that
  holds an error (with the error, where Baker's own `Expected` is used: C++20), and the
  collision's default handler.
- **The script stack.** The data library cannot see script, so it holds a function pointer,
  `detail::set_fatal_stack`, which each Context's constructor sets to `script_backtrace`, as
  it sets the data library's evaluator: no static initializer. While a call runs, the
  message carries the stack, innermost first, in the form errors already use.
- **No allocation.** The message is built in a 4 KB buffer on the stack and cut there,
  since what failed may be the allocator.
- **Cost.** `fatal` is marked cold, as glibc marks `std::abort`: without it,
  `Arena::make_array`'s size check compiled differently and parse took 885 more
  instructions a parse. With it, `tools/count_instructions.py` against D250: parse +16 a
  parse (0.001%), lookup, set, call, overload, declared, message and frame unchanged. The
  allocation failure's formatting is in its own cold function.
- **Tests,** each in a forked child (POSIX): a handler that reports and ends the process,
  with the message exact; a failure inside a script function, carrying `{exhaust}` then
  `{spawn_wave}`; a handler that returns, and the process still aborts; no handler, the
  message on stderr; reading an `Expected`'s error, in C++20 builds.

## D253. A cap on the names a read adds

*From the review of D250 (finding 17); the owner chose to build it, with a default of
1,048,576.* Symbols are never freed. A host that reads text it does not control all session
(live overlays, mods, a console) grows the table with every unique ID written as a symbol,
and no limit stopped it.

- **The API.** `ParseLimits::max_new_symbols`, per top-level read like `max_nodes`: the
  names it interns that the table did not hold. Past it the read fails with
  `ErrorCode::Limit`, "more than N new names (ParseLimits::max_new_symbols)", located at the
  line. The names interned up to then stay, so a read adds at most N plus one token's
  names. Includes count into their reader's total; a cache load is not counted, as caches
  come only from the game's own packages (D142). Every build counts, shipping included.
- **Counting.** The table already knows when a name is new: it takes the lock to add it.
  A thread-local pointer, set for the read, receives the count there. Nothing on the
  lock-free path changes.
- **No check of its own.** A first version compared the count after each symbol, variable
  and directive token: parse +1.83% in instructions. Now, past the limit, the table sets
  the read's node count to its limit, so `push`'s node check, made for every node anyway,
  fails next and reports the names instead; the end of each file checks once more, for a
  directive's last name. `tools/count_instructions.py` against D252: parse +34 a parse
  (0.002%, the scope that sets the counter), lookup_text unchanged.
- **Default.** 1,048,576 new names a read: far above what the game's own data interns, so
  only a host's untrusted reads lower it. The cookbook says to.
- **Test** (`test_preprocessor.cpp`): five new names under a cap of eight; the same text
  again under a cap of zero, since nothing is new; twenty refused with the message and
  line; an include, a macro name and a variable counting into one total.

## D254. `<baker/fwd.hpp>`, declarations alone

*From the review of D250 (finding 9); the owner chose to build it.* Every public header
costs a translation unit 0.4 to 0.6 s with Clang 18, most of it `<string_view>` and
`<span>`, so a game header that only names `Config` or `Context` pays it in every file that
includes it.

- **The header** declares the types a game's headers name: data (`Symbol`, `Node`,
  `Array`, `Path`, `Error`, `ErrorCode`, `Type`, `Ref`, `List`, `Callback`, `Convert`,
  `LoadSession`, `ParseLimits`, `Config` and its options, `Tweak`, `TweakBase`,
  `TweakRegistry`, `Curve`, `Project`, ...), script (`Context`, `Args`,
  `FuncRef`, `ObjectBase`, `Object`, `MethodRef`, `Task`, `Scheduler`) and `shape::Set`.
  It includes `<cstdint>` alone, for the enums' underlying types; `check_headers.py`
  holds it to that.
- **`Object`'s default argument** (`Base = ObjectBase`) moves to `fwd.hpp`, since a
  default may be given once; `object.hpp` includes it.
- **Kept honest.** A header-alone unit includes `fwd.hpp` and then every public header: a
  declaration that disagrees with its definition fails to compile (a template declared
  as a class: checked), and under Clang `-Wmismatched-tags` catches a class declared a
  struct (checked), which MSVC's ABI would mangle differently.
- **Measured** (Clang 18, `-fsyntax-only`, five runs): an empty unit 0.022 s; `fwd.hpp`
  0.033 s and 422 preprocessed lines; `config.hpp` 0.545 s and 36,086 lines;
  `script.hpp` 0.404 s and 36,222 lines.

## D255. A binding's registration out of line

*From the review of D250 (finding 8); the owner chose to build it.* Each `ctx.func` and
`Binder::method` call site inlined the whole registration: boxing the callable in the
Context's allocator (a templated `Shared::Box`, with its own destroy function), counting
the arguments over the parameter table, and building and moving an `Overload`. It runs
once per binding, and it was about 400 of the 900 bytes a binding cost.

- **Now** the call site builds a `NativeDesc` of constants (the thunk, the parameter
  table, the result's name) and an `ErasedCallable` (the callable's address, size and
  alignment, and two function pointers: construct it from there, by copy or by move as
  the call was given it, and destroy it), and calls `Context::add_native` or
  `add_native_method`, out of line. `Shared::make_erased` boxes the callable after a
  header at its alignment; `make_native` counts the arguments. `make_overload` is gone.
- **A stateless callable is not kept.** A lambda with no captures is empty, trivially
  copyable and default-constructible, so `invoke` uses a `static constexpr` one instead of
  reading the box, and the Context allocates nothing for it: one allocation fewer per
  binding, for most of them.
- **Measured** (GCC 13, a unit of N bindings of four kinds, N = 40 against 160, three
  compiles each; a script in the session, not checked in):

  | | before | after |
  |---|---:|---:|
  | code per binding, -O2 | 902 B | 463 B |
  | compile time per binding, -O2 | 31 ms | 16 ms |
  | code per binding, -O0 | 1,834 B | 1,129 B |
  | compile time per binding, -O0 | 9 ms | 6 ms |

  One registration's function: a stateless lambda 392 to 207 bytes, a capturing one 408
  to 271. What remains per binding is mostly the thunk, the call itself.
- **The calls are unchanged.** `tools/count_instructions.py` against D254: call, overload,
  declared, message, frame and set the same to the instruction.
- **Test** (`test_binding.cpp`): an lvalue callable is copied and a temporary moved (a
  counter of live copies), a move-only lambda binds, the Context destroys what it kept,
  and a stateless lambda costs one allocation fewer than a capturing one.

## D256. A shipping build keeps no tweak tool text

*From the review of D250 (finding 5); the owner chose to build it.* A `Tweak` copied its
112-byte `TweakMeta` into itself in every build, so a shipping `Tweak<float>` was 184 bytes
with its value at offset 180, and `strings` on a shipping object found every `desc` and
`group` written: text for tools, and sometimes text a team would not publish.

- **Now** `TweakBase` keeps a `detail::KeptTweakMeta`: `TweakMeta` itself, or under
  `BAKER_SHIPPING` a `ShippedTweakMeta` of what decides the value (`range`, `one_of`,
  `choices`, `dev_only`), with `step`, `desc`, `kind` and `group` as empty static members,
  so `tweak.cpp` reads it the same way. The conversion is inline where the Tweak is made,
  so the optimizer drops the text with the copy that no longer happens. The data's
  metadata still applies in shipping.
- **`code_meta()` is gone;** its one reader wanted `dev_only()`, which replaces it.
- **Measured** (GCC 13, -O2): a shipping `Tweak<float>` is 128 bytes (`TweakBase` 120),
  from 184 (176); development builds are unchanged. Of a tweak's three tool-text literals, a
  shipping unit's assembly held 3 and now holds none.
- **Kept honest.** `baker_tweak_shipping_text` compiles `tests/codegen/tweak_text.cpp` at
  -O2 with and without `BAKER_SHIPPING` and counts the literals: all three in development,
  none shipped (it failed against D255's header: 3). An unoptimized build still emits the
  literals the source writes; the claim is for optimized ones. The tests of `step()` and
  `desc()` expect the code's text only outside shipping.

## D257. An execution budget: a step a call

*From the review of D250 (finding 4); the owner chose to build it, failing or asking a
hook when it runs out.* The depth limit and the stack budget bound recursion, not work: a
doubly recursive `{func}` from a mod or a live overlay stays shallow and can hang a frame.

- **The API** (`Context`): `set_step_budget(n)`, `steps_left()`, and `set_step_hook(fn,
  user)`, where `fn(user, ctx)` returns the steps it grants. `kUnlimitedSteps`
  (`UINT64_MAX`) is the default. At 0 the hook is asked; 0 from it, or no hook, fails the
  call that ran out with `ErrorCode::Limit`, "the step budget ran out", located and with
  the script stack, unwinding as any error does. The count stays 0, so the scripts after
  it fail too until the host sets it again.
- **What a step is.** Every call through `call_body`: a native or script function, a
  built-in such as `if` or `+`, or a message sent from script. Script has no loop
  construct, so iteration is recursion or a task's tick, and both are calls; the
  "back-edge" check the finding describes is this one. A message sent from C++
  (`handle`) is not script and spends nothing. The count is exact, so the same script
  spends the same on every run: what a headless simulation or a replay needs, and what a
  wall clock is not.
- **A hook, not a timer.** A host that wants a time limit grants, say, 10,000 steps a time
  and checks the clock in the hook; a sampling profiler reads `top_frame()` there. The
  hook is cold and out of line.
- **Cost.** `steps-- == 0` and a cold branch: GCC 13 emits a load, a subtract, a store, a
  test and the branch (`__builtin_sub_overflow` gave the same, so the plain form stays).
  `tools/count_instructions.py` against D256: call 307 to 312 (+5), overload 784 to 789,
  declared 527 to 532, message, frame and lookup unchanged. `tools/bench_compare.py
  --bench call`, five runs a side: `{add 1 2}` 32.3 to 32.1 ns, `{add1 1}` 73.8 to
  74.8 ns, nested 66.4 to 66.6 ns, all within noise. `handle_all` over 64 objects moved
  366.6 to 421.0 ns (+15%) in both runs, but it never reaches `call_body`, and its count
  is 4,772 instructions on both sides: code layout in the benchmark binary.
- **Test** (`test_eval.cpp`): `{fib 10}` spends the same twice, a native call spends one,
  `{fib 30}` under 1,000 steps fails with the message and leaves 0, a later call fails
  until the budget is reset, and a hook granting 100 steps three times lets `{fib 8}`
  finish and then ends `{fib 20}`, asked once more than it granted.

## D258. Every allocation names its kind

*From the review of D250 (finding 19); the owner chose an argument to the allocator.* A host
could give each Config and Context its own allocator, but could not tell what Baker's bytes
were for inside one, nor what the default allocator's were, so it could not hold Baker to
budgets per kind as engines do.

- **The API** (`<baker/allocator.hpp>`): `enum class MemoryKind` (`Other`, `Symbols`,
  `Trees`, `Config`, `Script`, `Tasks`, `Tweaks`, `Errors`, `Tools`), `kMemoryKinds`, and
  `memory_kind_name`. `Allocator::alloc` and `free` take the kind as a fourth argument;
  `Allocator` gains a `kind` member, and `with_kind(a, kind)` tags a copy.
  `default_allocator(kind)` is the default's copy for a kind, stable for the program's
  life; `default_allocator()` is `Other`. Breaking: every host allocator adds the argument.
- **Tagging at the owners.** Each owner already kept a copy of the allocator it was given
  (D61), and every container it holds points at that copy, so tagging the copy tags them
  all, and `deallocate` and `destroy` pass the same kind back. A Config, its snapshots,
  its LayerChecker, a SourceMap and a default LoadSession tag `Config`; an arena and solo
  arrays and strings `Trees`; a Context `Script`, and its Schedulers keep their own copy
  tagged `Tasks` (it was a reference to the Context's); the symbol table `Symbols`; error
  records `Errors`; a tweak's extra state `Tweaks`; shapes `Config`; `baker::tools` and
  `baker::host` `Tools`. Each owner's own record is created and destroyed with the same
  tagged copy. What has no owner (Callbacks, Lists, results) stays `Other`.
- **A fix on the way.** `~ConfigSnapshot` destroyed its state with an allocator read from
  the state it was destroying; it copies the allocator first now, as the others did.
- **Test** (`baker_alloc_tests`): an allocator that tallies live bytes per kind and records
  each pointer's kind. A Config pushing a layer and a Context with a native, a script
  function and a task allocate `Config`, `Trees`, `Script` and `Tasks`, nothing `Other`;
  every free names its allocation's kind; every kind is back to 0 bytes after.
- **Cost.** The kind is one more argument on allocation paths, which calls and lookups do
  not take. `tools/count_instructions.py` against D257: call, overload, declared and
  lookup unchanged, frame +2, set 652 to 655, parse +0.51% (1,886,423 to 1,896,063),
  merge +1.67%. Parse's change was not the kind's own: callgrind put it in GCC's inlining,
  which stopped inlining `vector<Node>::resize`'s erase into `Parser::run` and inlined
  `string_view::find` instead. With `resize` as written, `tools/bench_compare.py --bench
  parse` measured +4.6% (3 runs) and +5.8% (7 runs, ranges overlapping); the parser's
  `truncate` now pops instead (it only shrinks), and parse measured 30.5 to 30.6 ms
  (+0.4%, 7 runs). Layers, 3 runs: `read_string` +3.1%, `push_layer_text` +2.3%, the
  policy rows within 1%.

## D259. `BAKER_STEP_BUDGET`: the step count can be compiled out

*The owner's call, after D257:* a game that knows it runs no script it did not write should
be able to drop the budget's cost, as `BAKER_RTTI` lets a game drop RTTI (D250).

- **The option.** `BAKER_STEP_BUDGET`, on by default. Off, the libraries and their users
  see `BAKER_STEP_BUDGET=0`, `baker::kStepBudget` is false, and `call_body`'s check is
  under `if constexpr`. `set_step_budget` and `set_step_hook` stay, so a host compiles
  either way; they do nothing, and `steps_left()` is `kUnlimitedSteps`.
- **Measured** (`tools/count`, GCC 13 Release): call 312 on, 307 off; overload 789 on, 784
  off. Off is D256's count to the instruction.
- **Tested** both ways: the budget test checks, under `!kStepBudget`, that a budget of 10
  stops nothing and `steps_left()` stays unlimited. The local matrix's and CI's plain
  refcounts configuration builds with it off, as a game that wants every instruction
  would.


## D260. Shapes count a list, name a shape that governs nothing, and stay out of received data; `#` opens a directive only before a letter

*The first half of the hash-declarations idea, prototyped on
`claude/fervent-cray-l1kyf0-syntax-hash-declarations` (its design note is that branch's
`dev/syntax-hash-declarations-design.md`), reviewed with the owner on 2026-10-30, who chose
the parts that need no new syntax first, then the directives with the tools that see them.*

- **A list's count.** `(list T N)` holds exactly N values and `(list T N M)` N to M, for any
  element type, a key's included: `(pos (list float 3))`, `(spares (list (key_of weapons) 0
  1))`. Any other count is a located `Range` error at the field ("'pos' holds 2 values, not
  3"), checked before the elements; a malformed count is an error of the declaration. A
  softer pack that widens the count loosens the field (D145): the harder count holds, with
  D145's warning. `Field::min_count` and `max_count` hold it, and `baker.shapes` gains `count`
  (`[min, max]`, or `null`), version 1.5. Text that wrote `(list T)` reads as before; `(list T
  N)` was an error before.
- **A shape that governs nothing.** `shape::unused(tree, shapes, report)` warns of each shape
  that governed no array, located at its declaration: D108's silent wrong depth, `(@at
  fighters moves)` for `(@at fighters * moves)`, now reads "shape 'move' governs nothing: no
  array is a child of fighters/moves". It runs the checker with a vector of the shapes that
  governed an instance (one test of a null pointer for each instance when it does not), so
  `check()` and the validator are unchanged. The kit's `check` runs it, as a shape warning,
  which passes. The validator does not, since a stack may lack some content for now. Over the
  seven stacks' data it says nothing.
- **Shapes in received data.** Under `data_only` or `scalars_only`, a candidate layer whose top
  level holds `(shapes ...)` is refused, located at it: "(shapes ...) declares shapes; the
  layer may change data only". The prototype found the hole: an overlay could send
  `(shapes (item (price int (@range 0 99999))))` beside `(shop (sword (price 5000)))`, and the
  policy, seeing scalars retuned, let the overlay widen the range its own value is checked
  against. `existing_only` and `allow` are unchanged.
- **`#` before a letter.** `#` opens a directive only before an ASCII letter
  (`detail::is_directive`, which the lexer and `is_bare_symbol` share): a lone `#`, `#1`,
  `#00aa00` and `#-` are symbols, which the printer now writes bare where it quoted a lone
  `#` (D101's mismatch, closed). `#x1` is still a directive, an unknown one, and a symbol so
  spelled prints quoted. Text that read before reads the same, except a `#`-led token not
  followed by a letter, which was an unknown directive's error.
- **Costs.** `tools/count_instructions.py --base e318731` (GCC 13, Release): `parse`
  1,886,372 → 1,886,372 (0), `lookup` 208 → 208, `check` 3,834,250 → 3,832,628 (−0.04%). A
  shape check adds one compare a list field; it was not counted, since `tools/count` has no
  shape case.
- **Lines.** The core is 15,878 counted lines (15,844 before): `baker::data` +34. `baker::shape`
  941 (+61), the host kit 2,610 (+1).
- **Tests.** The shape tests: counts checked, malformed, as JSON, and widened by a softer pack;
  a keyed shape one level off and a shape whose tag nothing carries, named. The kit's `check`:
  a shape at a place the data lacks is a warning. `test_received_layers.cpp`: the overlay's
  shapes refused under each data rule, admitted under `existing_only`. `test_preprocessor.cpp`:
  `#` tokens read and print back as written. Fuzz regression `hash_symbols.bin`; the
  dictionary gains `#0` and `#-`.
- **Raw gate.** 464/464 files, 0 round-trip failures.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, seeded with D251's
  corpus and the fuzz regressions, toward the 1 million executions of each adoption step:
  1,000,000 executions in runs each resumed from the last one's corpus, with no crash, leak
  or sanitizer report, and a corpus of 17,509 inputs at the end.

- **Fuzzing.** libFuzzer under ASan and UBSan, toward the 1 million executions of each
  adoption step; the run's total follows.

## D261. A file declares with `#pack`, `#origin` and `#shape`: the forms that declared by position are data

*The second half of the hash-declarations idea (D260 took the first), prototyped on
`claude/fervent-cray-l1kyf0-syntax-hash-declarations` behind a switch, reviewed with the
owner on 2026-10-30, who chose the three directives with the tools that see them, `#define
NAME (body)` kept with a nudge toward `[NAME ...]`, and the at-the-table `#shape` deferred.*

- **The need.** A file told the reader what it is through forms that look like data: a first
  form `(pack ...)` (D82), `(origin "..." ...)` when first, or first after the pack, and its
  first value a string (D91), and a top-level `(shapes ...)` that stayed in the tree and merged
  as data (D84). The parser and the shape library recognised them by position and type, so a
  second `(pack ...)`, or one after an `#include`, became data silently, `(origin 0 0 0)` stayed
  data only by a type test, and a layer's `(shapes ...)` was data a policy could not tell from
  a value (D260). The printer had to spell a data first form `(pack ...)` as a row so that it
  read back as data (D249), and the fuzz harness skipped a data `(origin "...")` first form.
- **The directives.** `#pack (NAME (level L) ...)`, `#origin ("source" (tool T))` and
  `#shape (NAME ...)` each take one form, at a file's top level, anywhere there; the form is
  read as an array in the load's arena (D64), its macros expanded, and recorded in the session,
  never in the tree. A pack and an origin once a file; any number of shapes. Each is a located
  `Directive` error otherwise: below the top level, a second pack or origin, no form, an origin
  whose first value is not a string, a shape with no name. A declaration counts only in the
  `#ifdef` branch read.
  - **A pack is its whole file's.** What a file defines above its `#pack` is the pack's, and
    the macros it used above `#pack` are held to the one-way rule when the `#pack` is read,
    since a position-free declaration would otherwise make the order a trap (D82).
  - **`LoadSession::shapes()`** lists each `ShapeDecl`: the form, its file and line, and the
    root of the read that declared it (a layer's file), so shapes are read per layer.
- **The forms that declared by position are data.** `(pack ...)`, `(origin "...")` and
  `(shapes ...)` are ordinary arrays wherever written. The printer writes them as they are:
  D249's first-form row is gone, and so is the fuzz harness's skip of a data origin. A layer
  check warns of each, once per layer, at the form: "(pack ...) is data; a file declares its
  pack with #pack (NAME (level L) ...)", and the same for an origin and for shapes.
- **`#define NAME (body)`** still defines a macro; the read warns, at the name, "#define RED
  (...) is the older macro form; write [RED ...]". The migrator rewrites it.
- **The shape library** reads declarations from the session: `Set::add(session, report,
  root)` replaces `add(tree, report, packs)`, and with `root` reads one layer's. The validator,
  the rules validator, the kit's `check` and `reference`, and the ImGui harness's panel read
  each enabled layer's shapes with the stack's packs (D145); the kit's `check` read the
  merged root without packs before, which the review found could disagree with `reference`.
  The script `check` walks the session's `#shape` forms with the trees, so a rule's calls are
  still demand.
- **Received layers.** Under `data_only` or `scalars_only`, a candidate's `#shape` is refused,
  located at it: "#shape 'item' declares a shape; the layer may change data only". This
  replaces D260's refusal of `(shapes ...)`, which is now data that declares nothing. `#pack`
  and `#origin` are admitted: a published overlay declares itself with them (D162).
- **The binary cache, version 8.** The load's meta tree gains `(shapes (file line root FORM)
  ...)`, replayed into the session; a version 7 cache is refused, and its text read.
- **The tools see declarations.** Shapes leaving the tree would have left `layer_effect`,
  `diff` and `explain`, so an agent's layer could loosen a shape and no tool say so (the
  review's tool author). `LayerEffectEntry::declares` and `DiffEntry::declares` name the
  directive of an entry that is a declaration: its `path` is the shape's or pack's name, or the
  file an origin describes, its `value` the form, and `below` the same declaration in the
  nearest enabled layer under it. `layer_effect`, a layer check's effect, and `diff` list them
  after the values. `explain` takes `#shape.NAME` and `#shape.NAME.FIELD`, listing each layer
  that declares it, every enabled one `Wins`, since a shape's declarations combine. The
  console's replies carry `(declares ...)`; the kit's `diff` prints `#shape unit  ... -> (unit
  ...)`, and `--baker-rows` writes a declaration as itself.
- **The tolerant read** marks a declaration's form: `TextBracket::declares` is the index of its
  directive's token, so an editor's outline can show `#shape unit` (the review's finding that a
  bracket tree would show it as data).
- **The formatter** needed no change: a directive keeps its one argument on its line, and
  `#shape (unit` lays out as a top-level form after it.
- **Migration.** `tools/migrate_declarations.cpp` (`baker_migrate_declarations`) rewrites the
  four forms through `read_structure`: a first `(pack NAME ...)` to `#pack (NAME ...)`;
  `(origin "source" ...)`, first or after the pack, to `#origin ("source" ...)`; a top-level
  `(shapes (a ...) (b ...))` to a `#shape` a shape, each on its own line with its lines moved
  left (in C++ literals, beside each other); and a top-level `#define NAME (body)` to `[NAME
  body]`. It reads `.dta` files, C++ string literals (`--cpp`) and Markdown (`--md`), with the
  run readers it now shares with `baker_migrate_metadata` (`tools/migrate_runs.hpp`). A
  second run changes nothing.
  - **The repository.** One commit carries the core, the migrator, and the migrator's run
    over the repository, since the new reader takes the old forms as data and the old one
    cannot read the new. Over the tests and examples it rewrote 73 packs, 14 origins, 83
    shapes and 19 macros in 28 files; over the stacks' seven files 6 packs, 1 origin and 22
    shapes; over the Markdown 6 packs, 2 origins, 9 shapes and 1 macro. The tests whose point
    is an old form (the formatter's `#define`, the positional forms as data) were kept by
    hand, and so was the cookbook's live-ops overlay, whose pack follows another file's in
    one block. The Ledger's exporter writes `#origin`, and `docs/language.md`, the cookbook
    and spec §1 describe the directives.
- **For the next release's changelog** (written at the release, dev/releasing.md): "`#pack`,
  `#origin` and `#shape` declare a file's pack, origin and shapes; `(pack ...)`, `(origin
  ...)` and `(shapes ...)` are data. Run `baker_migrate_declarations --write` over your data.
  A live-ops publisher switches its overlays to `#pack`/`#origin` before the game takes this
  release: an overlay still in the old form reads as data, and a game whose policy has
  `warnings_refuse` refuses it." The editor note is in the session's scratchpad for the owner.
- **Costs.** `tools/count_instructions.py` against D260's commit, instructions per operation:

  | case | GCC before | GCC after | change | Clang before | Clang after | change |
  |---|---:|---:|---:|---:|---:|---:|
  | parse | 1,886,372 | 1,894,667 | +0.44% | 1,776,079 | 1,767,425 | −0.49% |
  | set | 644 | 652 | +1.24% | 602 | 610 | +1.33% |
  | check | 3,832,628 | 3,840,988 | +0.22% | 3,563,650 | 3,561,579 | −0.06% |
  | check_pinned | 4,431,994 | 4,433,151 | +0.03% | 4,044,119 | 4,048,085 | +0.10% |

  The other twelve cases are unchanged on both compilers. Parse moves either way by under
  half a percent: the directive dispatch gained three names, and the reader no longer tests
  a file's first forms for a pack or an origin. `set`'s 8 instructions are all in glibc's
  `memcmp`: under callgrind, the same 4,006 calls from the same caller, each 8 instructions
  dearer (GCC: 77,179 to 109,190 over the run), with every Baker function's count unchanged.
  The AVX2 `memcmp` branches on its operands' addresses, so the likely cause is the same
  strings at other heap addresses (the session holds a shapes list now); no work was added.
- **Lines.** The library gains 416 lines and loses 136, in 20 files; the migrator and the run
  readers it now shares with `baker_migrate_metadata`, 498 and 183; the tests, 473 and 260.
- **Tests.** `tests/data/test_declarations.cpp`: the three directives recorded and out of the
  tree, macros and conditionals in a form; the old forms as data, printed back, and the
  check's three warnings; each placement error; a pack's whole file, the one-way rule for a
  use above `#pack`; `#define (body)`'s warning; a cache's `#shape`. The shape, rules, layer
  tools, received-layer and kit tests read `#shape` through a session; `test_layers.cpp`
  lists declarations in effect, diff and explain; `test_structure.cpp` marks a form. Fuzz
  regression `declarations.bin`; the dictionary gains the three directives.
- **Raw gate.** 464/464 files, 0 round-trip failures.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, seeded with D260's
  corpus and the fuzz regressions, toward the 1 million executions of each adoption step:
  1,000,000 executions in runs each resumed from the last one's corpus, with no crash, leak
  or sanitizer report, and a corpus of 18,695 inputs at the end. The first run stopped at
  once: the dictionary's `#origin` entry escaped its own closing quote, which libFuzzer
  refuses, so CI's fuzz job would have failed too; it reads `"#origin (\""` now.
- **Not done.** The at-the-table `#shape` (deferred by the owner). A `#pack` or `#origin` in a
  layer's `layer_effect` has no line, since `Pack` and `Origin` keep none.

## D262. Braces written infix, `{0.3 <= $value <= 0.7}`, and the operators as a vocabulary

*The curly-infix idea, prototyped on `claude/fervent-cray-l1kyf0-syntax-curly-infix` (its
design note is that branch's `dev/syntax-curly-infix-design.md`), reviewed with the owner on
2026-10-30, who chose the vocabulary and the infix reader for everyone, without the ternary
and without `&&`, `||` and `!`.*

- **The need.** Script was wordier than the data around it: a band was
  `{and {>= $value 0.3} {<= $value 0.7}}`, two calls and three braces, in every objective of
  every stack, and the people who write objectives read arithmetic infix.
- **The vocabulary.**
  - `+`, `-` and `*` fold left over two numbers or more (`{- 5}` negates).
  - `<`, `<=`, `>` and `>=` test every adjacent pair, evaluating each argument once and
    stopping at the first pair that fails, so `{<= 0.3 $value 0.7}` is a band in one call.
  - `+=`, `-=`, `*=` and `/=` load a `$variable`, or in a method a `[property]`, apply,
    store and return the value. An unset place is `NotFound` and one that holds no number is
    `Type`, as reading it is.
  - `==`, `!=`, `/` and `%` keep two arguments: each was one overload, and a rest parameter
    cost it 23% to 40% a call in the prototype.
  - Each operator is one native with a typed rest (`number...`); `check` holds every literal
    of the rest to its type.
  - With them, `Args` evaluates a `[property]` argument as it does a command or a variable.
    A function of one overload used to read a property unevaluated: `{% [hp] 3}` failed
    "argument 1 of '%' is property, not int".
    - The fast path's test for a number parameter is left to the read, which takes only an
      int or a float. As a three-type test, Clang kept it before its type switch, +12
      instructions a two-argument call; as main's two-type test, it folded the test away.
  - `check` reports a head no call can have (a number, a string or a property), as
    evaluation does, and for malformed infix adds "infix needs an operator between every
    two operands".
- **The reader rule.** Inside `{...}` only, a brace of an odd number of nodes, three or
  more, whose odd slots hold one and the same bare operator symbol (bytes of
  `+-*/%<>=!&|^~` only), reads head-first when one of its operands is a number, variable,
  property or command: `{0.3 <= $value <= 0.7}` is the tree `{<= 0.3 $value 0.7}`.
  - The nodes and their edit-mode spans are permuted in place at the close. The head's
    span is the first operator's.
  - It is always on; the prototype's switch is gone.
  - A quoted symbol at an odd slot exempts the brace (`{$obj '<=' 1 2}` calls a handler),
    and so does a macro used there or one that expands to several nodes.
  - Errors, each located at the brace:
    - two different operators: "mixed operators in {...}: nest braces to say which applies
      first";
    - an operand where an operator belongs: "infix {...} needs '<=' between every two
      operands";
    - an even brace that ends with its operator after an operand head: "infix {...} ends
      with '<=': write an operand after it".
  - There is no precedence: nest, under `and`.
  - No ternary: `{if c a b}` is already one word, and the ternary added two reserved
    symbols, an empty-span head and a branch in the rule and the printer. `?` and `:` are
    ordinary symbols.
  - No `&&`, `||` or `!`: they were three words for three the vocabulary has.
- **The written spelling.** `Array::written_infix()` records that a command was read infix,
  so the printer, and with it `write_file`, promote and a reply's text, gives a designer
  back the spelling they wrote. Equality, the digest and evaluation ignore it.
  - It rides the binary cache with the array.
  - A tool may set it: `set_written_infix`.
  - Where it is kept: in `flags_`, beside D251's marker bit, so `finish()` and `set()` keep
    it as they keep the others and no hot path pays for it. The metadata boundary above the
    flags shrinks from 14 bits to 13: metadata past child 8,191 is refused (`Limit`),
    where D248 refused it past 16,383.
    - `height_`'s top bit was tried first. Masking each child's height in `finish()` cost
      Clang about 9,000 instructions a parse and merge 0.4%.
  - The printer writes a flagged command `{k0 op k2 ...}` when it still has the shape (an
    operator head, an operand, `/*` never between operands). Long, it wraps one operand a
    line with the operator ending each line.
  - It quotes an operator at an odd slot of a prefix command that would otherwise read
    infix (`{+ '-' 1}`), so every tree prints to text that reads back to it.
- **The tolerant read.** `read_structure` applies the rule slot by slot.
  `TextBracket::infix` is an infix brace's first operator token, its head, and the three
  errors are reported with the parser's messages, lines and columns. It does not know a
  macro's body, so it leaves a brace with any macro use as written.
- **The repository's data.** The prototype's in-tree rewrite was replayed onto main:
  - the seven stacks' metrics;
  - Ledger's milestones and unlocks, with the four cells of `economy.xlsx` they are
    exported from, so `export_economy.py --check` holds;
  - the calculator's and scripting example's functions;
  - three test fixtures.

  Its three ternaries went back to `if`. Data written since the prototype is prefix, which
  still reads. `stacks/agent.md` and the stacks-agent skill say how a brace reads.
- **Docs.** `docs/language.md`'s "Operators, and braces written infix", and the regenerated
  script reference. The guide says that data a build before this release reads, such as a
  live-ops overlay for a shipped game, stays prefix, since an older build reads
  `{2 <= $value <= 10}` as a call of 2.
- **For the next release's changelog** (written at the release, dev/releasing.md): "A brace
  may be written infix, `{0.3 <= $value <= 0.7}`, one operator a brace; `+ - *` take two
  numbers or more, comparisons chain, and `+= -= *= /=` store. Keep data that older builds
  read, such as live-ops overlays, in the prefix spelling." The editor note is in the
  session's scratchpad for the owner.
- **Costs.** `tools/count_instructions.py` against D261 with main merged, before main's D252
  to D259, instructions per operation:

  | case | GCC before | GCC after | change | Clang before | Clang after | change |
  |---|---:|---:|---:|---:|---:|---:|
  | parse | 1,894,667 | 1,894,122 | −0.03% | 1,767,425 | 1,779,734 | +0.70% |
  | call | 307 | 302 | −1.63% | 235 | 237 | +0.85% |
  | overload | 784 | 472 | −39.8% | 661 | 450 | −31.9% |
  | check | 3,840,988 | 3,828,148 | −0.33% | 3,561,579 | 3,561,571 | −0.00% |
  | lookup_text | 371 | 379 | +2.16% | 310 | 310 | 0 |

  - The other cases are unchanged on both compilers: lookup, set, the merges, check_pinned,
    declared, the messages and frame.
  - Parse's rule is the test at each array close: the frame kind, then for a brace its size,
    parity and slot 1. On Clang it is about 7 instructions a close. The text holds no
    operator call, so the rule itself never runs.
  - `overload` is `{+ 1.5 2}`: one native with a typed rest, in place of main's set of two
    overloads, which evaluated every argument into a buffer and tried each.
  - `lookup_text`'s 8 instructions on GCC are all in glibc, every Baker function's count
    unchanged, as D261's `set`.
  - Not counted here: the prototype measured each operator with a driver of its own. A band
    in one call was 775 instructions, against 1,755 for the `and` of two comparisons.
- **Lines.** The library gains 478 lines and loses 49; the tests, 556 and 14.
- **Tests.**
  - `test_parse.cpp`: chains with their spans; the guard; quoting; macros; `#autorun`; each
    error with its column.
  - `test_write.cpp`: prefix quoting; a flagged tree prints infix and re-reads flagged; a
    tool's flag; `/*`; wrapping.
  - `test_cache.cpp`: the flag rides the cache.
  - `test_eval.cpp`: folds; chains with a counting native evaluated once; `+=` and its
    family; `=` and `&&` undefined; infix spellings evaluate as their prefix trees.
  - `test_object.cpp`: a property argument of a one-overload function; `+=` and `-=`
    through `[hp]`.
  - `test_check.cpp`: literal types through a variadic operator in both spellings; heads no
    call can have.
  - `test_structure.cpp`: `infix` and the three errors, matching the parser's.
  - The fuzz harness checks that the written-infix marks survive print and re-read, and the
    dictionary gains `<=` and `+=`.
- **Raw gate.** 464/464 files, 0 round-trip failures; the infix rule fires on 0 braces, the
  guard holds back 0, and 0 files are refused as malformed infix. Baker's corpus reads 6
  braces infix.
- **Stacks.** Built as CI's stacks job (GCC, Debug, Ninja): 30 of 30 tests pass. Each of
  the seven games' `sim --baker-seeds 1-5 --baker-json --baker-results DIR` and `check`, run
  against a build of the base:
  - every run exits 0;
  - `sim.json`, the results and `check`'s JSON are identical byte for byte, values
    included, once the two worktrees' paths are normalized.

  So the rewritten objectives, unlocks and milestones evaluate as their prefix originals.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, seeded with D261's
  corpus, the fuzz regressions and the repository's infix files: 601,935 executions, past
  the 100,000 the owner set for each step on 2026-10-30, with no crash, leak or sanitizer
  report, and a corpus of 23,055 inputs at the end. The harness checks that the written-infix
  marks survive print and re-read. The first 252,576 ran from a seed that lacked D261's
  corpus (a copy that overflowed its argument list) and reached 2,509 edges; the rest, from
  the full corpus, reached 3,202.
- **Not done.**
  - A comment-keeping reverse converter (infix to prefix by spans).
  - The prototype's experiment and its proof scripts, which stay on that branch.

## D263. Baker writes in the house layout; the indentation layout is declined

*The indent-lines idea, prototyped on `claude/fervent-cray-l1kyf0-syntax-indent-lines` (its
design note is that branch's `dev/syntax-indent-lines-design.md`), reviewed with the owner
on 2026-10-30, who declined the layout and kept its printer half.*

- **The layout is declined.** The idea: a line that begins with an atom is an array, and
  the lines indented deeper are its children, so `player` over an indented `speed 4.5` is
  `(player (speed 4.5))`. Two measurements decided it.
  - The parse paid for it whether or not a file used it: +1.67% instructions with the rule
    always on, and +1.53% for the opt-in as built, against D143's bar of +1.1%. Four
    layouts of the test were tried.
  - D101's raw gate read 76 of the 426 raw files that read alone to a different tree,
    with no error. Those files write a bare macro alone on a line at the top level, which
    the layout reads as an array: 16% of the corpus, silently.

  What it bought was small: a third of the parentheses (1,650 of 4,654) and most of the
  piles of closers (489 lines to 29), no lines, and 2.4% of the bytes. An outline view of
  bracketed text is the editor integration's.
- **The house layout.** `WriteOptions`' defaults are three spaces a level and a hundred
  columns, the layout the repository's own files and the stacks are written in. They were
  2 and 80, so an entry write-back inserted, or a file `write_dta` wrote, read unlike the
  file around it.
  - Changing the defaults broke no test, in Baker's suites or the stacks'.
- **A Config writes in its layout.** `Config::set_layout(WriteOptions)` and `layout()` name
  the layout of the text a Config writes:
  - `layer_text`;
  - the forms write-back and promote add to a layer's file.

  `open_project` sets it from the project's `(format ...)`, which before told only the
  formatter and the kit's `format` command. So the kit's promote, and every tool that opens
  a project, writes as `format` would lay out. A Config not opened from a project writes
  the house layout.
- **For the next release's changelog** (written at the release, dev/releasing.md):
  "`WriteOptions` defaults to the house layout, three spaces a level and a hundred columns
  (it was 2 and 80); a Config opened from a project writes in the project's `(format ...)`
  (`Config::set_layout`)."
- **Costs.** None on a hot path: the layout is read when text is written.
- **Tests.** `test_m3b.cpp`: a Config's default layout; an inserted entry wrapped by a set
  layout; `layer_text` in it; `open_project` taking a project's `(format ...)`.
- **Docs.** `docs/tools.md` names the house layout and the Config's; the cookbook's project
  file says `(format ...)` lays out write-back too.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, on the stack through
  D265, seeded with D262's corpus: 100,000 executions, the bar the owner set for each step on
  2026-10-30, with no crash, leak or sanitizer report.

## D264. A layer's `(when COND)`; layer blocks inside a file are declined

*The inline-layers idea, prototyped on `claude/fervent-cray-l1kyf0-syntax-inline-layers` (its
design note is that branch's `dev/syntax-inline-layers-design.md`), reviewed with the owner
on 2026-10-30, who declined the in-file blocks and took the condition on project layers.*

- **Blocks are declined.** The idea was `(#layer (handheld (when HANDHELD)) ...)` inside a
  file, a sub-layer of it. The prototype fit Config's layer machinery, but:
  - it cost 221 core lines as adopted, over the 150 bar;
  - no stack writes a platform variant or an A/B that feels the file count;
  - its survey found that it would replace a sixth of a shipped game's conditionals with a
    second conditional form, of another precedence.

  D242's `set_defines` and `explain`'s `(chosen_by ... ifdef)` already cover the live
  switch and the visibility of what `#ifdef` chose.
- **`(when COND)` on a project file's layer entries**, beside `optional`, `disabled` and
  `dev_only`: `(handheld "data/handheld.dta" (when (and HANDHELD (not PC))))`.
  - COND is a define's name, `(not C)`, `(and C C...)` or `(or C C...)`, read unexpanded as
    `#ifdef` reads a name. It is tested against the Config's session, the host's and the
    project's defines.
  - `LayerOptions::when` takes it as text for `push_layer` and `push_layer_dir`.
  - A condition of another shape is a `Syntax` error at the push, naming the layer.
- **What it does.** A layer is always pushed and read. While its condition does not hold, it
  is skipped by the merge as a disabled layer is (`options.enabled` is the host's choice and
  the condition together), so its position, its reads and `#autorun` follow the same rules.
  - `set_defines` applies every condition again before its one merge.
  - `set_layer_enabled` sets the host's choice, and the layer stays under its condition.
  - `toggle_layer` returns the state that results, which a condition can keep off.
  - A directory's layers take its condition.
- **What shows it.**
  - `Config::layer_condition(name)` gives the condition as read.
  - `ExplainEntry::when` carries it, for a Disabled entry or a winning one, and the
    console's explain reply adds `(when COND)`.
  - The ImGui harness's Layers panel prints it beside the layer's name.
- **For the next release's changelog** (written at the release, dev/releasing.md): "A
  project's layer may carry `(when COND)` (a define, `not`, `and`, `or`): it is in the merge
  only while the defines say so, and `set_defines` applies it again; `LayerOptions::when`,
  `Config::layer_condition`, `ExplainEntry::when`."
- **Costs.** None per merge or lookup: a condition is tested at a push, a toggle and
  `set_defines`.
- **Lines.** The library gains 107 lines and loses 17, comments and headers included.
- **Tests.** `test_defines.cpp`: a project's conditions with a host's defines,
  `set_defines` turning one off and another on, disabling and toggling under a condition,
  `layer_condition`, and the malformed shapes. `test_explain.cpp`: `when` on held and
  unheld entries. `test_layer_dir.cpp`: a directory's condition. `test_project.cpp`: the
  entry's error message.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, on the stack through
  D265, seeded with D262's corpus: 100,000 executions, the bar the owner set for each step on
  2026-10-30, with no crash, leak or sanitizer report.

## D265. A shipped cache may leave out metadata: `baker_bake --drop-metadata`

*The step D248 left for later, as the owner set the order on 2026-10-30: "a shipping bake
option dropping `@` children".*

- **The need.** Since D248 a tree knows its metadata by spelling: `(@range 0 10)`,
  `(@desc "...")`, `(@note ...)`, the shapes' words, D251's `(@was ...)` pins. Only
  development tools read it: panels, checks, explain, promote. A shipped build reads
  values, so carrying the metadata costs it memory and load time for nothing, and ships the
  designers' notes.
- **`without_metadata(root)`** returns the tree with every data array's `@` children left
  out, below it too.
  - From the metadata boundary on, a field may follow metadata (D248), so only `@` tags go.
  - Commands and properties keep their forms as written: a `{func ... (@doc ...)}` is a
    command's argument, not data's metadata.
  - An array with no metadata below it is shared, not copied, so a tree without metadata
    costs one walk.
- **Where a bake uses it.**
  - `baker_bake --drop-metadata` writes the cache of that tree.
  - `ConfigOptions::cache_drop_metadata` makes a Config's `cache_dir` caches leave it out,
    for the build step's Config whose directory ships (the cookbook's binary-cache section).
  - A development build that reads such a cache has no metadata either, so the shipped
    caches are baked apart from the developers' own.
- **For the next release's changelog** (written at the release, dev/releasing.md):
  "`baker_bake --drop-metadata`, `ConfigOptions::cache_drop_metadata` and
  `without_metadata(root)` bake caches without `(@...)` metadata, for shipped builds."
- **Costs.** None on any path a game runs: the walk is at a bake.
- **Lines.** 55 lines added and 7 removed, in the library and the tool, comments included.
- **Tests.**
  - `test_cache.cpp`: what goes and what stays (a field after metadata, a command's own
    `(@doc)`), sharing, the original untouched, and the cache reads back.
  - `test_config.cpp`: a bake Config's caches read by a game's Config, with the value and no
    metadata.
  - `baker_bake_drop_metadata` runs the tool with the flag.
- **Fuzzing.** libFuzzer under ASan and UBSan, built as CI's fuzz job, on the stack through
  D265, seeded with D262's corpus: 100,000 executions, the bar the owner set for each step on
  2026-10-30, with no crash, leak or sanitizer report.

## D266. A TD review of what followed 0.6.0: the correctness findings

*The owner asked for a TD review (`.claude/skills/gamedev-td`) of main from 0.6.0's
preparation (a4fd630) to 59613cb, D246 to D265. Three reviewers measured the data and load
path, the script call path, and what a game pays to build and ship. The owner chose to fix
every finding with a clear fix; this entry is the correctness ones. The costs are D267 and
the shipping and record findings D268.*

- **A shipping flag that differs between game and library now fails to link** (from D256).
  `TweakBase` keeps less under `BAKER_SHIPPING`, so a game compiled shipping against a
  library built otherwise linked silently and wrote past the tweak in `attach()` before
  `main`; at 0.6.0 the same mismatch had run. Now `TweakBase::attach` takes a tag,
  `detail::ConfiguredForShipping` or `ConfiguredForDevelopment`, that the inline `Tweak`
  constructor fills from the game's own macro, and the library defines only its own: a
  mismatch is "undefined reference to `TweakBase::attach(ConfiguredForShipping)`". MSVC
  also gets `#pragma detect_mismatch` for `BAKER_SHIPPING` and `BAKER_ATOMIC_REFCOUNT`,
  which names both values. `baker_config_mismatch` links a one-tweak game both ways against
  the built `baker_data`: the same configuration links, the other fails on the tag. A
  game built with CMake gets Baker's defines through the targets, as before; error.hpp
  says what a game built otherwise must define.
- **A spent step budget stops the tick** (from D257). An error ends a task, and once the
  budget was spent every later call failed, so one runaway task ended every task after it
  in the tick, for good. Now the task that ran out has the error, and the tick stops: the
  rest of its ready tasks go back to wait a tick, in order, and run once the host sets a
  budget. The owner chose this over parking the task that ran out, or a budget per task.
  The tick stops when the budget ran out and the hook gave none, or when it is 0 with no
  hook to ask, so a task that spends the last step exactly does not cost the next one.
- **The hook sees the budget.** `steps-- == 0` had wrapped the count before the hook ran,
  so it saw `kUnlimitedSteps`, script it ran spent from that, and a budget it set was
  overwritten by its return. Now the count is 0 while the hook runs, its grant adds to
  what it set, and a call it makes runs on that and cannot ask the hook again.
- **Metadata past child 8,190** (from D248). The boundary is kept in 13 bits; the parser
  refused metadata past them, but a merge or an `#append` could grow an array past them,
  and then the metadata read as values (a list of 8,000 with a `(@desc)`, appended to by
  500: `get<vector<int>>` failed). Now 0x1FFF marks a boundary past the bits, and a scan
  from there finds it (`meta_first_far`, out of line); the parser's limit is gone.
  `values()` tests "no metadata" first, as before, so an array without any pays nothing
  new. Test: 8,189 to 9,000 values before `(@range)`, read, and the merge above.
- **The host's Reader and Lister run outside the read's thread-locals** (from D253 and
  D247). The new-name counter and the intern site stayed set across the host's call, so a
  host that switched fibers there and ran another read counted that read's names into
  this one, and could leave the thread's counter pointing into a read that had ended
  (valgrind: a write into a freed LoadSession). `detail::HostCallScope` clears both for
  the call and restores them. Test: a Reader that interns 20 names and runs a second read
  leaves a read capped at 8 untouched; it failed without the scope.
- **An empty functor with a written default constructor binds again** (from D255).
  `kStateless` required only `is_default_constructible`, and `static constexpr F kMade{}`
  refused such a functor. It is `is_trivially_default_constructible` now; captureless
  lambdas still qualify (a static_assert in the test).
- **The fatal stack's thread is documented** (D252). It is the stack of the thread's current
  Context; a Context whose calls run on a job thread is made current there with
  `Context::Scope`. Telling which thread runs a call would put bookkeeping on every call.
- **`BAKER_DETAIL_COLD` is undefined** at the end of error.hpp, so it does not leak.
- **Cost.** `tools/count_instructions.py` against 59613cb: call unchanged (307), lookup
  208 to 209 and lookup_text 371 to 372 (the far test, only for arrays with metadata), set
  667 to 678 (`Array::set` tests the far marker, and the code around it moved), parse
  -0.2% and merge -0.1% (the parser's test is one compare now). The tick's check runs once
  a task, cold.

## D267. The same review's cost findings

*From D266's review; the owner chose to fix each with a clear fix, and for these: a spill
stack per Context for calls of nine arguments or more, and the verb and pin warnings out of
shipping.*

- **`{add $x 1}` is fast again** (from D262). D262 left a number parameter's fast-path test
  to the read, which saved instructions on a literal but made a `$var` or `{cmd}` argument
  try a read that must fail first: 37.6 to 46.5 ns. The type test is back for every
  parameter. `tools/bench_compare.py --bench call` against D266, five runs: `{add $x 1}`
  47.2 to 38.0 ns (-19.4%), `{add {add 1 2} 3}` 76.6 to 67.1 ns (-12.4%), `{add 1 2}`
  32.8 to 32.7 ns; `handle_all` 411 to 366 ns, which runs none of this (code layout, as
  D257 measured the other way). Instructions: call 307 to 312, var 459 to 452.
- **Count cases.** `tools/count`'s `overload` became one variadic native when D262 made
  `{+}` one; it is a real set of two again (`{s2 1.5 2}`), and `var` counts `{add $x 1}`.
  Their numbers before this entry are not comparable.
- **Layer verbs are linear** (from D251). Each `#append` operand rescanned the run and
  inserted alone; each `#drop` compared every node of the run; the check's warnings did
  the same. Now `#append` finds the run's end once and inserts the operands together,
  straight from the layer when none holds a verb; `#drop` sorts its operands by a hash
  that agrees with `structurally_equal` and passes over the run once, removing the first c
  nodes equal to a value c operands name, as one at a time did; the check finds each
  operand by hash. Timed (best of 3, n values and n operands): at 16,000, merge `#append`
  217 to 0.57 ms, `#drop` 217 to 2.9 ms, a check of the `#append` 917 to 3.7 ms; at
  1,000, 0.68 to 0.01, 0.70 to 0.11 and 3.8 to 0.12 ms. `merge_append` counts +0.8%.
- **The check's metadata walks** (from D248). Two walks of the candidate tree each interned
  `Symbol("shapes")` at every array. One walk now finds both warnings, with the names
  interned once: check -7.0% and check_pinned -9.0% in instructions; `check_layer_text`
  484 to 468 us and `check_layer` 369 to 353 us (ranges overlap).
- **Verb and pin warnings are not looked for in shipping** (the owner's choice). The merge
  of the layers below that `push_layer` made for them is gone from a shipped game.
  `config.cpp` links 2.9 KB less; `config_write.cpp` stays, as a push under a policy reaches
  it through the check, and the linear verbs add 6.4 KB to `merge.cpp`: the minimal
  shipping game of the TD review links 595 KB with `--gc-sections`, from 587 (D268).
- **A file of rows is compacted** (from D249). The wrapper arrays each row makes, and the
  levels the fold rebuilds, stayed in the arena: a file of rows held 2.3 times its nested
  twin. When a top-level read saw rows, its tree is copied into a fresh arena (arrays that
  macro expansion shared stay shared; another owner's arrays and strings are kept as they
  are), and the first arena goes with the read. Not under a source map, which knows each
  array by its address, so edit mode keeps the first. A define the file made still holds
  the first arena through the session. Test: 500 rows of four segments hold 131 KB against
  114 KB nested (1.15, block slack), checked at most 1.25.
- **Nine arguments or more allocate nothing once warm** (from D250, the owner's choice). A
  per-Context spill stack of blocks that never move, used last in, first out as calls
  nest, and kept for the next call. Test: 1,000 nine-argument calls to an overload set and
  a declared function, nested ones, and a 70-argument declared call, allocate nothing after
  the first (the Context's allocator and the default both counted); before, 2,000.
## D268. The same review: what a shipping build carries, and the record

*From D266's review: the findings on shipped text, memory kinds, and stale numbers.*

- **Doc text is not kept in shipping.** `FuncRef::doc` and `MethodRef::doc` are inline and
  store nothing under `BAKER_SHIPPING`; a property's doc and a global's (`global` is an
  inline wrapper now) the same; the built-ins pass theirs through a `Doc` type that keeps
  nothing in shipping. An optimized shipping build drops the literals where they are
  written, the game's own included: `baker_tweak_shipping_text` now also counts a
  function's and a global's doc (5 texts in development, 0 shipped), and the shipping
  `libbaker_script.a` holds none of the built-ins' (it held 26, about 2 KB, each copied
  into every Context). A shipping reference lists signatures and statuses without docs;
  the tests that read docs expect them only outside shipping.
- **`--drop-metadata` drops shapes' notes** (from D265). The cache's record kept each
  `#shape` form as written, `(@desc ...)` included. `LoadSession::drop_metadata` now says
  a cache written with the session leaves out the tree's metadata and the `@desc` and
  `@note` of its shapes (their `@range` and the rest stay, for checking); `baker_bake
  --drop-metadata` and `ConfigOptions::cache_drop_metadata` set it, where each had called
  `without_metadata` itself. Test: a baked cache holds no shape note, and still its range.
- **A read's buffers are its session's** (from D258). The parser's buffers, and the text
  of each file a read takes in, came from the default allocator as `Other`; they take the
  session's allocator, tagged `Config`, now. A path the session records is the exception:
  a copy of a container keeps its source's allocator, so a path made with a parser's
  tagged copy dangled once the session kept it (the first attempt crashed every test that
  baked a cache), and paths stay on the default allocator. Test (`baker_alloc_tests`,
  whose default allocator now counts by kind): a read takes 4 `Other` allocations from the
  default for a small file and 4 for 20,000 values, and its text is the session's.
- **Numbers corrected.** A minimal shipping game (the review's: a Config, a layer, a
  Tweak, a function, an object, `eval`) links 908.6 KB of Baker code with GCC 13 at -O2
  and 595.0 KB with sections and `--gc-sections`; the cookbook said 580 and 407 KB, from
  before 0.6.0 (849 and 528 KB there, 900 and 587 at D265). Lookup timings since 0.6.0,
  measured by the review: `find_float` +9.0%, `"key19"_sym` +8.4%, `get<float>` by
  path +9.9%, against D248's +4 to 5%; `set` 632 to 667 instructions over the same span
  (D266 made it 678). One read at the default `max_new_symbols` keeps about 73.5 MB, 74
  bytes a name, which the cookbook now says.


## D269. Shapes become the contract C++ is generated from; data stays the authority

*The schema-layer spec (`dev/schema-layer-spec.md`), settled with the owner on 2026-10-30
and 31 in a design session over 0.7.0; background in the owner's research docs on game
asset systems, on Halo's tags and DataArray, and on Onager.*

- **Direction.** A shape is the one declaration from which C++ views, baked tables and
  dependency edges are generated. The data on disk stays self-describing: no file needs
  matching code to be read, a missing field reads as its default, and an undeclared one is
  a warning. Baker extends from programmer-owned config to content definitions that
  designers and agents author, and does not move to a schema-first model in which code
  owns the layout (the trade Halo's tags made and their architect regretted).
- **Shape-first, not code-first.** Views are generated from shapes; C++26 reflection is
  deferred to a later drift checker. Layers can extend shapes, which a code-first model
  could not allow.
- **Opt-in, from a contract stack.** A shape generates a view if it says `(@view)` or the
  project file lists it, and only from the shapes of the project's named contract layers,
  so an overlay or mod never changes a compiled struct. One shape set per build: a shape
  that varies with defines is a generation error.
- **The digest covers layout only** (field names, types, order), so tuning metadata never
  forces a rebuild. Drift warns in development and fails `check --baker-strict-views`.
- **A wrong-typed value is a located error** for the record read into a view; range and
  `@one_of` stay validator warnings, and the validator stays optional.
- **Lists are `baker::ListView<V>`,** over a tree's nodes or a table's packed storage,
  since a tree list is a run of nodes and cannot be borrowed as a span. A field marked
  `(@view no)` stays out of the struct and its digest, and is read from the tree; an `any`
  field must carry it.
- **Asset edges are `baker.assets/1`,** written by a host-kit command from the merged
  stack: the reference JSON is written from a script Context that holds no data.
- **Phases and order.** One spec, four phases shipped separately, built W1 (views), W3
  (identity), W2 (baked tables), W4 (change records). Data forms and APIs may both break,
  with migration by the formatter or a `tools/` migrator.
- **Out of scope.** Shared or content-addressed caches (to be looked at again once W2
  exists), paging, real-time collaboration, asset import or cooking, and a second language
  for schemas.

## D270. A record's identity is a 128-bit ID written inside it; references still name keys

*Spec W3.*

- **`(@id ...)`, 128 random bits in 32 hex digits, inside the record,** so identity travels
  with the data and cannot be lost the way a sidecar file can. 128 bits over 64, though
  `symbol_hash` (D246) is 64: IDs are minted independently by many tools and agents, and
  may be merged across projects. Optional; tools mint one when they create a record.
- **`key_of` keeps naming keys.** The ID anchors renames, change records and tools, and is
  never written in a reference by hand: data stays readable.
- **Renames leave `(@aka old)`,** kept until someone removes it, since shipped live-ops
  overlays may name the old key and Baker cannot see them. `--drop-metadata` (D265) keeps
  `@id` and `@aka`: they are identity, not tool text.
- **Duplicates are a located error;** the formatter re-mints the newer copy.
- **Spelling.** Every new form is metadata with `@` (D248), so a record may still have
  fields named `id` or `aka`; `(asset KIND)` is a type, like `(key_of TABLE)`.

## D271. Baked tables: literals only, rebuilt on every merge, one stack-wide image

*Spec W2.*

- **Array of the view struct,** looked up by key, alias or ID, with an index stable while
  the table's keys are unchanged.
- **Literals only in the first version.** A `{command}` in a view field is a bake error.
  Folding commands bound as pure is deferred: nothing is marked pure today, and D8 recorded
  pure commands as deliberately unbuilt.
- **Rebuilt inside every merge and refcounted like trees,** so a reload never pulls a table
  from under a reader and no separate swap point is needed. A live-ops overlay rebuilds the
  tables it touches; nothing is patched in place, so development and live-ops share one
  path.
- **The shipped image is a stack-wide `.datb`.** Per-layer caches cannot hold a table built
  from the merged contract stack, so `baker_bake` writes one cache for that stack, in the
  existing container and under its rules, with the tables as a section. A section whose
  view digest differs from the compiled view's is skipped, and that table is built in
  memory from the tree. Tables of a shape whose `@at` has a `*` are one flat table,
  grouped by parent and looked up by path below the table or by ID.

## D272. Change records hold whole values; an agent's change set is a layer

*Spec W4.*

- **A change record holds the whole old and new values** as `Ref`s, the record ID, the
  path, the layer written and the old value's source. Structural edits (add, remove,
  rename, reorder) and the list verbs (D251) are change records too. The journal becomes a
  capped view over the log.
- **Transactions,** one per console command, tool action or promoted change set, are what
  undo and redo step over.
- **An agent's change set is layer text,** checked with `check_layer_text`, pushed, and
  written to files by `promote`, which reuses the candidate-layer machinery whole. A stale
  check is checked again at the push, as a `CheckStamp` push already is, rather than
  refused on a digest mismatch: unrelated edits never bounce an agent's work.
- **`baker.changes/1`** is the JSON form, beside `baker.check` and `baker.reference`.

## D273. Tweaks the data may leave out: `TweakMeta::optional`

*From the baker-godot integration's requirement note 0021, which the owner chose to build.*
A host that keeps its content in its engine's asset files (cards, items, enemies, a file
each) binds their values as tweaks so a layer can retune them by name, and the data holds
only what layers change. `check_tweaks` warned once for each bound value the data does not
mention: the integration's three cards gave a dozen warnings, a deckbuilder of 400 records
would give thousands, and a real one (a constant the data dropped) is lost among them.

- **The flag.** `TweakMeta::optional`: the data may leave the tweak out, its default being
  the value. `check_tweaks` makes no "the data has no ..." warning for it; a value the data
  does supply is held to the tweak's type, range, `one_of` and choices as ever, and a key
  no tweak reads beside its siblings still warns. `TweakBase::optional()` reads it.
  Unmarked tweaks warn as before.
- **The reference.** `baker.tweaks/1.6` adds `"optional"` to each tweak, and
  `tools::DescribedTweak::optional` takes it back, so a tool checking without the game
  agrees with the game.
- **Shipping.** Nothing kept: `ShippedTweakMeta::optional` is a constant false, as its tool
  text is (D256), so a shipping build's check warns as for any tweak. Checking is a
  development and build-step tool.
- **Costs.** None on a read: the flag is read once per tweak per check. Marking several
  thousand tweaks at load is the flag in each one's `TweakMeta`, nothing else.
- **Tests.** `test_tweaks_json.cpp`: two marked tweaks and one unmarked, with no data only
  the unmarked one warns; a marked value out of range is an error; a misspelt sibling warns;
  the JSON says `"optional": true` and `false`. `test_described.cpp`: the same through
  described tweaks.

## D274. The metadata migration reads #shape too

*Reported by a live-ops host trying 0.7.0.* The two 0.7.0 migrators were written to run
metadata first: `baker_migrate_metadata` found a shape's metadata inside a top-level
`(shapes ...)`, and `baker_migrate_declarations` turns that form into `#shape (NAME ...)`.
Run the other way round, the metadata tool saw no `(shapes ...)`, left a shape's
`(optional)`, `(at ...)`, `(desc ...)` and the rest without the sigil, and said nothing:
its `--report` counted none. Rule 1 still caught a field's trailing metadata where the field
had an untagged value, `(hp int (range 1 100))`, so the miss was partial and easy to overlook.

- **Fix.** A top-level bracket the structure read marks as `#shape`'s form
  (`TextBracket::declares`) gets the same rewrite as each shape inside `(shapes ...)`. Either
  order now gives the same text, and a person who ran them in the wrong order runs the
  metadata migration again; a second run of either changes nothing, as before.
- **Test.** `baker_migrate_order` (ctest) runs both orders over
  `tests/tools/migrate/shapes.dta`, fails unless the texts match, and checks the shape's
  `@at`, `@desc` and `@optional`. It fails on 0.7.0's migrator.
- **Cost.** One test per bracket at the top level; the migrators are run once.

## D275. The shape check's cost on push, back to 0.6.0's

*Reported by a live-ops host trying 0.7.0:* pushing an overlay under `shape::validator()`
took about 16% longer than under 0.6.0 (0.44 to 0.51 ms with a checked report, 1.03 to 1.20
ms when the push checks again), and the same push without validators took no longer.

- **Measured.** A driver of `bench/bench_layers.cpp`'s case (2,000 shaped records, an
  overlay retuning 400 prices, the shape spelled as each version reads it), counted under
  cachegrind on 0.6.0 and on main, N and 2N operations apart. The validator's share of one
  `check_layer_text` went from 2.41 to 2.86 M instructions (+19%), of one
  `push_layer_text` under a policy from 7.23 to 8.58 M (+19%).
- **Cause.** Callgrind put it in two calls per field that 0.6.0 had inlined into the
  checker's walk. `Vec<Symbol>::push_back` onto the checker's chain of tags, about 26
  instructions a call and 840,000 calls over 20 pushes, which GCC now leaves out of line;
  and `Array::values()`, whose test for metadata (D248, D266) made it large enough that GCC
  stopped inlining it into the checker's `instance`, about 22 instructions a call.
- **Fix.**
  - The chain is a stack with a depth: the Vec grows only to the deepest walk, out of
    line, and a step down is a store.
  - `values()` is forced inline (`BAKER_DETAIL_INLINE`, defined and undefined in
    `array.hpp`): it is a compare, a rarely taken call and a span, and every walk calls it.
    Trying a branchless form instead cost more (13.84 M a push against 13.69 M).
- **Result.** The validator's share of a check is 2.43 M instructions (+0.8% on 0.6.0), of a
  push 7.28 M (+0.7%), of a push with a held report 7.28 M (against 7.23 M). Without
  validators, a push is 6.04 M against 0.6.0's 5.73 M, as before this change: the parse and
  merge of the metadata rules, which the host's wall-clock numbers did not separate from
  noise.
- **Elsewhere.** `tools/count_instructions.py` against main: every case unchanged but
  `check` and `check_pinned`, -0.08% (3,577,240 to 3,574,440 and 4,055,407 to 4,052,207),
  and `set`, +1 instruction (677 to 678).

## D276. The migrations as a call: `tools::migrate_text`, and one `baker_migrate`

*From the editor integration's requirement note 0027, which the owner chose to build.* 0.7.0
changed how metadata and declarations are spelled, and its two migrators rewrote whole files
from a shell. A tool working on one file at a time had no way to use their rules: an editor
showed nothing for an old form in a project's own files (a check names them only for a
candidate layer), a CI step had to run a migrator over the tree to know, and an agent writing
from older examples had nothing to point it at the change.

- **The call.** `tools::migrate_text(text, sink, options)` (`<baker/tools/migrate.hpp>`)
  writes the migrated text to `sink` and returns `Migrated`: the findings in text order and
  the tolerant read's errors. A `MigrationFinding` names its `Migration` (`Metadata` or
  `Declarations`), its byte span (the form, or the tag a rename marks), a `warning` worded as
  a check words it (`ErrorCode::Syntax`, its line, `options.file`), and its `edits`:
  `TextEdit`s, a byte span replaced by text with static storage. `apply_findings(text,
  findings, sink)` applies any of them together: one for a quick fix, all for the file.
- **Granularity.** A metadata rename is a finding of its own, one `@`. A declaration is one
  finding with all its edits: `(shapes (a ...) (b ...))` loses its opening, its close and its
  gaps and re-indents its lines in one finding, since applying a part of that alone would
  leave text that does not read.
- **Edits never overlap,** within a finding or across findings, so any set applies: a
  shape's renames sit inside the shapes it splits, and the split touches only the gaps
  between them and the blanks at the start of their lines. Both migrations are found in one
  call over one `read_structure`, so their order is gone as a question (D274).
- **Left to a person.** What the migrators reported and left alone is a finding with no
  edits whose warning says why: an array with no untagged value whose last child is tagged
  with a metadata word, and, with `options.prose`, a top-level form tagged with one.
- **Options.** `migrations`, a bit per `Migration`; `fixed_lines` for Baker text whose
  lines are not its own (C++ string literals: a split puts the shapes a space apart, and
  nothing is re-indented); `prose` for text quoted in a document. A split keeps the text's
  line end, CRLF or LF; the old migrator wrote LF in either.
- **The tool.** The owner chose one tool for both migrations over keeping the two 0.7.0
  names: `baker_migrate` (`tools/migrate.cpp`) is the file loop, the C++ and Markdown runs
  (`migrate_runs.hpp`, unchanged) and the report, around the call. `--only metadata` or
  `--only declarations` picks one; `--check` exits 1 if anything would change, for a
  pre-commit hook. `baker_migrate_metadata` and `baker_migrate_declarations` are gone; the
  next release's changelog names the new tool for whoever has yet to migrate from 0.6.0.
- **Parity.** Over the 131 files of 0.6.0 that hold Baker text (68 `.dta`, 55 C++ test
  files with `--cpp`, 8 user docs with `--md`), `baker_migrate --write` gives byte for byte
  what the two 0.7.0 tools gave run one after the other, and each `--only` what that tool
  gave alone. A second run finds nothing to rewrite in any of them.
- **Costs.** On a 2,116,620-byte file of that data, best of 10, Release: `migrate_text`
  25.2 ms with 11,820 findings (`read_structure` alone 17.7 ms); 24.3 ms on the migrated
  file, 30 findings left for review. The note asked for about 50 ms. A finding costs its
  warning (an `Error`) and a `List` of its edits; the structure's children are kept in one
  flat array, not a vector a bracket as the migrators did. Nothing here is on a game's path:
  it is in `baker::tools`.
- **Tests.** `tests/tools/test_migrate.cpp`: each migration's findings, words and edits;
  one finding applied alone; a shape's metadata and its split in one pass and in either
  order; a second call finds nothing; the cases left to a person; text that does not parse;
  CRLF and fixed lines. The ctest `baker_migrate_order` runs the tool both ways and in one
  pass, over the file and over a CRLF copy of it. The tool writes stdout in binary on Windows:
  a text-mode stdout turned each `\r\n` of a CRLF checkout into `\r\r\n`, which MSVC's CI
  caught once the split began keeping the text's line end.
## D277. Views, step 1: a shape says `(@view)`, a field `(@view no)`, `(@cxx T)` or `(@cxx_name N)`

*`dev/views-plan.md` step 1, the first of W1 (D269). The plan's open questions, answered by
the owner on 2026-10-31: `baker_bake` is built whenever `baker::shape` is, as a target of
its own (step 5); a curve field is a member by value in the light struct header, and step
3's include-cost measurement decides whether it moves behind the reader header.*

- **The grammar.** On a shape, `(@view)` marks it as generating a C++ view and `(@view
  no)` unmarks it; `(@cxx_name N)` names the struct. On a field, `(@view no)` leaves it out
  of the struct (and `(@view)` puts it back, for a later layer); `(@cxx T)` picks the
  member's C++ type from a closed list (`int8` to `uint64` for an `int`, `float` or
  `double` for a `float`; any other pairing is a located error); `(@cxx_name N)` names the
  member. `N` is checked as a C++ identifier here; keywords and collisions are generation's,
  since they depend on the whole set (step 4). `@cxx` on a shape is unknown metadata.
- **In `Field` and `Shape`:** `Field::view` (default true), `Field::cxx`, `Field::cxx_name`,
  `Shape::view` (default false), `Shape::cxx_name`. A field declared again keeps them
  unless it restates them, as it keeps `optional`.
- **The one-way rule** (D145) covers them: a softer pack that leaves a field out, changes
  its C++ type or renames its member is refused with the usual warning, since a view's
  layout is the harder pack's.
- **`baker.shapes/1.6`** adds `view` and `cxx_name` to each shape and `view`, `cxx` and
  `cxx_name` to each field (`docs/reference-json.md`).
- **Costs.** None at load or lookup: the words are read in `Set::add`, which runs only
  when the shape validator is installed or a tool reads the set. `Field` grows by 24 bytes
  (a bool and two Symbols); it is a tool struct.
- **For the next release's changelog** (written with W1's last step).

## D278. Views, step 2: the contract set, and a view's digest

*`dev/views-plan.md` step 2.*

- **`shape::contract_set(session, roots, report)`** is the shape set views are generated
  from: `Set::add` once per contract layer, bottom to top, selecting each layer's
  declarations by the file its read began with (`ShapeDecl::root`). A shape only a layer
  outside the contract declares, or a field one adds, stays out of it.
- **One shape set per build** (D269). A `#shape` inside an `#ifdef` branch of a contract
  file is a located `Refused` error, whether the branch was taken (its `ShapeDecl` lies in
  a `ConditionalSection` of its file) or skipped. For the skipped case the parser records
  each `#shape` directive it passes in a branch not read, as `LoadSession::skipped_shapes()`
  (`SkippedShape {file, line, root}`): one string compare per directive line inside a
  skipped branch, nowhere else. A cache replays a session's shapes and not its skipped
  ones, which is fine: views are generated from text, never from a cache.
- **`shape::view_digest(set, name)`** is `symbol_hash` (FNV-1a 64, D246) of the shape's
  layout text, items joined by `\n`: the name; `keyed`; then each field in the struct (not
  `(@view no)`), in order, as its name, its canonical type and its `@cxx` if any. Types
  spell as `int`, `list(float,3)`, `list(symbol,1,4)`, `key_of(items.weapons)`,
  `shape(vec,<16 hex digits of vec's digest>)`, `list(shape(...))`; a shape that nests
  itself spells `shape(NAME,cycle)`. Tuning words (`@range`, `@step`, `@kind`, `@desc`,
  `@note`, `@one_of`, `@optional`, `@at`, rules) and `@cxx_name` are left out, so tuning
  never forces a rebuild, and a rename of a member is a regeneration, not drift. The
  generator and the runtime call this one function. Golden values in the tests are
  `symbol_hash` of the hand-written text.
- **Costs.** None on any path but generation and `check_views`.

## D279. Views, step 3: `<baker/view.hpp>`, `<baker/view_read.hpp>`, and what a reader costs

*`dev/views-plan.md` step 3. The hand-written reader in `tests/support/view_move.hpp` is the
model of what step 4 generates.*

- **Two headers.** `<baker/view.hpp>` is what a struct header reaches: `ListView<V>`,
  `ViewInfo`, `view_text` and the `ViewReader<T>` declaration. `<baker/view_read.hpp>`
  is for the files that read: `read_view<T>(const Array&)`, `read_view<T>(const Config&,
  path)`, the `view_detail` readers a generated `ViewReader<T>` calls, and `ListView`'s
  reads. Measured with Clang 18 at -O2 (an empty unit takes 0.034 s): `fwd.hpp` 0.036 s,
  `view.hpp` 0.21 s and 22,200 preprocessed lines, `view_read.hpp` 0.44 s, against
  `array.hpp` 0.37 s and `config.hpp` 0.47 s. `symbol.hpp` alone is 0.22 s: the light
  header is at the floor `<string_view>` sets, and dropping `error.hpp` from it gains
  nothing. A struct with a curve field includes `<baker/curve.hpp>`, which reaches
  `array.hpp` (the plan's Q2): no stack declares a curve field, so a `Curve` stays a member
  by value and such a header costs what `array.hpp` costs.
- **`ListView<V>`** is 16 bytes: the field's `Array` and a count, with a reserved word for
  W2's packed form, so W2 changes no struct layout a game compiled. It converts on read,
  `at(i)` with a located error naming the element, `operator[]` with `V{}` instead, and
  iterates by value. A list of nested views is a `ListView` of them; `Values::read`
  descends into each element, a tagged array whose children are the nested fields.
- **`read_view<T>(const Config&, path)`** reads `root()`, so it sees the tree as of the last
  `apply_edits()`, as every reader of views into the tree must (`Config::get`'s rule); an
  error carries the path. The generated `Convert<T>` makes `get<T>` and nesting work the
  usual way, with the usual `bool`.
- **The reader walks the record once and dispatches on the tag's hash** (`switch` on
  `Symbol::hash()` against `"name"_hash`, D246, then one string compare on the match, so
  two names that share a hash cannot be confused). No literal interns and no static guards
  in the reader. Its errors (`view_detail::wrong_type`, `out_of_range`, `bad_count`,
  `missing`, `bad_element`) are built out of line in `src/data/view.cpp`.
- **What it costs** (`bench_lookup`, GCC 13 -O2, this machine): a 10-field view of an
  11-child record, with a nested view, two lists and a curve, 85.7 ns (95.7 ns with an
  if-chain of `"x"_sym` compares, before the hash dispatch); the 5-scalar view of the same
  record 40.7 ns; the same five fields read one `find` each 37.3 ns. So the one pass the
  plan's §2.2 expected to beat F finds matches them at these sizes: each child costs its
  array header's load (`tag()`), where a find scans the tag run. The value of a view in W1
  is the struct, the defaults and the located errors; the per-frame path is W2's table,
  built once. A reader reaching the tag run (private today) is the next thing to try there.
- **A read allocates nothing** (the data tests, under the counting allocator), and the
  public headers stay within D55's list (`check_headers.py`).

## D280. Views, step 4: the generator, and its golden headers

*`dev/views-plan.md` step 4. `src/shape/views.cpp`.*

- **Which shapes.** `shape::view_shapes(set, listed, report)`: the shapes marked `(@view)`,
  those the project lists, and every shape they nest, transitively, sorted by name. Its
  errors are located: a listed or nested shape the set lacks; an `any` field (or a list of
  `any`) not `(@view no)`; a shape that reaches itself through nesting, by value or in a
  list, since a struct cannot hold itself and an include cycle would not compile; a
  generated name that is not an identifier or is a keyword (`default` as a field name;
  `(@cxx_name N)` is the way out); two shapes whose struct names collide after the case
  rule (`boss_phase` and `boss__phase`); two fields whose member names collide; more than
  64 required fields, the width of the reader's `seen` word.
- **Names.** A struct is the shape's name in PascalCase, split at `_` (`boss_phase` to
  `BossPhase`); a member keeps the field's name. `(@cxx_name N)` overrides either.
- **Three writers,** deterministic for a set: `write_view_header` (the struct, with
  `kShapeName` as `view_text` and `kShapeDigest` from `view_digest`; it includes
  `<baker/view.hpp>`, `<baker/curve.hpp>` only for a curve field, and the struct headers
  of the shapes it nests), `write_view_reader` (the `ViewReader<T>` of D279's form, with a
  `kRequired` table and `first_missing`, and the `Convert<T>`; it includes the nested
  readers), and `write_views_umbrella` (every struct header and `kViews`, a `ViewInfo` per
  view). The file names are `<shape>.hpp`, `<shape>_read.hpp` and `views.hpp`.
- **Golden files.** `tests/shape/views/` holds the three writers' output for the model
  shapes (`vec2`, `move`, `scalars`); the shape tests compare, and rewrite them under
  `BAKER_UPDATE_GOLDEN=1`. The data tests and `bench_lookup` read through those headers,
  so the generator's output is also the code the runtime tests exercise, and
  `tests/support/view_move.hpp` is gone.
- **Costs.** Tool path only. The generated reader is D279's: no interning, no static
  guards, nothing allocated.

## D281. Views, step 5: the project's `(views ...)`, `baker_bake --views`, and `baker_generate_views`

*`dev/views-plan.md` step 5, with its Q1 as the owner answered it.*

- **The project file** gains `(views (layers core content) (shapes item) (namespace
  game::data))` (`ProjectViews`): the contract layers, bottom to top, which must be the
  project's own and neither `dev_only` nor under `(when COND)` (a located error otherwise);
  views besides those marked `(@view)`; and the namespace, `baker_views` by default.
- **`baker_bake --views OUT_DIR --project FILE [--depfile FILE] [--stamp FILE]`** reads the
  contract layers through a session set up as the project's (`open_project`'s levels,
  include directories and defines), a directory layer as each of its `.dta` files sorted,
  then `contract_set`, `view_shapes` and the three writers. A header is written only when
  its text changed, so a tuning edit rebuilds nothing that includes it; the depfile names
  every file the reads touched (the tool wraps the session's reader to know), with the
  stamp as its target; the stamp is touched on success, so a build's rule is up to date
  while the headers keep their time stamps. Errors print located and exit 1.
- **`baker_generate_views(target PROJECT file [OUTPUT dir])`** in `cmake/BakerViews.cmake`:
  a custom command with the depfile, a target the game depends on, and the directory on the
  game's include path. `BAKER_BAKE_EXECUTABLE` names a host-built tool for a cross-compile.
- **`baker_bake` is built whenever the library is** (Q1), outside `BAKER_BUILD_TOOLS`, and
  links `baker::shape` when that is built (`BAKER_BAKE_VIEWS`); without it `--views` says
  so. Its two cache tests moved with it.
- **Tests.** `tests/views/project` is generated through `baker_generate_views` into
  `baker_views_generated`, which opens the project and reads a boss, a nested view, a
  listed view through `get<T>`, a content layer's field in the struct and a mod's in the
  tree only; `test_bake_views.py` runs the tool on a copy: every file written, the
  depfile's names, a second run rewriting no header, a tuning edit rewriting none and a
  layout edit one, and each refusal (a `#shape` under `#ifdef`, taken and skipped; an
  unknown listed shape; a `dev_only` contract layer; an unknown contract layer).
- **Costs.** Build time only: one tool run when a contract file changes.

## D282. Views, step 6: drift, reported by `check` and by the game

*`dev/views-plan.md` step 6.*

- **`shape::check_views(contract, compiled, report)`** compares the views a game compiled
  (the generated `kViews`) with the contract set: a view whose digest differs from its
  shape's is a warning located at the shape, one naming a shape the set lacks a warning,
  and, for a nameless view (a shipping build keeps no names, D256), a digest no shape's
  layout has. Each says to regenerate the views. **`shape::contract_roots(cfg, layers)`**
  gives `contract_set` its roots from a running Config: a file layer's own file, or every
  file the stack read under a directory layer.
- **The host kit.** `CommandHooks::views` is the game's `kViews`; `check` re-reads the
  project for its `(views (layers ...))`, builds the contract set and reports drift as shape
  warnings, printed `view warning:`, or as shape errors under `check --baker-strict-views`
  (`CommandLine::strict_views`), which a farm sets. A game that registers views against a
  project naming no contract layers gets one warning saying so. No JSON field is added:
  `baker.check/1.5`'s `shape_warnings` and `shape_errors` carry them, by their message.
- **The game, in development,** calls `contract_roots`, `contract_set` and `check_views`
  after its load and sends the warnings where it likes; `examples/content-tables` shows it
  (step 7). Nothing of this runs unless the game asks: a Config pays nothing.
- **Tests.** The host test game is built with `baker_generate_views` over its stack and
  registers `host_game::kViews`; `test_commands.py` edits the stack copy's shape layout and
  sees the warning, then the error under the strict flag. The shape tests cover each
  message and `contract_roots` over a file layer and a directory layer.

## D283. Views, step 7: the example, the docs, and what W1 costs a stack that uses none of it

*`dev/views-plan.md` step 7, and the end of W1 (D269). The owner asked for views on
2026-10-31; steps 1 to 7 are D277 to D283.*

- **`examples/content-tables`**: a fighters table whose shape is `(@view)`, generated by the
  build (`baker_generate_views` in `examples/CMakeLists.txt`), read one record at a time and
  as a whole table, with the content layer's field a member, a `(@view no)` command left in
  the tree, the drift check after the load, and a wrong-typed value as a located error. The
  docs: `docs/language.md` (Views: a C++ struct from a shape), `docs/cookbook.md` (Views in
  the build), the README's feature list, `docs/tools.md` and `docs/check-json.md` for the
  kit's flag. The stacks adopt views when a stack wants one; none was changed.
- **Generated headers say `// clang-format off`**, since CI formats every tracked source
  and the golden copies are tracked; a project that formats its build tree is spared too.
- **The view rows** moved into `bench_view` (`tools/bench_compare.py --bench view`) and
  `bench_lookup.cpp` went back to its 0.7.0 text: with the view rows in it, its `try_find`
  rows read +50% (6.5 to 9.7 ns) and +55% at 1,000 children, on a library whose lookup
  counts 209 instructions on both commits. A benchmark's translation unit is part of what
  it measures; long-lived rows keep theirs. `bench_view` (GCC 13 -O2, this machine):
  `read_view<Move>` 86.8 ns, `read_view<Scalars>` 41.9 ns, the five finds 37.3 ns (D279).
- **The no-cost rows,** `tools/bench_compare.py --base b515446` (0.7.0), 7 runs a side on a
  quiet machine for `lookup` and `layers`, 5 for `layers_shape` and `cache` while the
  matrix built in another checkout (their ranges show it; `cache`'s rows span 5x within a
  side and are not read):

  | benchmark | row | 0.7.0 | W1 | change |
  |---|---|---:|---:|---:|
  | lookup | try_find (array), avg | 6.45 ns | 6.5 ns | +0.8% |
  | lookup | find_float, avg | 10.3 ns | 10.3 ns | -0.2% |
  | lookup | try_find, 1000 children, linear | 197.7 ns | 199.6 ns | +1.0% |
  | layers | read_string | 72.2 us (71.8–72.4) | 76.7 us (76.3–77.0) | +6.2% ** |
  | layers | push_layer_text, no policy | 171.8 us | 177.8 us | +3.5% ** |
  | layers | push_layer (tree), no policy | 97.9 us | 98.0 us | +0.1% |
  | layers | check_layer (tree) | 353.6 us | 359.7 us | +1.7% ** |
  | layers_shape | push_layer (tree), no policy | 316.0 us | 308.1 us | -2.5% ** |
  | layers_shape | check_layer_text | 706.1 us | 703.8 us | -0.3% |

  `tools/count_instructions.py --base b515446`: `lookup` 209 = 209, `merge` and `check`
  unchanged, `lookup_text` 372 to 380 (+2.2%), `parse` 1,874,727 to 1,894,330 (+1.05%).
- **A regression, recorded and not yet isolated.** Reading text costs about 1% more
  instructions and 4 to 6% more time. W1's only change on that path is D278's: a
  `Vec<SkippedShape>` in the session's state, and one string compare per directive inside
  a skipped `#ifdef` branch, which the benchmarks' texts do not have. Neither explains 20,000
  instructions per 16 KB parse, so the cause is to be found with cachegrind's per-function
  counts before W3 touches the parser again (`baker-gaps.md` 45). Accepted for W1: a merge,
  a lookup and a check cost what they did, and no shipped read runs per frame.
- **For the next release's changelog.** "**New: views.** A shape marked `(@view)` generates
  a C++ struct, its reader and a digest of its layout, so a table's layout is written once,
  in the data: `baker_generate_views(target PROJECT baker-project.dta)` in CMake runs
  `baker_bake --views` whenever a contract file changes, `read_view<T>(cfg, path)` reads a
  record with located errors, and `check` reports a struct compiled against another layout
  (`--baker-strict-views` fails on it). `(@view no)` keeps a field in the tree, `(@cxx T)`
  picks a member's C++ type, `(@cxx_name N)` a name; the project file's `(views (layers
  ...) (shapes ...) (namespace ...))` names the contract. `baker.shapes/1.6` carries the
  words. `baker_bake` is built whenever the library is; `BAKER_BUILD_TOOLS` keeps the rest."

## D285. A row's values one node each, and the list a verb changes below it

*From the editor integration's requirement note 0028, which the owner chose to build.* What
a layer changes, row by row, packed each row's values into one node: itself for one value,
an array for several. So `(aim (0 0))`, one value that is an array, and `(aim 0 0)`, two
values, came back the same, and `(moves #append (jab2 (startup 3)))`, one operand, read as
two values. And under a verb, `below` held only the untagged children of the list below, so
for a list of records, `(moves (jab ...) (heavy ...))`, it was empty and had no source,
though the verb appends to those two records. A tool writing a pin, counting a row's
operands, or showing `(jab heavy) #append jab2 -> (jab heavy jab2)` had nothing to go on;
the most common list a game appends to, moves, items or waves, showed nothing below it.

- **`RowValues`.** `LayerEffectEntry::values` and `below`, `ExplainEntry::values` and
  `DiffEntry::a` and `b` are a `RowValues`: the values one node each (`nodes()`, `size()`,
  `[i]`, iteration), held as one node, the value itself or an array of several, and a flag
  that says which. The owner chose replacing the packed node over keeping it beside a list.
  A `List<Node>` and then a `ValueList` (eight nodes inline) were tried first: they cost the
  layer check 21% and 15% more instructions, an allocation or sixteen node constructions and
  destructions for each entry and its copy; `RowValues` costs what the packed node did.
- **The list a verb changes.** Under `#append` or `#drop`, `below` is the list the verb
  applies to, every child up to the metadata, records too, as the merge appends after it
  and drops from it (`list_nodes`, `below_nodes`), and `below_source` is the row of the
  topmost layer that wrote that list (`supplier(..., list)`), as it is for a list of numbers.
  A layer check reads the same through its finder. A row's `stale` flag, the check's
  warnings on an `#append` of a value already there or a `#drop` of one that is not, and
  the push-time warnings read that list too, so a `(@was ...)` pin on a list of records and
  an appended record that is already held are now judged against the records.
- **Printing.** `to_string(const RowValues&)` in `<baker/std_interop.hpp>` writes the values
  as a row does, `0 0` or `(0 0)`, `()` for none. The console's replies write one child a
  value, `(value (0 0))` against `(value 0 0)`; their JSON projection stays lossy by design,
  and the reply's `text` is the authority. `config.get` keeps its packed result. The host's
  `diff` and `--baker-rows` print the list under a verb in parentheses, `(coin gem) ->
  #append ruby`, and other values one after another.
- **Costs.** `tools/count_instructions.py` against main: `check` 3,574,192 to 3,573,454
  (-0.02%), `check_pinned` 4,051,827 to 4,062,494 (+0.26%, the pin now read against the list);
  `lookup_text` 380 to 372 and `set` 686 to 678, neither of which this touches; every other
  case unchanged.
- **Tests.** `test_layers.cpp`: a one-tuple and two values told apart in `layer_effect`,
  a record as one operand, the list of records below an `#append` with its source, a
  `#drop` from a check, `explain` and `diff`; a pin and an append judged against a list of
  records. `test_config_tools.cpp`: the console's `(value (0 0))` and `(value 0 0)`. The
  existing expectations of packed text changed to the values one after another.
## D284. Identity, step 1: `(@id ...)`, `RecordId`, `find_by_id` and `id_validator`

*`dev/identity-plan.md` step 1, the first of W3 (D270). The plan's open questions, answered
by the owner on 2026-10-31: the ID is a bare symbol whose first digit is a letter (not a
string, which the plan recommended for never being mis-lexed or interned; the owner took the
bare form, with a symbol a record interned for good); duplicates are a validator's errors,
not a load failure; `@renamed_from` is never applied at load; `rename` writes files as
`format --baker-write` does.*

- **The form.** `(@id b3c9a7e5f214d68a1e2c3b4d5e6f7081)`: 32 lowercase hex digits, the first
  `a` to `f`. The letter first keeps the token a symbol: an all-digit one is "out of 64-bit
  range" to the lexer and digits-`e`-digits a float. `RecordId::parse` accepts that form
  alone, `write` gives it, and `valid()` says whether an ID's top nibble allows it, which
  minting (step 3) guarantees.
- **`<baker/record_id.hpp>`** reaches `<cstdint>`, `<optional>` and `<string_view>`;
  `Array::record_id()` reads a record's `(@id ...)` (empty for none or malformed);
  `find_by_id(root, id, &path)` walks the tree for the record, for tools; `@id` and `@aka`
  are known metadata words, and `without_metadata` keeps them (D265): shipped overlays
  resolve by them.
- **`baker::id_validator()`** walks the merged tree at every merge, collects the IDs, and
  reports a malformed `(@id ...)` and two records sharing an ID (located at the second,
  naming both paths and the first's file and line, and the command that re-mints). The kit's
  `Live` adds it beside the shape validator, so `check` and the loop report; a Config pays
  nothing unless it adds it. Where the plan said the load would fail (the spec's "error at
  load"), the owner chose the validator.
- **Costs.** None on a merge, lookup or reload without the validator. With it, one walk of
  the tree per merge, as the shape validator already does; measured with step 6's rows.

## D286. Identity, step 2: aliases, `(@aka old)`

*`dev/identity-plan.md` step 2.*

- **The merge finds a renamed record on a miss.** A keyed child the lower array lacks is
  looked for among its children's `(@aka ...)` values, and merges into the one that answers
  to it, which keeps its new key (the incoming array is never shared as the result on such
  a hit). Both lookup paths, the scan and the index past 32 keys, take it.
- **Gated by what the reads counted.** The parser counts the arrays it closes that carry an
  `(@aka ...)`; a layer records whether its read made any (or was replayed from a cache,
  which parses nothing, and counts as having them); the Config's `MergeScratch` carries the
  OR of its enabled layers' flags to every merge, and a `LayerChecker` copies it. So a stack
  with no alias pays one bool test per miss, and nothing else. The marker bit (`kHasMarker`)
  was not reused: its three users run verb-and-pin work (a dev-only check merge, per-leaf
  staleness, `without_markers`' rebuild) that an alias must not trigger.
- **`key_of` through an alias.** `shape::check`'s per-table index holds the keys first, then
  each record's aliases, so a key wins; a key that resolved through an alias is listed in
  `Report::aliases_used`. `id_validator` reports a key that is also a sibling's alias, at
  the key, naming both.
- **Provenance follows the alias.** A per-layer lookup (`supplier`, `source`, `explain`,
  `layer_effect`, a candidate check's finder, write-back's `row_at`) resolves a path in a
  layer's own tree through `detail::resolve_in_layer`: a segment the layer lacks is retried
  with the aliases of the merged record at that prefix, so `source("player.speed")` names
  the layer that wrote `(hero (speed 4))`, and `explain` and the console's `config.get`
  see the value it set. The retry runs only on a miss, and only while a layer has aliases.
  A record's own `(@...)` children are never fields to the shape check, which had reported
  `@aka` as one.
- **`check` lists an alias nothing names** as a finding: no `key_of` resolved through it and
  no layer's own tree holds it as a key (a layer retuning by the old key counts as a use).
- **Costs.** None on a merge without aliases; with them, a scan of the lower array's
  children's metadata per missed key. Step 6 measures the push rows.

## D287. Identity, step 3: `(@renamed_from old)` and `format --baker-mint-ids`

*`dev/identity-plan.md` step 3.*

- **The shape remembers a field's old names.** `(hp int (@renamed_from health))` on a
  field; declared again, a field keeps the old names it had and adds the new list's. An
  old name that is a field's name now is a declaration error, as is the field's own name.
  `Shape::renamed(old)` finds the field; `baker.shapes/1.7` adds `renamed_from` to each
  field (step 5's bump becomes 1.8).
- **A record spelling the old name is checked as the field.** The checker's unknown-tag
  branch tries the shape's renames before warning: the value is checked against the field,
  the field counts as present, and the spelling is a warning naming both names, or an error
  when the record has the new name too (then the old value reaches no reader). On the
  merged tree, "both" also arises from a base renamed and an overlay not yet formatted,
  which is the case worth an error: the overlay's value is lost until `format` runs. Each
  spelling is listed in `Report::renames` with its file and line.
- **The generated reader takes either spelling**: an old name is a second `case` label of
  the field's, so the switch is one more label and one more compare on that field only. The
  digest does not move (a layout is what it was), so a rename is not drift.
- **`format` rewrites in the text.** The kit checks each enabled layer's own tree against
  the stack's shapes (not the merged tree, so an overlay's spelling is found beside the
  base's), takes the renames, and resolves each to the bracket of that file and line whose
  tag spells the old name, through `read_structure`: a token edit, then the layout. A row's
  path, `(/player.hp 5)`, is not a tag the structure spells, so it stays as written, and
  `check` keeps warning. Named files without a loadable stack are laid out and nothing
  more. `baker.format/1.1` adds `rewrites` to each file, and `--baker-check` lists a file
  a rename would change.
- **`--baker-mint-ids TABLE`.** Each record of the table (a path from the root; its direct
  array children, metadata aside) gets an `(@id ...)` after its key when it has none, or a
  fresh one when another record of the table already carries its ID (a copy), in the
  lowest enabled layer that holds the record, where it is declared; an overlay's record is
  never minted. The ID comes from `std::random_device` in `baker::host`, 128 bits with
  the top nibble forced to `a`–`f`; the library mints none (plan §2.7).
- **Tests.** The shape tests: the declaration forms and their errors, the three spellings
  (warned, errored, range-checked under the old name), the renames list, the JSON. The
  golden readers carry a renamed field, and the data tests read `(hurt 7)` as `damage`;
  the views project's golem is spelled by its old name. The kit's tests rename across the
  base and an overlay, count rewrites under `--baker-json`, and mint over a record without
  an ID, a copy, and an overlay. Full matrix green (recorded below).

## D288. Identity, step 4: `rename`

*`dev/identity-plan.md` step 4.*

- **`rename OLD NEW [--baker-write]`** in the host kit: the record at path OLD takes the key
  NEW in the lowest enabled layer whose own tree holds it by that key (the declaring
  layer), keeps OLD as `(@aka OLD)` after its last child (or in its `(@aka ...)`), and gets
  an `(@id ...)` after its key if it has none; every `key_of` value naming it, in every
  enabled layer, is rewritten. An overlay's own record keeps the old key: the alias
  resolves it, and the overlay may be one the stack does not own. Without `--baker-write`
  the edits are listed, one a line, and nothing is written.
- **The references come from the shape library:** `shape::key_uses(tree, shapes)` lists
  every `key` value and list-of-keys element the checker reaches, with the field's table
  as written; the kit keeps those whose table path spells OLD's and whose key is OLD's.
  An overlay's tree is listed alone, where the table is absent, so nothing is checked and
  the use is still found.
- **Edits are token edits over the structure,** as `format`'s rewrites are (D287): a
  record's bracket found by its file, line and tag; a value token inside a field's bracket
  by what it spells. A want no bracket spells (a record a row's path made, a macro's
  expansion) refuses the whole rename, naming the place, and nothing is written. The
  source map was not needed: the text's own structure says where a token is, and a record
  assembled by `#include_dir` is edited in the file that holds it, which is right.
- **Refusals:** NEW already a sibling's key or alias; OLD not in the stack; OLD declared by
  no layer's own file by that key (built in code, or named through an alias); NEW not one
  symbol. Shipping builds refuse the command, as `diff` and `promote`.
- **Tests:** the kit's, over the test stack with a `key_of` field, a list of keys and an
  overlay naming the record: the dry run's listing, the written files, `check` clean after,
  the overlay merging by the alias, and each refusal.

## D289. Identity, step 5: `(asset KIND)`, the project's `(assets ...)`, and `assets`

*`dev/identity-plan.md` step 5.*

- **A field type, not a metadata word.** `(asset KIND)` and `(list (asset KIND))` on a
  shape field, read beside `(key_of TABLE)`; the value is a string, relative to the
  project file's directory. The view member is a `std::string_view`, read as a string is;
  the digest spells `asset(KIND)`, so a kind change is drift, as a type change is. The
  project file's `(assets (mesh ".glb" ".fbx") ...)` declares the kinds, each with the
  extensions it takes, dotted; none takes any file. `baker.shapes/1.8` adds `"asset"` as a
  type and `asset`, the kind, to each field.
- **The shape set carries the kinds, when told.** `Set::add_asset_kinds` from the project;
  the checker then reports a kind the set lacks and an extension the kind does not list, at
  the field. A set never given kinds (the validator's, which has no project) checks only
  that the value is a string: `check` and `assets` give the kinds, so the kit's loop does not
  report every asset field of a stack whose project it never read, which it had, on stderr,
  in every command.
- **Existence is a directory listing.** `shape::asset_uses(tree, set)` lists every value
  the checker reaches with its record's path and ID (the checker now keeps the instance it
  is in, for the ID). The kit joins each target with the project's directory and lists the
  directory once per run through the host's lister (`CommandHooks::list`), else the disk's
  (plan §2.8: no new hook); a file the listing lacks is a shape error in `check`, with its
  path, and `exists: false` in `assets`, which exits 1.
- **`baker.assets/1`** (`docs/assets-json.md`): `root`, and one edge per value, sorted by
  file, line, path: `from` (`file`, `line`, `path` dotted, `id`), `field`, `kind`,
  `target`, `exists`. The merged stack is listed, so an overlay's replacement is the edge.
- **Tests.** The shape tests: the two forms, the four errors (kind undeclared, extension,
  not a string), the uses with path and ID, the JSON. The kit's: the test stack names
  `assets/hero.glb` from the player's `(model (asset mesh))`; `assets` lists it as found;
  an overlay naming a missing file is `exists: false`, exit 1, and fails `check`; an
  extension the kind lacks and a kind the project lacks fail `check`. Also skips the kit's
  `rename` test under shipping, where the command refuses (step 4's commit ran it there,
  one failing test in that configuration; step 4's matrix was otherwise green).

## D290. Identity, step 6: the example, the docs, the record, and a merge fix the rows found

*`dev/identity-plan.md` step 6, the last of W3.*

- **The example.** `examples/content-tables` renames `heavy` to `slam` (its ID kept, its
  alias keeping the content layer's `(heavy (hint ...))` merging in), declares `startup`
  `(@renamed_from windup)` with wren's poke spelled the old way, and gives the jab an
  `(icon (asset texture))` the project's `(assets (texture ".png"))` governs; the output
  shows each. `docs/cookbook.md` has a section on the four moves; `docs/language.md`,
  `docs/tools.md`, `docs/reference-json.md` and `docs/assets-json.md` carry the rest.
- **The no-cost rows found a quadratic path.** `tools/bench_compare.py --base 31abe5a`
  (main, before W3) put "Config layer, cache_dir, fresh cache" at 7.2 ms on main and 204 ms
  after step 5 (ranges 2.7–15 and 29–387 ms): a layer replayed from a cache counted as
  having aliases (a replay parses nothing, so D286 assumed so), and the merge's miss path
  scanned the lower array's children per missed key, which for a wide layer whose keys
  are all new is quadratic. Two fixes, both in step 6:
  - On the indexed path (over 32 incoming keys) the aliases go into the tag index after
    the keys, one pass over the existing children, and a hit whose tag differs is the
    alias; the unindexed path keeps its scan, linear in the lower array a few times.
  - The cache's record carries `(aliases N)`, the count of the load, and a replay sets it;
    a cache written before counts as 1. The count is per top-level read (the parser resets
    it), which step 2's comparison with the previous read's count had got wrong: a layer
    with fewer aliases than the one below did not resolve by them. Tests cover both.
  After the fix the row is 6.74 ms on main, 6.88 ms here (its 5x ranges overlap).
- **The rows,** 5 runs a side on a quiet machine, medians (min–max), `**` where the
  ranges do not overlap:

  | benchmark | row | main (31abe5a) | W3 | change |
  |---|---|---:|---:|---:|
  | lookup | try_find (array), avg | 6.47 ns (6.42–6.53) | 9.6 ns (9.59–9.64) | +48.4% ** |
  | lookup | find_float, avg | 10.5 ns | 10.5 ns | +0.1% |
  | lookup | find<float>, avg | 9.36 ns | 11.9 ns | +27.1% ** |
  | lookup | find_float("key19"_sym) | 13.0 ns | 13.4 ns | +3.1% |
  | lookup | get<int>(Path), 4 segments | 22.2 ns | 21.6 ns | -2.7% ** |
  | lookup | try_find, 50 children, linear | 15.2 ns | 13.7 ns | -10.0% ** |
  | lookup | try_find, 1000 children, linear | 311.0 ns | 196.9 ns | -36.7% ** |
  | layers | read_string | 74.4 us (73.3–74.5) | 78.5 us (78.0–78.9) | +5.5% ** |
  | layers | push_layer (tree), no policy | 97.8 us | 96.0 us | -1.8% ** |
  | layers | push_layer_text, no policy | 176.6 us | 176.7 us | +0.1% |
  | layers | check_layer (tree) | 352.5 us | 350.7 us | -0.5% |
  | cache | Config layer, cache_dir, fresh cache | 6.74 ms | 6.88 ms | +2.2% |
  | cache | Config reload, unchanged small file | 2250 ns | 2256 ns | +0.2% |
  | parse | parse: 4.2 MB in | 28.2 ms | 29.7 ms | +5.4% |

  `tools/count_instructions.py --base 31abe5a`: `lookup` 209 = 209, `set` 685.5 to 678,
  `merge` 1,221,746 to 1,214,539 (-0.59%), `check` -0.14%, `lookup_text` 380 to 372,
  `parse` 1,894,330 to 1,897,732 (+0.18%: the alias test per closed array), the script
  cases unchanged, `frame` 192.8 to 197 (+2.2%, untouched code: layout).
- **What the rows say.** A lookup runs the same 209 instructions and reads 48% slower on
  the small array while reading 10 to 37% faster on the wide ones: the find loop's
  alignment moved, not its work (`baker-gaps.md` 47, to measure before W2 touches
  lookups). Reading text is +0.18% instructions and +5% wall, as W1's +1% instructions
  was +6% wall (gaps 45): the parser's wall time moves more than its count, and the
  cause is still to be isolated there. Merges, checks and reloads cost what they did.
- **Changelog lines for the next release.**
  - Identity: `(@id ...)`, 32 hex digits minted by `format --baker-mint-ids TABLE`;
    `Array::record_id()`, `find_by_id`, `id_validator` (two records, one ID).
  - `(@aka old)`: a renamed record answers to its old key in overlays and `key_of`;
    `check` lists an alias nothing names.
  - `rename OLD NEW [--baker-write]`: the key, the alias, the ID and every `key_of`.
  - `(@renamed_from old)` on a shape field: checked, read by views, rewritten by `format`.
  - `(asset KIND)` fields with the project's `(assets ...)`; `check` finds a missing file;
    the `assets` command writes `baker.assets/1`.
  - `baker.shapes/1.8` (`renamed_from`, `asset`); `baker.format/1.1` (`rewrites`); a
    cache records its alias count.
  - Fixed: none shipped (the quadratic alias merge never reached a release).

## D291. A layer over a list of same-tagged records: the check says it folds

*From the Godot integration's requirement note 0022, which the owner chose to build.* A list
written as records that repeat a tag, `(opening (build infantry) (build infantry) (build
tank))`, reads whole in the layer that writes it: the bottom of a stack is merged into an
empty tree, where the array is new and added whole. A layer above merges by tag, and a tag
finds the first child that has it, so the layer's `(build ...)` merges into the first of
the three, and a layer that restates the list in a new order folds every row into that one
record. The stack reads the old list. `check` said nothing, `layer_effect` and `diff` listed
only the first row (`leaves_of` takes each tag's first child), and an agent that reordered
a build order saw its layer pass, its scenario fail, and `diff` call the key unchanged.
Merging is unchanged: data in the field relies on it.

- **The warning.** A walk of the layer against the stack below it, at every key the two
  share (`folds`, in `config_check.cpp`):
  - the array below holds the tag more than once: a list of records, of which the layer
    reaches only the first. "'opening' below holds 3 (build ...), and the layer's merges
    into the first of them: a list a layer changes is written as plain values, restated
    whole, or extended with #append and #drop";
  - or the layer writes the tag more than once there, and those rows hold values, which
    overwrite one another in one record: "the layer writes 2 (a ...) in 'units', ...".

  `ErrorCode::Syntax`, located at the layer's first row with the tag, its path set
  (`opening.build`). Quiet for a key new to the stack (added whole), a table split across
  rows, `(items (bow 2))` and `(items (axe 3))`, whose rows hold no values and merge key
  by key as written, a row that composes or removes, and metadata. A warning, never an
  error, as the note asked.
- **Where.** `check_layer`, `check_layer_text` and `LayerChecker` add it to the report's
  warnings, so `warnings_refuse` refuses such a candidate. The core `check()` walks each
  enabled layer over the merge of those below it (one public `merge()` a layer, as the
  Config builds its root) and adds it to `CheckReport::warnings`, which the host's `check`
  writes. Not on a read or a push, and compiled out of a shipping build (`kShipping`), as
  the pin warnings are (D267).
- **What folded.** `LayerEffectEntry::folded` is the number of the layer's later rows with
  the row's tag in its array, which merge into its record (`leaves_of` counts them).
  `DiffEntry::folded_a` and `folded_b` give each layer's, and `diff` tells two layers apart
  when their folded rows differ though their first rows agree. The console writes `(folded
  N)` and `(folded_a N)`; the host's `diff` prints "folded N" and `--baker-rows` "N more
  folded into it".
- **Costs.** The walk asks each array once whether two children share a tag: the check's
  finder notes it while indexing a wide array below, a wide array of the layer's sorts its
  tag ids, a short one compares them pairwise, and only an array that repeats one is
  counted. `collect_leaves` sorts a wide array's tag ids the same way and needs no hash of
  them when none repeats, which the old first-row test always built. `tools/count_instructions.py`
  against main, Release: `check` 3,577,511 to 3,933,089 (+9.9%), `check_pinned` 4,070,995 to
  4,527,892 (+11.2%), every other case unchanged. A shipping build, which compiles the walk
  out: `check` 3,556,688 to 3,412,314 (-4.1%), `check_pinned` 4,049,412 to 3,907,780 (-3.5%).
  The first versions, a count of siblings a child, then a key table of each array below,
  cost the check 22 times and 2.4 times main's.
- **Not built.** The note's aside, the same warning for a bottom layer that declares such an
  array under a path a `#shape` or a tweak reads as a list, is left for when a host asks:
  nothing merges there, so nothing folds yet.
- **Tests.** `test_layers.cpp`: the bottom layer keeps its list; a reordering layer's
  warning, its text, path and line, and `folded`; a layer writing a record with values
  twice; six layers that stay quiet; the pushed stack reading the old list; `diff` telling
  apart two layers with the same first row. `test_config_tools.cpp`: `check()` over a
  stack warns at the mod's file, and is quiet without it.
## D292. Baked tables, step 1: the fix-up lists, `kAt`, and packed lists

*`dev/tables-plan.md` step 1, the first of W2 (D269). The plan's open questions, answered
by the owner before this step: Q1 the image is written by the kit's `bake` on the game's
binary; Q2 a non-literal view field reads as its default with a located error; Q3
`register_tables` in a generated `tables.hpp`.*

- **The seam between the library and the generated struct is a fix-up list.** Each
  generated view declares `static constexpr std::span<const ViewFixup> fixups()`, defined
  in its reader header (`<shape>_read.hpp`), where `offsetof` sees a complete type and
  `ViewReader<T>` exists: one entry per member that points outside the struct, by offset
  and kind (`Symbol`, `String`, `Curve`, `List` with its element type, `Int32`, `Float`,
  `Bool`, `Symbol`, `String`, `Curve` or `Struct`, and `sizeof(V)`; `Struct` with the
  nested view's own list and its reader behind a `ViewRead` pointer, `read_erased<V>`).
  A view with none returns an empty span and defines no array. With it the table builder,
  writer and loader are type-erased in `baker::data`: they never see `T`, only bytes, the
  list, and the reader pointers for nested views. The struct header stays light: a file
  that only names a view reaches no reader.
- **`kAt` and `kKeyed`** on the struct: the shape's `(@at ...)` as written (`*` kept) and
  whether it is keyed, so a table finds its records without the shape set at run time.
  `kAt` is data, not tool text, so shipping keeps it.
- **`ListView<V>::packed(elements, size)`** uses the word W1 reserved: a list over a
  table's converted `V[]`, read directly; `elements()` gives the span, empty for a list
  that reads from the tree. `at()` past the end is a located-free range error.
- **Golden headers** regenerated; the data tests read a packed list and check the lists
  the generator wrote for `move` against `offsetof` and `sizeof`.
- **Costs.** None at load or lookup: the lists are `constexpr` data the linker keeps only
  where a table is registered; a tree-backed list tests one word it tested before.

## D293. Baked tables, step 2: `Table<T>` in memory

*`dev/tables-plan.md` step 2.*

- **`Table<T>` is a handle, not a `Ref<const Table<T>>`.** The block is a type-erased
  `BakedTable` the Config owns through a `Ref`; `Table<T>` wraps that `Ref` and types the
  rows. The spec's `Ref<const Table<T>>` would have cast a `BakedTable` to a derived type it
  never was; the handle reads the same (`moves[i]`, `moves.index_of(...)`) and copies as a
  `Ref` does. `add_table<T>(cfg)` hands the Config a `TableSpec` (digest, `kAt`, `sizeof`,
  `alignof`, the fix-up list, an erased constructor and reader); `table<T>(cfg)` finds the
  block by digest, so shipping, which keeps no view names, reads the same way.
- **One block, two passes.** The builder walks the merged tree along `kAt` (`*` matching
  any tag) for the governing arrays, in tree order; each child array with a tag is a row.
  Pass one reads each record into a temporary row and measures the pool through the
  fix-up list (strings, curve points, list elements, nested views' own); then one
  allocation holds the header, the rows, the pool, each row's tags and ID, and the three
  indices; pass two reads each row in place and relocates it. A list's elements are
  converted once into a packed `V[]` (`ListView::packed`), a nested element read through
  the fix-up's reader and constructor.
- **The indices.** Keys: the FNV hash of a row's wildcard tags and key, sorted, verified on
  a hit against the row's own tags; an `(@aka ...)` adds an entry flagged as an alias
  whose key it keeps. IDs: sorted `(RecordId, row)`. Parents: `(last wildcard tag, first,
  count)`, one per governing array.
- **Rebuilt by identity, in `commit` and `apply_edits`.** A slot keeps the governing
  arrays it was built from; a new root that holds the same objects (the merge shares what
  it did not change, D75) keeps the block. A Config with no slot pays one empty test.
- **The generated reader reads on past a failed field.** `ViewReader<T>::read` kept
  returning at the first failure, which left a record's later fields at their defaults;
  now it keeps the first error, reads the rest, and returns false. `read_view` is
  unchanged for its callers (an error is an error); a table's row keeps every good field.
- **Tests.** The data tests build from the golden `move` and a new wildcard-free `item`
  view: rows, packed lists, nested views and curves relocated (a string's bytes are the
  table's, not the tree's), every `index_of`, `children_of`, a rebuild under a retune with
  a held handle keeping its block, stable then renumbered indices, a live edit at
  `apply_edits`, late registration, a second registration refused, a non-literal field
  with a located error, and a read that allocates nothing; the allocation gate builds and
  rebuilds a table through a counting allocator with no `operator new`.
- **Costs.** None without a registered table. Step 5 measures the reads.

## D294. Baked tables, step 3: `register_tables` in the generated `tables.hpp`

*`dev/tables-plan.md` step 3.*

- **`tables.hpp`,** written beside `views.hpp` by `baker_bake --views`: `register_tables
  (Config&)` calls `add_table<T>` for every view of a `(@keyed)` shape, reaching each one's
  reader header, and returns the first refusal. `views.hpp` stays the light header (plan
  Q3). A project with no keyed view gets a function that registers nothing.
- **The kit registers the game's tables.** `CommandHooks::tables` and `LiveOptions::tables`
  take the generated function; `Live::open` calls it before the load, and every command's
  Config has the tables. `Config::table_errors()` gives the last build's errors (a field
  that is not a literal), and `check` counts them as shape errors, so a record a table
  cannot read whole fails the check (plan Q2's second half).
- **Tests.** The views project registers through `tables.hpp` and reads its bosses (the
  golem's `hp` under its old name) and items; the bake test expects the file; the host
  test game registers its new `pet` table, and `check` fails on `(hp {heal})` with the
  record's path.
- **Also** a sanitizer finding of step 2's: relocating an empty string passed its null
  data pointer to `memcpy`; the copy is skipped for an empty view.

## D295. Baked tables, step 4: the stack image and the kit's `bake`

*`dev/tables-plan.md` step 4.*

- **A container, not a cache format bump.** `game.datb` is `MOIRA.IMG1`: a header (version,
  endianness, pointer size, section count, a hash of the file) and sections of two kinds,
  each named: a layer's tree as the bytes `write_cache` writes (the cache's format and
  loader untouched, a per-layer cache what it was), and a table's block. The plan's
  section directory inside a version-9 cache would have reached into `load`'s one-pass
  walk for little; a section holding a whole cache loads through `read_cache_bytes`, one
  copy into its arena.
- **A table section is the block with a relocation list.** The block's bytes as built,
  then, for every slot the fix-up list and the indices say holds a pointer or a symbol, a
  record: a packed list's data pointer, a string's bytes, a curve's points (through the
  curve's friend, `curve_access.hpp`, which the tree reader now shares), each as an
  offset; a symbol by index into the section's names. The header's own pointers are not
  relocated: the section records the rows', tags', ids' and indices' offsets, and the
  loader places a fresh header and sets them. The loader checks the digest, `sizeof(T)`
  and a hash of the fix-up list before it reads a byte, and every offset against the
  block, so a damaged or foreign section is refused with a reason.
- **`ConfigOptions::stack_image` and `open_project`.** With it set, `open_project` first
  calls `Config::push_image_layers`: the leading project layers the image holds are pushed
  from it as trees, each with its project options, with table builds held; then each
  registered slot takes the image's matching section or, with a warning naming why, is
  built from the tree. The layers after them push as today, and rebuild the tables they
  touch by identity (D293), since the image's trees are what they merge over.
- **`bake --baker-stack FILE`** in the kit: the project read, every layer not in `(views
  (layers ...))` left out of the load, the game's tables registered through
  `CommandHooks::tables`, the image written by `write_stack_image`. A table built with
  errors is not shipped: the bake fails on it. `CommandHooks::config` carries the
  `ConfigOptions` each command's Config is made with, so a game's `--image` flag can open
  commands from the image (the test game does).
- **Tests.** A two-layer project baked and opened from the image with an overlay above:
  the overlay's table rebuilt, the untouched one the image's with its strings, packed
  lists and symbols fixed up, keys and IDs found; an image lacking a view's table warns
  and builds it; a truncated image is refused; the kit bakes the test stack, opens `eval`
  and `check` from the image after the file changed, and refuses without the flag.

## D296. Baked tables, step 5: the assembly test, the benchmark rows, and the review

*`dev/tables-plan.md` step 5.*

- **The assembly test.** `tests/codegen/check_table_read.cmake` compiles a row read by
  index and a find by key to assembly: by index, six instructions and no call or branch
  (the handle's block, the rows pointer and row size, the multiply, the member's load),
  at most ten allowed; by key, one call, into the table's index. GCC and Clang, as the
  tweak read's test runs.
- **The rows,** `bench_view`, best of 7 within a run, three runs on a quiet machine, a
  table of 8 parents and 128 rows:

  | row | W2 |
  |---|---:|
  | table[i].damage, by index | 0.65–0.68 ns |
  | table.index_of("fighter3.move7"), a path parsed each call | 71–75 ns |
  | table.index_of(path), a Path held | 23–24 ns |
  | table.index_of(id), a record id | 6.9–7.4 ns |
  | table.children_of(fighter3), a parent | 12–13 ns |
  | the tree: try_get("fighters.fighter3.moves.move7").damage | 94–100 ns |
  | read_view<Scalars>, 5 fields (W1's reader, unchanged) | 38.9 ns |

  The text form of a path lookup parses and interns per call: a hot read holds the
  `Path`, the `Symbol` or the `RecordId`, or the index; the header and the docs say so.
- **The no-cost rows,** `tools/bench_compare.py --base 04c5052` (main after W3), 5 runs a
  side, medians (min–max): `try_find (array)` 9.56 to 9.54 ns, `find_float` 10.4 to 10.5
  ns, `try_find, 1000 children` 194.1 to 193.9 ns, `read_string` 78.9 to 75.9 us,
  `push_layer (tree)` 96.6 to 93.7 us, `push_layer_text` 175.0 to 168.1 us, `check_layer`
  361.4 to 354.6 us, `Config layer, fresh cache` 6.85 to 6.95 ms, `Config reload,
  unchanged small file` 2216 to 2208 ns, `parse` 28.3 to 28.2 ms, `read_view<Move>` 86.7
  to 85.3 ns. `tools/count_instructions.py --base 04c5052`: every case unchanged (`parse`
  1,897,732 = 1,897,732, `lookup` 209 = 209, `merge` 1,223,754 = 1,223,754) but `set`
  686 to 667 and `check` +0.01%. A Config with no table registered pays one empty test
  per commit, and the rows show it.
- **The review** (the TD skill over the design and the diff): the hot read is as the
  spec asked; the text-form lookup is the one hot-path string, now documented as the
  tool's form; `children_of`'s linear scan over parents and the 24-byte key entries are
  recorded as gaps 48 and 49; the image load copies each layer's cache into its arena
  and the table's block once, then one relocation pass, a load-path cost the cache
  already pays; the generated reader's read-on-past-failure adds one flag to a load-path
  function. Nothing to fix before the merge.
- **Also** the image test's wording under shipping, which keeps no view names.

## D297. Baked tables, step 6: the example, the docs and the record

*`dev/tables-plan.md` step 6, the last of W2.*

- **The example.** `examples/content-tables` registers its moves through the generated
  `register_tables`, finds `slam` by path and by its old key, and, given a file name,
  writes the contract layers and the table as a stack image and opens a second Config from
  it; its test runs in shipping builds too, where the image is what ships.
- **The docs.** `docs/language.md` (Tables: the handle, finding a row, rebuilding by
  identity, literals only, the image), `docs/cookbook.md` (the build's `tables.hpp`, the
  example), `docs/tools.md` (`bake`, `CommandHooks::tables` and `config`).
- **What W2 changed in the spec,** all recorded in the plan: `Table<T>` is a handle, not a
  `Ref` to a derived block (D293); the image is a container of caches and table sections,
  not a cache format bump (D295); the kit's `bake` writes it, not `baker_bake --stack`
  (plan Q1); `register_tables` lives in `tables.hpp` (Q3); a non-literal field reads as
  the default with an error (Q2).
- **Changelog lines for the next release.**
  - Baked tables: `Table<T>` over a viewed keyed shape's records, built from the merged
    tree at each change and read by index, key, path, ID and parent; `add_table<T>` and
    the generated `register_tables`.
  - The stack image: `bake --baker-stack` in the host kit, `ConfigOptions::stack_image`,
    `write_stack_image`.
  - Views carry `kAt`, `kKeyed` and `fixups()`; `ListView` reads a packed list; a
    generated reader reads on past a failed field.
  - `CommandHooks::tables` and `CommandHooks::config`.

## D298. Change records, step 1: the log and live edits

*`dev/changes-plan.md` step 1, the first of W4 (D269). The plan's open questions, answered
by the owner before this step: Q1 the log is opt-in beside the journal; Q2 undo is in
memory, files a transaction wrote stay written; Q3 a layer names a record by ID, and
renaming from a change set is deferred.*

- **The types** in `<baker/config.hpp>`: `ChangeRecord` (kind, dotted path, the record's
  ID, the whole old and new values as trees or null for absent, the layer written, the
  old value's `Source`, the time, and for a rename its old key) and `Transaction` (a
  sequence number, a name, a time, the records, the files written).
- **Opt-in beside the journal.** `set_change_history(n)` keeps the last `n` transactions
  in a ring, as the journal keeps its entries; off (the default), a `set` costs one test
  and keeps D93's contract (the test: 100 edits on the fast path, no allocation). On, a
  `set` copies its old and new values into trees of their own from the Config's allocator
  (the gate's new case: a Config with the log on reaches no `operator new`).
- **What step 1 records.** A `Set` from `put` (the whole old value, from scratch or the
  stack, with its source), from the fast path, and from `clear_scratch` (the edit's value
  gives way to the files', the writer being the layer that stands). Each is its own
  transaction named `set` or `clear_scratch` unless one is open: `begin_transaction`
  names it and nests, `end_transaction` closes it, and an empty one is dropped.
- **Tests.** The log off then on; a seven-node value kept whole; a value the stack lacked
  with no before; nesting; the ring; `clear_scratch`; the allocation contracts.
- **Costs.** None with the log off beyond one test per edit; steps 5 and 6 measure.

## D299. Change records, step 2: a commit's records

*`dev/changes-plan.md` step 2 (W4, D269), after D298.*

- **The walk.** `Config::Impl::commit` keeps the root it replaces and, with the log on,
  walks it against the new one (`record_commit`): a subtree that is the same object in both
  (the merge shares what it did not change, D75) is not entered. A keyed child in the new
  root alone is `Add`, with its whole subtree as `after` and the layer that supplies it; one
  in the old root alone is `Remove`, with its subtree as `before`; one in both whose own
  values (the nodes that are not keyed children) differ is `Set` at its path, and the walk
  goes on below it. A removed child and an added one at the same parent that carry one ID,
  or whose added one's `(@aka ...)` names the removed key, are one `Rename` at the new path
  (`renamed_from` the old key, `before` the old record, `after` the new). The keys both roots
  hold, a renamed one under its new name, in another order make a `Reorder` at the parent,
  with both parents. The transaction is named by the commit's trigger (`layer`, `reload`,
  `restore`, `defines`, `write_back`), or is the open one.
- **The layer and the verbs.** A record's `layer` is the highest enabled layer whose row
  composes the path (`#append`, `#drop`), else the one the path's source names. With a
  composing row, the `Set` becomes `Append` or `Drop` with the row's operand as `after`:
  `(list #append 4 5)` over `(list 1 2 3)` is `Append items.list (1 2 3) → (4 5)`.
- **Live edits reach the root at once.** With the log on, `set` and the fast path call
  `apply_edits()` after their edit, so the root the next commit walks against holds what
  the stack read; off, the merge stays lazy as before. `clear_scratch` no longer records
  its own `Set`: the commit's walk does, and `clear_scratch` marks those records' source as
  scratch.
- **Write-back and promotion** are one transaction each, named `write_back` and `promote`,
  carrying the lines they wrote (`WriteReport::written`); a promotion of scratch whose
  values the file now supplies has no records, only the lines.
- **Tests.** A pushed and a removed layer (`Add`, `Remove`, `Set`, a shared subtree not
  walked); a text layer replaced with a rename by ID, one by alias, and the order changed
  (`Rename` ×2, `Reorder`, no `Add` or `Remove`); `#append` and `#drop`; a write-back and
  a promotion with their lines; the allocation gate over a push and a removal with the log
  on (no `operator new`). D298's EASTL build had passed a span's iterators to `assign`, which
  EASTL refuses; pointers now.
- **Costs.** With the log off, one test per commit; step 6 measures the rest.

## D300. Change records, step 3: undo and redo

*`dev/changes-plan.md` step 3 (W4, D269), after D299.*

- **Per transaction, in memory** (the owner's Q2). The log keeps, with each transaction,
  the Config's state after it, as `snapshot()` keeps one: the layers (trees shared), their
  toggles, and a copy of scratch (D133's cost, twice per transaction with the log on: once
  kept, once as the next one's before). The state before a transaction is the state after
  the one before it (every change in between was recorded), or the one the log began at,
  kept by `set_change_history`. A snapshot taken when a transaction opens would be wrong:
  a commit and a `set` record after they change the data.
- **`undo()`** restores the state before the latest applied transaction, as `restore()`
  does, without recording (the log is quiet through it), and marks the transaction
  `undone`; **`redo()`** restores the state after the latest undone one. A new transaction
  after an undo drops the undone ones. NotFound with nothing to undo or redo; Refused with
  the log off; shipping refuses both. The journal marks what an undo drops as reverted, as
  a restore does.
- **Files stay written.** Undoing a promotion returns the old trees under scratch's edit in
  memory; the file keeps the promoted value, the transaction's `written` names it, and a
  reload reads it as written (tested).
- **What an empty transaction leaves.** A change that records nothing (a layer toggled
  with no value changing) is dropped, and its state rides with the next transaction's
  undo. Acceptable: the log records what the stack read.
- **The console.** `config.set_change_history N`, `config.undo`, `config.redo`; each
  command that changes the data (`config.set`, `config.clear_scratch`, `config.toggle`,
  `config.reload`, `config.restore`, `config.write_back`, `config.promote`) is one
  transaction named after it.
- **Tests.** Undo over a set, a drag as one step, a push, a promotion (the file as written,
  the memory as before); redo; the chain dropped by a new change; the ring's reach; the
  console's commands as transactions.

## D301. Change records, step 4: `baker.changes/1`

*`dev/changes-plan.md` step 4 (W4, D269), after D300.*

- **`tools::write_changes_json(cfg, sink)`** (`<baker/tools/layers.hpp>`, beside `diff`
  and `explain`): the log as one object, `{"schema": "baker.changes/1", "transactions":
  [...]}`, each transaction with `id`, `name`, `time_ns`, `undone`, `written` (file and
  line) and `records`, each record with `kind` (`set`, `add`, `remove`, `rename`,
  `reorder`, `append`, `drop`), `path`, `id`, `renamed_from` (a rename only), `before` and
  `after` as Baker text or `null`, `layer`, `source` and `time_ns`. `docs/changes-json.md`
  documents it; versioning as `check`'s.
- **A write-back and a promotion record the layer they wrote into.** The merged tree need
  not change when they run (the layer above, or scratch, supplied the values already), so
  the commit's walk found nothing. Their transactions now walk the target layer's tree
  before and after the write, every record's layer and source being the target; a promotion
  walks the tree it planned (the local copy re-read against the planned text), which is the
  same whether the files are written or the writer only captures them.
- **The kit's `promote --baker-json`** turns the log on for one transaction, promotes, and
  writes that transaction: without `--baker-write`, the Config's writer accepts and drops
  each file, so the records and lines are what the promotion would make and nothing is
  written (the same dry run `--baker-patch` does, without the diff); with it, the files are
  written and the transaction says where. The exit status is the promotion's.
- **Tests.** The writer over an empty log, a live edit, a replaced layer with a rename, and
  an undone transaction (the text checked); the kit's dry run and written run on the test
  stack, read back with Python's `json`.

## D302. Change records, step 5: a layer names a record by its ID

*`dev/changes-plan.md` step 5 (W4, D269), after D301; the owner's Q3.*

- **Through the alias path.** A keyed child of a layer whose tag is a record's ID merges
  into the lower record that carries that `(@id ...)`, as a child keyed by an alias merges
  into the renamed record (D286): the record keeps its key, and the layer's values land in
  it. The parser's count of arrays with an `(@aka ...)`, which the merge reads to know
  whether a miss is worth a second look, now counts an `(@id ...)` too; the cache's
  `(aliases N)` record carries it, so a replayed layer knows. The indexed path (a parent
  past 32 incoming keys) adds each child's ID symbol to the index beside its aliases, one
  pass; the linear path parses the missed tag as an ID once and compares it to each
  child's ID symbol as written (`detail::id_symbol`), no `RecordId` parse per child. A tag
  that spells an ID no record carries is a new record, as any key is.
- **Provenance follows the ID** as it follows an alias (D290): `resolve_in_layer` respells
  a segment the layer lacks by the merged record's ID, so `source()` and the checker name
  the overlay's line.
- **The record is not renamed from a change set** (Q3): `promote` writes values, and the
  kit's `rename` renames; an agent runs it as a command of its own.
- **Tests.** An overlay by ID, by alias and by key together; the key kept; provenance by
  ID; a new record from an unknown ID; `check_layer_text` over an ID-keyed overlay; the
  indexed path over a 40-record table addressed wholly by ID.
- **Also.** clang-tidy findings the full matrix found in steps 3 and 4 (an assignment in a
  condition, two escaped literals, a const that prevented a move, a move of a copy-only
  snapshot), fixed here before the merge.
- **Costs.** A stack with no alias and no ID pays nothing new; one with IDs and no alias
  pays the alias scan on a miss it did not pay before. Step 6 measures the rows.

## D303. Change records, step 6: the example, the docs and the record

*`dev/changes-plan.md` step 6, the last of W4 (D269). W4 is done: D298 to D303.*

- **The example.** `examples/content-tables` pushes an agent's change set that names
  `slam` by its ID, checked under the default policy, logged, promoted into the content
  layer through a writer that keeps the text (the kit's dry run), and undone twice: the
  log's transactions print as `layer: ...slam.damage (12) -> (14) in change-set`,
  `promote: ...heavy.damage none -> (damage 14) in content` (the content layer spells the
  record by its alias, so that is where the value lands) and the line written; after the
  undo the table reads 12 again and the layer is gone. Tested in development builds.
- **Three things the example found.**
  - A promotion of a change set spelled by ID or alias wrote a new record keyed by the
    ID: `promote` planned the source layer's own spelling. Its paths are now the merged
    tree's (`collect_paths` respells a segment by the record's alias or ID), and `plan`
    finds the target's row by the merged record's alias or ID when the target spells it
    so. Tested both ways: by ID into a layer that spells the record by alias, by alias
    into one that spells it by key.
  - A stack image's layers lost their aliases: a section was written without a record, a
    tree pushed from one counted none, and the image's merge put a renamed record's old
    key beside it (the example's image read five moves, since W2). A section's record
    now carries the count (`SessionAccess::set_recorded`, an empty record but for it), an
    image load sets the flag from it, and a tree pushed by `push_layer(name, Ref<Array>)`
    walks once with an early exit (`detail::has_identity`), which an image load skips.
    The example's image grew from 6,272 to 10,112 bytes with the records. Tested over a
    tree layer and an image.
  - The example tests' regexes were lists: a `;` in the expected text split the
    `PASS_REGULAR_EXPRESSION` into alternatives, and the first one matched, so the test
    passed whatever followed. `[;]` now, checked against the output through CMake's own
    engine.
- **The hot path.** `set` with the log off had gained 69 instructions (675 to 744): a
  `Vec` built on the path and the record's call made before the test. The `Vec` is an
  `optional` made only with the log on and the call sits under the test:
  `tools/count_instructions.py --base 6a69f7f`: `set` 675 to 693 (+2.7%, the test and
  the `apply_edits` branch), `merge` 1,223,754 to 1,225,760 (+0.16%, the root kept
  across the merge for the walk), every other case unchanged (`parse` 1,897,732,
  `lookup` 209, `check` +0.04%).
- **The no-cost rows,** `tools/bench_compare.py --base 6a69f7f`, 5 runs a side, medians:
  `try_find (array)` 8.22 to 5.46 ns and `find<float>` 10.2 to 7.96 ns (the loop's
  alignment moved again, gap 47), `try_find, 50/200/1000 children: linear` 11.6 to 13.3,
  46.3 to 67.5 and 170 to 236 ns (see below), `find_float("key19"_sym)` 11.8 to 11.4 ns,
  `get<int>(Path)` 18.4 to 18.7 ns, `read_string` 66.7 to 65.3 us, `push_layer (tree)`
  80.8 to 84.3 us (the identity walk, D303), `push_layer_text` 149.7 to 149.0 us,
  `check_layer_text` 429 to 430 us, `Config layer, text` 16.6 to 17.9 ms (its range 7.3
  to 27.8 ms), `Config set, a scalar in scratch` 65.1 to 66.5 ns (the +18 instructions),
  `Config reload, unchanged small file` 1799 to 1820 ns, `read_view<Move>` 74.6 to 75.6
  ns, `table[i].damage` 0.59 ns both, `table.index_of(id)` 6.29 ns both, `children_of`
  11.8 to 13.6 ns, the tree's `try_get` 86.0 to 92.3 ns, `handle_all` 335 to 363 ns,
  `parse` 25.4 to 25.1 ms. The script and task rows are within noise. The wide `try_find` rows moved
  without their code: `try_find` is inline and untouched, and both benches under
  cachegrind execute the same 53,928,000,032 instructions in it (the new side's wide rows
  run 2 to 4% faster there). Code layout, as gap 47 records; the instruction counts above
  are the measure.
- **Docs.** `docs/cookbook.md` (the log, undo and redo, the console commands),
  `docs/tools.md` (the development row, `promote --baker-json`, the documents list),
  `docs/language.md` (a record named by ID), `docs/changes-json.md`; gaps 46 (IDs) and 50
  (the log's snapshots).
- **Changelog lines for the next release.**
  - The change log: `set_change_history`, transactions of change records (set, add,
    remove, rename, reorder, append, drop) with whole values, `begin_transaction`,
    `undo` and `redo`; the console's `config.set_change_history`, `config.undo` and
    `config.redo`, each command one transaction.
  - `baker.changes/1`: `tools::write_changes_json`, the kit's `promote --baker-json`.
  - A layer names a record by its ID.
  - Fixed: a promotion of a change set spelled by alias or ID writes into the record; a
    stack image's layers keep their aliases.


## D304. The shape check's push in wall time: the common field inline again

*Reported by a live-ops host trying 0.8.0.* D275 brought the shape validator's share of a
push back to within 1% of 0.6.0 in instructions, and 0.8.0's changelog said a push checked
by the validator costs what it did in 0.6.0. In wall time on the host's workload it did not:
about 16% above 0.6.0, and 2 to 4% below 0.7.0. D275's driver had shaped records of one
field each (`bench_layers`' prices); the host's have three ranged fields, which D275 did not
exercise.

- **Measured.** A driver of the host's workload: a 2,000-entry keyed table declared with a
  `#shape` of three ranged `int` and `float` fields, an overlay of about 5 KB changing 286
  values, `push_layer_text` under a policy with every rule on and `allow`, the validator
  `{.any_thread = true}`, shipping, Release, built against 0.6.0 (a4fd630), 0.7.0
  (b515446) and main (905423f), each in its own spelling. Cachegrind with its cache and
  branch simulation, 100 held pushes: 0.6.0 1,244 M instructions, main 1,362 M (+9.5%),
  with D1 misses (12.5 M against 12.8 M) and mispredicts (8.48 M against 8.53 M) about
  equal. So the time was instructions after all, in the shape checker: 590 M on 0.6.0
  (`instance` with `value` inlined, and `walk`), 692 M on main.
- **Cause.** `Checker::value`, which the curve, key, list and asset checks (D289 among
  them) have grown, is no longer inlined into `instance`: a call per field, 186 M. And the
  record's list of fields seen was a `push_back` per field, left out of line, 47 M: the same
  shape D275 fixed for the chain of tags.
- **Fix.**
  - `plain(field)`: the common field, one `int`, `float` or `symbol` of its type within its
    range and with no `one_of`, is checked inline in `instance`; anything else, and every
    error, still goes to `value`, out of line.
  - The fields seen are a stack with a depth, as the chain is: the Vec grows out of line,
    and noting a field is a store.
- **Result.** The same 100 pushes: 1,195 M instructions (-12.2% on main, -3.9% on 0.6.0),
  mispredicts 7.49 M; the checker 525 M against 0.6.0's 590 M. Wall time, medians of 1,500
  pushes, five interleaved rounds, the four builds side by side:

  | push | 0.6.0 | 0.7.0 | main | D304 |
  |---|---:|---:|---:|---:|
  | report held | 0.319 ms | 0.363 | 0.353 | 0.331 |
  | checks again | 0.750 ms | 0.881 | 0.822 | 0.762 |

  So a push that checks again is within 2% of 0.6.0, one with its report held within 4%;
  both 6 to 7% faster than 0.8.0. What is left of the held push is outside the validator:
  without validators, a push here reads 0.118 ms on 0.6.0 and 0.125 ms on main, the text
  read's regression `baker-gaps.md` 45 records and has not isolated.
  `tools/count_instructions.py` against main: every case unchanged (none shapes data).
- **The record.** 0.8.0's changelog line was measured in instructions on a workload that
  missed this path; a later one says what the wall time is, on this workload.

## D305. The reference: a special form's usage, and the console's config tools

*From a review of the user docs, which the owner chose to act on.* The generated script
reference gave the special forms the signature their parameters imply, `{class values...}`,
`{wait values...}`, and the three waits shared one sentence, so a reader could not tell
`{wait cond}` from `{wait_for t}`. And the console's 22 `config.*` commands, which a tool
author drives over the remote console, were documented nowhere but in the source.

- **`FuncRef::usage(text)`.** How a special form is written, the whole call, a line a form:
  `.usage("{do ($var ($var value)...) body...}\n{do body...}")`. The Markdown reference
  prints its lines in place of the deduced signature; the JSON reference gives them as a
  function's `usage` list, `[]` when the parameters say it (`baker.reference/1.6`). Like
  `doc()`, inline and dropped in a shipping build.
- **The forms that have one.** `if`, `do`, `func`, `override`, `class`, `extend`, `new`,
  `delete`, and `wait`, `wait_for` and `wait_tick`, each now with a sentence of its own. The
  docs of `-=`, `*=` and `/=` name the `[property]` form, as those of `+=` and `set` did.
- **The config tools.** `bind_config_tools` gives each command a usage with its arguments
  named, `{config.diff layer_a layer_b}`, `{config.journal [since_ns]}`, and the test that
  keeps `docs/script-reference.md` current binds them, write tools included, so the
  reference lists every `config.*` command and `curve.sample` with its doc. A game's own
  reference lists them only when it binds them.
- **Costs.** None at run time: a usage is a string set at registration, kept only outside
  shipping, as a doc is.
- **Tests.** `test_reference_json.cpp`: a form's usage in both references, and none in
  shipping; the reference test regenerates the Markdown with the config tools bound.

## D306. A cap on what macros expand to

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 1).* A read counted the
nodes it built against `ParseLimits::max_nodes`, 2^26, so a macro bomb, each level using
the one below ten times, was refused only once it had built 67 million nodes: 347 bytes of
text took 1.6 s and 1.27 GB. And a macro whose body is an array is shared at each use, not
copied, so the same bomb written with parentheses was not refused at all: it read in
0.04 ms as a tree of 10^10 nodes in 11 MB, which any walk (a write, a check, a merge, a
cache) would then take forever over.

- **`ParseLimits::max_macro_nodes`,** 2^20 by default. Each use of a macro counts every node
  of its body, the arrays in it and what they hold, shared or copied, against it, before
  the body is spliced; past it the read fails with `ErrorCode::Limit` and names the macro.
  Uses inside a definition count too: they are where a bomb multiplies.
- **The count is known at the use.** A body without arrays counts its size. For one with
  arrays the parser keeps the count beside the session's macros, made at the definition from
  the nodes it read and what the shared arrays held; a host's macro, or one from a cache, is
  counted once at its first use by a walk that stops at the limit.
- **Numbers** (release, this machine):

  | text | before | after |
  |---|---|---|
  | 347-byte bomb, copied | 1,600 ms, 1.27 GB, refused at `max_nodes` | 18.8 ms, 22 MB, refused |
  | 365-byte bomb, shared | read: 10^10 nodes | 0.03 ms, refused |
  | `tools/count` parse (no macros) | 1,897,732 instructions | 1,898,717 (+0.05%) |
  | 20k macro uses, half of a body with arrays | 4,432 instructions a line | 4,495 (+1.4%) |

  The last row is a lookup of the body's count, about 31 instructions a use of a macro with
  arrays; a macro of plain values pays an add and a compare.
- **Tests.** `test_preprocessor.cpp`: the limit and one past it for a plain macro, a shared
  one counted at every level, and a host's; both bombs refused. The write test that builds a
  2^60-node shared tree to bound `preview` raises the limit to read it.

## D307. Live's validators: checks only in shipping, and a cheaper ID walk

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 2).* `host::Live` added
four whole-tree validators (check, shape, ID, rules) in every build, and a Config runs its
validators after every merge, where they can only warn: at 50k records, 8.5 ms of each
merge in a shipping game, for reports nobody reads. `id_validator` was the largest part,
building a `Str` for the path of every array and a vector of tags for every table.

- **`ValidatorOptions::checks_only`.** A validator added with it runs in each check of a
  candidate layer (`check_layer`, `check_layer_text`, a push with a policy, a
  `LayerChecker`), where it can refuse, and never after a merge. A shipping `Live` adds its
  four with it, so an overlay is judged as before and a change pays nothing; a development
  build runs them after every merge as before. The owner chose dev-only first; it would
  have let a shipping `Live` accept an overlay with a shape error, so this keeps them for
  checks.
- **Run only on a change: tried, dropped.** Skipping the validators after a merge whose
  stack compares equal to the last one judged (the merged tree, each layer's tree, and the
  shapes and packs declared) was built and tested, then dropped on the owner's call:
  `reload()` already makes no merge for a file saved with the same text, so the only merges
  it would skip are edits to comments or layout, and every other merge would pay the
  compare first, about 1.7 ms on average and 3.4 ms at worst at 50k records.
- **`id_validator` and `find_by_id`** walk with a path of symbols and indexes, written as
  text only for an error; the tags of a table are gathered only for one with an `@aka`;
  and a record's path is found by a second walk only when its ID is a duplicate.

  | 50k records, each with an `@id` (release, best of 15) | before | after |
  |---|---:|---:|
  | `id_validator` | 19.19 ms | 8.56 ms (2.2×) |

  What remains is a look at each array's metadata for `@id` and each child's for `@aka`.
- **Tests.** `test_layer_check.cpp`: a `checks_only` validator runs in a check of an
  overlay and not after a push. The ID tests are unchanged and pass.

## D308. format: alignment found in n log n

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 3).* `format` keeps a
block of one-line forms aligned if it was written aligned: two members whose second items
are at one column, one of them padded. It found such a pair by testing every pair, so a
long block that was not aligned, a table of thousands of records written one to a line,
cost the square of its length: a 2.7 MB file took 19 s in the review.

- **Sorted by column.** Each member's second item is a column and a padded bit in one
  `uint64_t`, in a scratch the formatter keeps. Sorted, a padded item comes after the
  unpadded ones at its column, so a block is aligned when an item is padded and shares its
  column with the one before it. The rule is the same; only its cost changes.
- **Numbers** (release, a table of one-line records, `format_text`):

  | lines | size | before | after |
  |---:|---:|---:|---:|
  | 5,000 | 149 KB | 33.9 ms | 7.0 ms |
  | 10,000 | 300 KB | 372.9 ms | 12.8 ms |
  | 20,000 | 622 KB | 2,257 ms | 28.9 ms |
  | 90,000 | 2.8 MB | 44,302 ms | 147.8 ms |

  Measured while another build ran on the machine; the shape of the rows, not their last
  digit, is the result.
- **Tests.** `test_format.cpp`: a 302-line block whose only shared column is its first and
  last members' is aligned; a 60-line block padded at 60 different columns is not.

## D309. The stack image: the cache's checksum, and one read buffer

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 4).* A game opened from
its stack image more slowly than from the text it replaces: a cold open of a 10,240-row
stack took 26–31 ms from the image and 16–18 ms from text. Of the image load's 112M
instructions, 77M were its checksum, an FNV byte at a time with a branch per byte for the
hash field; and the file arrived through a buffer grown 64 KB at a time.

- **The checksum is the cache's** (`detail::content_hash`, four lanes of multiply and
  rotate): over the header with its hash field zeroed and over the rest, as a cache file's
  is. The format's version is 2, so a version-1 image is refused as another version, not
  as damaged.
- **One buffer.** Read from disk, the image's buffer is reserved at the file's size first,
  so it is not grown and copied as the file arrives. A host's own reader still appends.
- **Numbers** (release; the review's stack: 64 fighters × 160 moves, a 9.6 MB image; a
  local matrix was running on the machine, so the instruction counts are the firm figure):

  | | before | after |
  |---|---:|---:|
  | cold open from the image, whole process | 115.9M instructions | 39.8M |
  | cold open from the image | 26–31 ms | 9.1–14.6 ms |
  | warm open from the image (best of 3) | 16.5 ms | 3.3 ms |
  | allocations / peak / live | 92 / 25.3 MB / 8.6 MB | 84 / 18.2 MB / 8.6 MB |
  | page faults, cold | 8,507 | 4,436 |
  | open from text, the table built (warm) | | 13.6 ms |

  The image now opens faster than the text, as it should.
- **Not yet:** each layer section is still copied into an arena of its own and hashed
  again by the cache's own check, and the table block is copied once more: that is the
  peak's 18 MB against 8.6 MB kept. Loading them in place, in one arena that owns the
  file's bytes, changes who owns the buffer, so it waits for a design note.
- **Tests.** `test_table.cpp`: an image whose version field reads 1 is refused as
  ErrorCode::Refused, naming both versions; the damaged-image test still holds.

## D310. Task frames in size classes

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 5; the owner chose size
classes).* Every task took a block of the Scheduler's whole frame budget, 4 KB by default
(D67), whatever its frame needed: a native task's frame is 64 bytes and a script
`thread_task`'s 768 (GCC, release), so 10,000 waiting tasks held 42 MB. D67 put the cost
at four times the memory per live task; it was 16 to 64 times.

- **Classes.** The pool keeps blocks in sizes that double from 128 bytes (header and frame)
  up to the budget's, which is the last class. A frame takes the smallest block that holds
  it; each class takes chunks of `chunk` blocks from the Context's allocator and keeps its
  own free list. `frame_bytes` still bounds a frame and still sets the refusal at spawn; it
  no longer sets what each task costs.
- **No header grows.** A coroutine's `operator delete` is given the frame's size, so the
  block goes back to its class by that size; the 16-byte block header is as it was.
- **`SchedulerStats::pool_bytes`,** the bytes the pool's blocks take, beside `blocks`.
- **Numbers** (release, GCC, counted by the allocator under MemoryKind::Tasks):

  | 10,000 live tasks | before | after |
  |---|---:|---:|
  | native, a 64-byte frame | 42.50 MB | 2.47 MB |
  | script `thread_task`, a 768-byte frame | 42.17 MB | 11.41 MB |

  The rest of each is the task table, and for script tasks their captured variables. A
  768-byte frame takes a 1 KB block: classes a power of two apart waste up to half a block,
  which finer steps could halve at the cost of more free lists.
- **Costs.** Finding a class is a scan of at most 24 sizes at spawn and at finish; the tick
  does not touch the pool. Spawning and stepping a warm pool still allocate nothing (the
  existing test).
- **Tests.** `test_tasks.cpp`: a small frame and an 8 KB frame take blocks of two classes,
  a chunk each; finished, each goes back to its own class, and spawning both again adds no
  chunk.

## D311. Baked tables: a changed source compared by content

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 6).* A Config rebuilds a
baked table only when the arrays holding its records change, and it told by pointer. A
merge builds anew every array a layer overrides, so in a stack whose upper layer retunes one
fighter's moves, any edit anywhere, a volume setting, handed back a new copy of that
fighter's moves array, equal to the last, and the whole table was rebuilt: 1.45 ms an edit
at 10,240 rows against 0.002 ms with one layer, and 21 ms in a game built at -O0, where the
generated reader runs at the game's optimization level.

- **Compared by content.** A source whose pointer changed is compared with the one the
  table was built from (`structurally_equal`); the slot now holds its sources, so the old
  arrays are there to compare. Equal, the new array takes the old one's place and the next
  compare is a pointer test. Records the merge shares with the last tree are pointer tests
  inside the compare, so it costs about the records a layer overrides.
- **And by the tags above.** The slot also keeps the tags each `*` of `(@at ...)` stood
  for: the rows carry them, and an unchanged records array under a renamed parent
  (`fighters kestrel moves` become `fighters falcon moves`) must rebuild. The pointer
  compare missed that too, whenever the merge shared the array.
- **Numbers** (release, not shipping; the review's stack: 64 fighters × 160 moves, the
  content layer retuning one move):

  | | before | after |
  |---|---:|---:|
  | an unrelated edit, two layers, `set` + `apply_edits` | 1.451 ms | 0.008 ms |
  | an unrelated edit, one layer | 0.002 ms | 0.003 ms |
  | an edit to one record's field | 1.452 ms | 1.507 ms |

  The last row is the table rebuilt whole, as before: rows are kept in one block whose pool
  pointers are absolute, so keeping an unchanged parent's rows means relocating them into
  the new block. That is the next step for this finding, not this one.
- **Tests.** `test_table.cpp`: a layer and a live edit elsewhere keep a table whose records
  an upper layer overrides, and an edit to a record rebuilds it; the same records under a
  renamed parent rebuild it.

## D312. The symbol table's homes, seeded

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 7).* The symbol table
probed from the low bits of a name's hash, and that hash is public and fixed: FNV-1a 64, the
same in every build, computed at compile time by `_sym` (D246). Text a game does not
control (an overlay, a mod, a console) can therefore name thousands of symbols that share one
home: every intern and every lookup of them walks the cluster.

- **A seeded home.** The probe starts at `splitmix64(hash ^ seed) & mask`, where the seed is
  picked once per process from the table's address and the clock. `symbol_hash`, a symbol's
  `hash()`, its ID (the order of interning) and the collision report are unchanged; only
  where an entry sits in the table moves. Names that share a home now take a collision of
  all 64 bits of the hash, which is the case the collision report exists for.
- **Numbers** (release, not shipping; 4,000 names whose hashes share their low 16 bits,
  against 4,000 ordinary ones):

  | | before | after |
  |---|---:|---:|
  | intern the crafted names | 16.45 ms | 0.33 ms |
  | look them all up again | 6.957 ms (147× the ordinary) | 0.089 ms (2×) |
  | look up one ordinary name, `tools/count` lookup_text | 372 instructions | 377 (+1.3%) |
  | `tools/count` parse | 1,898,717 instructions | 1,917,091 (+0.97%) |

  The two counted rows are the mix: about five instructions a probe. A run's probe lengths
  now vary a little with its seed, so a counted row can move by a fraction of a percent from
  run to run.
- **Tests.** `test_symbol_hash.cpp`: 300 names whose hashes share their low 12 bits each
  intern as their own symbol, are found again, and keep the hash they promise.

## D313. Reads above a live edit share one merge

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 8; the owner chose to
merge once and keep it).* `get<T>` of a record or a table above a live edit not yet applied
reads from a merge with the edits (D224), and made that merge on every such read: 46 µs a
read on a 122 KB stack, about 2 ms on 2 MB, so a tool or game reading a record each frame
while a designer drags a value paid a whole merge per read.

- **Kept until the next change.** The Config keeps the merge the first such read makes,
  with the epoch it was made at; reads at the same epoch read it. Every live edit and every
  merge moves the epoch, so the next read after a change merges again. `apply_edits()`
  takes the kept merge if there is one, and a full merge drops it. `get()` runs on the
  Config's own thread (readers elsewhere take `root()`), so the cache needs no lock.
- **Costs.** One merged tree held while edits are pending and something has read above
  them, the tree `apply_edits()` would make anyway.
- **Numbers** (release, not shipping; the config review's stack, 2,000 records, one live
  edit; `get<Rec>` of the record above it):

  | | before | after |
  |---|---:|---:|
  | a read above the edit, median | 39,645 ns, 14.7 allocations | 106 ns, 1.4 |
  | the first read after an edit | 48,547 ns | 46,512 ns |
  | `apply_edits`, one entry, median | 48,294 ns | 48,328 ns |

  The allocations left are the record's own (`Rec`'s strings).
- **Tests.** `test_config.cpp`: ten reads above an edit after the first allocate nothing;
  the next edit, and a layer pushed, are seen; `apply_edits` then holds every edit.

## D314. Reload off the game thread

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 9); the design and the
owner's answers are in `dev/reload-off-thread.md`.* A reload did all of its work on the
caller's thread, in `host::Live` the game's, inside `begin_frame()`: 2.3 ms for a 122 KB
edit and 29 ms for 4.2 MB in the review. Its scan read and hashed every file the stack was
built from to learn which had changed.

- **A reload in three calls.** `Config::begin_reload` copies the stack (its trees shared)
  and the session; `ReloadJob::run`, on any thread, scans, lists the directories again,
  and reads and parses into the copy; `Config::finish_reload` merges, binds and notifies,
  and returns the outcome: Ok, Unchanged, or Refused when the stack took a full merge
  since `begin_reload` (a push, a toggle, another reload) or reloads are refused. A layer
  that does not read is the error and changes nothing. Live edits meanwhile are not
  refusals: they live in scratch, which the merge reads as it stands.
- **A read context.** The read path (`changed`, `list_dir`, `relist`, `read`, `reread`)
  took the Config's own buffers and base session and called its warning handler. It now
  takes a `ReadContext` (the base session, the buffers, and where warnings go); the Config
  passes its own, and a job its copies, keeping warnings for `finish_reload`. `reload()`
  keeps its in-place path on the caller's thread, which allocates nothing when nothing
  changed; a job copies the stack, so it allocates.
- **A stamp hook in `LoadSession`** (`set_stamper`): a number for a file's size and last
  write. Each file's stamp is kept when it is read; the scan opens only a file whose stamp
  moved, and reads and hashes it, so a save of the same text still makes no merge; a scan
  that finds the same text keeps the stamp the file has now, so it is read once and not
  again. The core reads no file's metadata, so without a stamper the scan reads every
  file as before. `host::file_stamp(path, hook)` is one, from the host's stamp hook or the
  disk, and `Live` gives it to its session.
- **No stamp for a file written in the last three seconds.** CI on Windows caught it: two
  saves of the same size in quick succession left the file's write time as it was, so the
  scan skipped a file that had changed. `file_stamp` returns 0, unknown, for a file written
  within three seconds, and the scan reads and hashes it; a stamp is trusted only for a file
  left alone since, which is every file but the one being edited.
- **`LiveOptions::run_async`,** a callback that hands work to the game's job system:
  `begin_frame` begins a job when the watcher sees a save and hands `run` over; a later
  `begin_frame` finishes it once `run` returned, and begins again if it was refused.
  Saves seen meanwhile wait for the next job. The work holds a slot shared with `Live`,
  queued, running, done or cancelled: `Live` closing cancels a job not yet started and
  waits for one running, so a job the host never runs, or runs late, touches nothing
  freed. Without `run_async` the reload runs in `begin_frame`, as before.
- **Numbers** (release, not shipping, this machine; best of 7):

  | | the reload on one thread | the job's `run` (worker) | `finish_reload` (game thread) |
  |---|---:|---:|---:|
  | 1,200 records, 86 KB | 0.86 ms | 0.85 ms | 0.04 ms |
  | 40,000 records, 3.0 MB | 54.29 ms | 52.95 ms | 1.70 ms |

  | a quiet reload's scan, 50 files of 16 KB, written 4 s before | read and hashed | stamped |
  |---|---:|---:|
  | best of 20 | 155 µs | 55 µs |

  A file read while it was racy has no stamp, so the first scan after it settles reads it
  once and keeps the stamp. A job's scan keeps the stamps in its copy, which the stack takes
  only when the job finds a change.

  `file_stamp` goes through `std::filesystem` and the global heap, as the Watcher does
  (finding 28 of the review).
- **Tests.**
  - `test_config.cpp`:
    - a job run on a `std::thread` lands at `finish_reload`, with a live edit made
      meanwhile kept;
    - one begun before a push is refused and lands when begun again, and so is another
      Config's job or an empty one;
    - a broken edit is the error and changes nothing;
    - with a stamper, a quiet reload opens no file, and a moved stamp with the same text
      changes nothing.
  - `test_live.cpp`: `run_async` with a held queue lands at the frame after the worker
    ran; one that runs at once lands too; a job never run lets `Live` close, and running
    it afterwards does nothing.

## D315. An undeclared field: one warning for its shape

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 10).* A field a shape does
not declare is allowed, with a warning, and the check built that warning, a message and a
path, for every record that had the field, on every push: about 560 ns and 9 allocations a
record. A stack whose records all carry a field the shape leaves out, a table with a
designer's notes column, say, paid that across the whole table on each change, for
thousands of copies of one warning.

- **One warning for each shape and field,** at the first record that has it, as before;
  the check counts the others and, when it ends, adds "; also in N more records" to that
  warning. A field undeclared in one record reads as it did. Few kinds of undeclared field
  appear in any stack, so a scan of those found so far finds one.
- **What a tool loses** is a warning at each later record. An editor that marked every
  record finds the field's name and the first place in the warning, and the shape says
  which records to look in.
- **Numbers** (release, not shipping; `shape::check` over 10,000 keyed records, best of 15):

  | | before | after |
  |---|---:|---:|
  | each record with one undeclared field | 6.64 ms, 10,000 warnings | 0.77 ms, 1 warning |
  | clean records | 0.52 ms | 0.56 ms |

  The clean row compares main with the review's commit, a few steps apart, and its change
  is within this machine's noise.
- **Tests.** `test_shape.cpp`: three records with one undeclared field and one with another
  give two warnings, the first at the first record with the count of the other two.

## D316. The shape check of a push: what the layer changes, not the tree

*From the six-part TD review (`dev/td-review-2026-11.md`, finding 11); the design and the
owner's three answers are in `dev/shape-push-scope.md`.* `shape::validator()` checked every
record of the merged tree each time it ran: in each check of a candidate layer, after every
merge in a development build, and both for a push whose report still held. So one old
warning in the base refused every overlay under `warnings_refuse`, and each push cost
O(tree).

- **`ValidatorStack::changed`.** The candidate's own tree in a check (`run_check`, and the
  validators a `LayerChecker` left out); the pushed layer's tree in the commit after a push
  of a tree, or of text or a file on top; null after a reload, a toggle, a restore, a
  removal, `set_layer_text`, and a file layer placed under others (the layers above read
  again, and may change anywhere). The Config sets it around the push's commit
  (`change_pushed`).
- **`shape::Scope` on `shape::check`.** Given `changed`, the check walks the merged tree only
  down the paths the changed tree names, each found as the merge found it: the first child
  with the tag, or, on a miss, the one that answers to it by `(@aka ...)` or `(@id ...)`.
  Every array met on the way is checked as the whole walk checks it (`instance()` for the
  shapes that govern it), so a record the layer changes is checked whole, with its fields
  from below, and a record it does not name is not visited. A tag the layer writes twice (a
  list of records) checks every merged child with it, whole. The walk is its own function
  (`walk_named`, `step`, `here`); `Checker::walk`, which the whole check runs, is compiled
  as it was, and the whole check's only new work is in `enter()` and `key()`, both out of
  line: a null test each. A few names scan the merged array's tags (`try_find`); past eight,
  one pass over the merged array finds them all. A scoped check's first 64 key lookups scan
  the table rather than index it (`in()`), since it makes few.
- **Removals follow the keys.** Each `(key #remove)` in the changed tree is a removed key
  of the table its parent is, with the key the record had and its aliases when a layer below
  holds it (`Scope::below`). The key uses of the merged tree are gathered once per check, by
  the whole walk's own key path (D288) with its findings set aside, filtered by the removed
  keys; each record found is then checked as the walk down to it meets it, once. This walk
  is O(tree): a candidate that removes something costs what the whole check did, plus its
  scoped walk; what it reports is still only its own (the owner's first answer). A removal
  of what a key field's table path passes through (the table, or a record that holds it)
  checks the whole tree.
- **Shape declarations.** The validator checks the whole tree for a changed tree whose file
  declared a `#shape` (`ShapeDecl::root`). Shapes change only through a layer's
  declarations or a reload, both of which take the whole check, so no other "shapes changed
  since the last full check" test is needed.
- **A held report.** A push whose report holds (`Holding::Yes`, or `LeftOut`, whose
  left-out validators run then) runs no `any_thread` validator after its merge; validators
  not `any_thread` still run, scoped.
- **What changes for a host.** A candidate's report holds only its own findings: those in
  the records it names, adds or removes, and in records that name what it removed. After a
  push in a development build, the warning handler gets the same; after a reload, toggle,
  restore or removal, the whole tree's. A held push's merge no longer reports the shape
  validator's findings again. The other validators (`id_validator`, `rules_validator`,
  `check_validator`) still judge the whole tree; they may read `changed`.
- **Numbers** (release, not shipping, this machine; median; a candidate over a base of
  keyed units, each `(hp int (@range ...)) (speed float ...) (weapon ...) (tags (list
  symbol))`, with 50 weapons; before is the branch's base, 298b040). *validator* is
  `shape::validator()` called alone over the stack with the candidate on top; *check* is
  `check_layer` with it as the only validator; *held push* is `push_layer` of a tree with a
  report that holds. The shape set is built in each run, as before.

  Units with `(weapon symbol)`, no key field (41 runs, two interleaved passes agreed within
  5%):

  | | validator before | after | check before | after | held push before | after |
  |---|---:|---:|---:|---:|---:|---:|
  | 10k units, 1 record | 1,356 µs | 1.7 µs | 1,972 µs | 709 µs | 1,506 µs | 170 µs |
  | 10k units, 100 records | 1,270 µs | 217 µs | 2,175 µs | 1,178 µs | 1,605 µs | 321 µs |
  | 10k units, 1 removal | 1,321 µs | 1.5 µs | 1,767 µs | 486 µs | 1,570 µs | 264 µs |
  | 100k units, 1 record | 13,258 µs | 1.6 µs | 21,471 µs | 8,605 µs | 15,065 µs | 1,883 µs |
  | 100k units, 100 records | 13,355 µs | 2,011 µs | 24,230 µs | 12,535 µs | 17,150 µs | 3,590 µs |
  | 100k units, 1 removal | 13,175 µs | 1.5 µs | 19,090 µs | 5,894 µs | 16,285 µs | 2,931 µs |

  Units with `(weapon (key_of weapons))` (21 runs at 10k, 5 at 100k, one pass each):

  | | validator before | after | check before | after | held push before | after |
  |---|---:|---:|---:|---:|---:|---:|
  | 10k units, 1 record | 59,237 µs | 5.0 µs | 58,322 µs | 676 µs | 59,475 µs | 164 µs |
  | 10k units, 100 records | 59,661 µs | 650 µs | 60,560 µs | 1,604 µs | 60,081 µs | 320 µs |
  | 10k units, 1 removal | 56,627 µs | 32,381 µs | 57,377 µs | 32,724 µs | 58,086 µs | 272 µs |
  | 100k units, 1 record | 6.40 s | 33 µs | 6.42 s | 8,629 µs | 6.43 s | 2,125 µs |
  | 100k units, 100 records | 6.24 s | 5,222 µs | 6.14 s | 15,933 µs | 6.36 s | 3,849 µs |
  | 100k units, 1 removal | 6.16 s | 3.15 s | 6.15 s | 3.17 s | 6.48 s | 5,502 µs |

  - What is left of a check, past the shape walk, is the rest of `run_check`: the merge of
    the candidate (a 100k-key table is copied), the effect, the folds. A held push is the
    merge and the binding; the remove between runs is untimed.
  - The 100-record row's validator time is one pass over the 100k children to find the
    hundred, and, with the key field, each record's key lookup (below).
  - **A whole check with a key field is quadratic, before and after (found here, not
    fixed).** `table_for` looks a key's table up outward from the record with `try_find`,
    so each `(weapon w3)` in `(units ...)` scans the 100k-wide `units` array for
    `weapons` before it reaches the root: O(records x width), 6 s at 100k units and 57 ms
    at 10k against 13 ms and 1.3 ms without the field. A removal's key-use walk is a whole
    walk, so it pays the same; the scoped walk pays one scan of `units` a record. A
    remembered miss per (array, segment) would make it linear; it is a separate step,
    for the review's list.
- **Tests.** `test_shape.cpp`: a candidate changing one record has none of the base's
  warnings and passes `warnings_refuse`, a record it names carries its old warning, a broken
  record and a bad key are refused, a candidate with `#shape` is checked whole; a removal
  reports the two records naming the removed key, at their lines, and no other, a removal
  of the table checks the whole, and an alias of the removed record is followed; a scoped
  `shape::check` alone; after a push (by file, and by tree) the handler gets the pushed
  record's finding alone, after a reload and a toggle the whole tree's; a held push runs the
  any_thread validators once, the check's, and the others again. `test_layer_checker.cpp`'s
  held push counted the any_thread validator twice, the check's and the merge's; it now
  counts once.

## D317. Scratch in one pass; a change rebinds what it changed

*From the six-part TD review (`dev/td-review-2026-11.md`, findings 13 and 16).* Two costs of
a live, tweaked config that grew with the wrong count.

- **Scratch's overlay in one pass** (finding 13). `scratch_root` merged each pending live
  edit into a growing overlay, one `detail::merge` per entry, each copying the overlay's
  levels: quadratic, 1.7 ms at 401 entries and 40 ms at 2,000. It now sorts the entries by
  path and builds each array once: its values, then its keys in the order their paths first
  appear in scratch. That is the tree the fold gave whenever every entry only sets values,
  which every edit through `set()` does: Overwrite replaces an array's value run and keeps
  its keys, a key not yet there goes last, and an empty run changes nothing, so an array's
  values are those of its own entry (paths are distinct; were they not, the last with
  values would win, as in the fold), wherever its keys came from. An element edit is
  already a whole entry with the element replaced (`set` on `a.b.1` puts `a.b`). An entry
  whose values hold a key (a tagged array), a verb or a pin, or whose path has a metadata
  segment, would merge as a layer does, so scratch then folds as before; `set()` makes none
  of these but a tagged array given as a value.
- **A change rebinds only what it changed** (finding 16). Every commit rebound every tweak:
  resolve from the root, compare, store. On the review's stack, 2,000 tweaks in one
  2,000-record table, that was 0.68 ms for a one-value change, 28 times the merge, since
  each resolve scans the wide table for its record. A `TweakIndex` in the Config
  (`src/data/tweak_index.cpp`) keeps the tweaks as a tree of their paths' leading names,
  each node with the array the last pass found there, in the root it holds:
  - Where the new root has the same array, every tweak below binds as it did (the merge
    shares what it did not rebuild, and trees do not change in place), and the pass skips
    the subtree. A changed array's children are found by place when at most eight of its
    arrays changed: a child at its old place, with no changed array before it that has its
    tag, is still the first with its tag. Past eight, a table of the new array's tags finds
    them, sized when the index is built and grown only for a wider array.
  - The tweaks under a changed array bind in the registry's order, so the tweaks that
    change, their order of notification, and the warnings are those of binding them all.
    A tweak whose last bind warned (a malformed path, a value that does not convert) binds
    at every change, as it warned at every change before.
  - A tweak bound outside a pass, by a live edit's retune, marks its node and the nodes
    above it, and the next pass visits them. Attaching or detaching a tweak, or another
    Config binding the same registry, clears the registry's `binder_`; the next pass then
    binds every tweak, as before, and indexes them again. `TweakBase` keeps its place in
    the index (`slot_`, 4 bytes).
  - Reads are untouched: one relaxed load, `read_consistent` around the pass as before.
    The pass allocates nothing once the index is built (its lists are reserved for every
    tweak); building it, after a tweak attaches or detaches, does.
  - **Costs.** The index holds the root of its last pass, one tree version more while live
    edits are applied without a commit. A change that touches every tweak pays the walk
    on top of the binds: about 5 to 20% of that change in the table below.
- **Numbers** (release, not shipping, this machine; medians of each row's runs, three
  rounds of main and this commit interleaved; the review's stack: one 2,000-record table,
  each record a price and a damage):

  | `set()` then `apply_edits()`, scratch entries | main | D317 |
  |---|---:|---:|
  | 1 | 39.6 / 40.1 / 36.8 µs | 38.6 / 40.0 / 40.3 µs |
  | 100 | 191 / 190 / 200 µs | 89 / 93 / 94 µs |
  | 401 | 1.74 / 1.78 / 1.75 ms | 0.21 / 0.21 / 0.22 ms |
  | 2,000 | 40.3 / 40.2 / 39.8 ms | 1.06 / 1.03 / 0.95 ms |

  | a layer's text set again, tweaks on the table's prices | main | D317 |
  |---|---:|---:|
  | one value, 0 tweaks | 41.7 / 38.3 / 41.9 µs | 41.9 / 45.3 / 42.0 µs |
  | one value, 200 tweaks | 54.5 / 51.6 / 54.5 µs | 44.3 / 44.5 / 48.2 µs |
  | one value, 2,000 tweaks | 731 / 731 / 737 µs | 51.6 / 51.2 / 60.0 µs |
  | every value, 2,000 tweaks | 1.57 / 1.69 / 1.55 ms | 1.62 / 1.83 / 1.93 ms |

  The reload record's `bind_ns` for one value at 2,000 tweaks went from 682–758 µs to
  7–11 µs (the walk of the wide table's 2,000 children, by place); at 200 tweaks from
  12.5–15.8 µs to 2.3–2.8 µs. For every value at 2,000 tweaks it was 664–795 µs on main
  and 747–806 µs here, the walk's table on top of the same binds; the rest of that row's
  spread is the merge and the notifications, which vary as much between runs. The 0-tweak and 1-entry rows are
  within this machine's noise. `tools/count_instructions.py --case set merge` (its `set`
  case registers no tweak):

  | case | main (c909d9c) | D317 | change |
  |---|---:|---:|---:|
  | set | 685.0 | 685.0 | +0.00% |
  | merge | 1,226,059.9 | 1,225,729.8 | -0.03% |
- **Tests.** `test_config_costs.cpp`:
  - 300 random edits over few names, four seeds (paths of one to four segments, values and
    keys at one path, element edits, empty runs, tuples), then the fast path changing
    scalars in place: the scratch layer's text and the applied root equal the fold's;
  - a tagged value, which takes the fold, equals it too; 2,000 entries in 40 groups equal
    the fold;
  - 160 tweaks (ints that warn and keep their default, and tweaks that read every value as
    text) through 600 random steps of layer text, live edits, clears, toggles, and tweaks
    coming and going: after every commit each holds the current value or its default, a
    text tweak is notified once exactly when its value or binding moved (an int tweak at
    least then, and never twice), and the warnings are one for each tweak that does not
    read. Disabling the shadow check, the stale marks, the
    re-warning, the size test, or the table's first-wins each fails it.

## D318. The shape check's costs that grew with the square of the data

*From the six-part TD review (`dev/td-review-2026-11.md`, findings 12, 15, 17 and 32).* Four
costs of the shape checker grew with a product of two counts where one would do. Each fix
keeps the findings, their order and their paths as they were.

- **`each_ruled` built each array's path from the whole chain** (finding 12): a fresh `Str`
  per tag per array, so 851 µs for a walk whose check costs 157. The path is now appended to
  on the way down and cut back on the way up, the chain's own discipline.
- **Every array tested every keyed shape** (finding 15). With 16 keyed shapes, each of
  2,000 records tested 16 paths, and each of their 6,000 fields 16 more, if only to fail on
  the path's length. The checker keeps
  the keyed shapes by the length of their `(@at ...)`, and the walk finds, once for an
  array, the shapes that govern its children: those of the children's depth whose path
  matches the chain to the array, in the set's order, on a stack as the chain is. A child
  then runs only those. Which shapes govern a child depends only on the tags above it, so
  the result is what testing each child gave. The scoped walk of a push (D316) tests the
  shapes of the array's depth only, as before per array.
- **Wide records** (finding 17). A record of F fields found each field by a scan of the
  shape's `Field`s, 200 bytes apart, and then each required field by a `std::find` over the
  fields seen: twice O(F²).
  - The checker copies each shape's field names into one flat array at its start, and a
    record's next field is tried first at the place after the last one found, so a record
    written in the shape's order finds each field in one compare; one out of order scans 8
    bytes a name, not 200.
  - A record notes each field it has as a bit by the field's index, in a word for a shape
    of up to 64 fields and in a stack of words past that, and the required fields are a
    mask made at the start: a record of up to 64 fields tests them in one `and`, a wider one
    a word per 64. Missing fields are still reported in the shape's order.
  - `Field` is reordered so that what the check reads at a value (name, type, flags, count,
    range, `one_of`, nested shape) lies in its first 64 bytes, and its flags are packed:
    184 bytes, against 200. A breaking change only for code that initializes a `Field`
    positionally.
  - The walk still visits a record's fields after its instance checked them: a field's
    array may be governed by the shape of its tag, which only that visit finds. With the
    keyed shapes found once for the record, the visit costs a tag's store and two lookups.
- **A key looked for its table through the whole wide table** (finding 32). `table_for`
  looks outward from the record for the table's first segment, and each record of a wide
  table scanned that table for it, a miss, before the root: 3.2 s at 100,000 records, 32 ms
  at 10,000. The first child of an array of more than 16 children with a given tag is now
  remembered, found or not, per (array, segment); a narrower array is scanned as before.
  The tree does not change during a check, so the remembered answer is the scan's, and a
  nearer table still shadows an outer one, since the lookup still goes outward one array
  at a time.
- **Numbers** (release, not shipping, this machine; `shape::check`, or `each_ruled`, on one
  tree, median of each row's runs, three rounds of main and this commit interleaved; the
  review's stack is keyed records of three ranged `int` fields under one table):

  | | main (6eee387) | D318 |
  |---|---:|---:|
  | `each_ruled`, the review's stack (2,000 records, one rule) | 912 / 851 / 844 µs | 121 / 102 / 181 µs |
  | check, 2,000 records, 1 keyed shape | 163 / 155 / 237 µs | 142 / 132 / 150 µs |
  | check, the same, 16 keyed shapes | 279 / 285 / 292 µs | 136 / 136 / 133 µs |
  | check, 10,000 records of 8 fields | 1.89 / 1.89 / 1.89 ms | 1.62 / 1.61 / 1.61 ms |
  | check, 10,000 records of 64 fields | 24.4 / 23.4 / 22.9 ms | 12.2 / 11.9 / 11.8 ms |
  | check, 10,000 records of 256 fields | 254 / 247 / 250 ms | 51.9 / 52.3 / 52.9 ms |
  | check, 10,000 records with a `(key_of weapons)` field | 32.9 / 32.3 / 31.6 ms | 0.89 / 0.77 / 0.77 ms |
  | check, 100,000 records with it | 3.19 / 3.11 / 3.23 s | 7.63 / 7.71 / 7.68 ms |
  | check, 100,000 records, the field a `symbol` | 6.13 / 6.44 / 6.34 ms | 5.03 / 5.09 / 5.07 ms |

  A field now costs about 20 ns at 8, 64 or 256 fields a record, where it cost 24, 37 and
  98. Cachegrind, instructions per call on the same trees: the 1-keyed check 2.24 M against
  2.00 M (-10.7%), 16 keyed 3.93 M against 2.01 M, `each_ruled` 8.57 M against 1.89 M, 8
  fields 26.5 M against 22.2 M. So the hot walk (D235, D275, D304) is cheaper, not dearer.
  `tools/count_instructions.py --case check check_pinned` against main, whose cases check
  layers and no shapes:

  | case | main (6eee387) | D318 | change |
  |---|---:|---:|---:|
  | check | 3,961,605.5 | 3,962,397.5 | +0.02% |
  | check_pinned | 4,555,065.5 | 4,554,929.8 | -0.00% |
- **Tests.** `test_shape.cpp`, each stack's findings checked whole, and passing on main as
  well:
  - sixteen keyed shapes that govern nothing, at four depths with wildcards, beside keyed
    shapes at three depths and a shape by tag that do: every error and warning, in order;
  - a 130-field shape with optional fields and a renamed one, and a 64-field shape: records
    whole, reversed, missing fields on both sides of a word, under the old name, and bare;
  - twenty units looking past the wide units table to the root's tables, one holding its
    own; the same with a table of the units' own, late in the wide array, shadowing the
    root's; twenty fighters with moves of their own past the wide fighters and a root moves;
  - `each_ruled` over twenty keyed records, a keyed shape at depth with a wildcard, and a
    shape by tag at two places: the same records and paths.

## D319. Script calls and tasks: pooled to eight arguments, filled in place, swapped captures

*From the six-part TD review (`dev/td-review-2026-11.md`, findings 23, 24, 26 and 31).*
Four costs of the path between C++ and script, and of script tasks.

- **Every argument count a message can have is pooled** (finding 23). `Context::call` kept
  a command for each size below 8 nodes, so with 6 or more arguments, the object and the
  method making 8, every call allocated one, and so did every `handle` of a message of 6 to
  8 fields that reached a script handler. The pool is now indexed by the argument count,
  0 to `kMaxMessageFields` (8), so every message and every call to 8 arguments is served
  from it. A call with 9 or more allocates its command each time, as `Context::call`'s
  comment now says. Each pooled command is made on first use; the largest, of 10 nodes,
  is 224 bytes.
- **The command is filled in place** (finding 24). A pooled or fresh command is a solo
  array whose nodes are all Int 0, held by nothing else, yet each node went in through
  `Array::set`, which re-tests height, verb, pin, tag key and metadata boundary for an
  array that may be shared, and each went out through `set` again to empty it.
  `detail::ArrayFill` (`src/data/array_fill.hpp`, a friend of `Array`) copies the nodes in
  and runs `finish()` once, the step `make_copy` ends with, given the verb test it would
  make, so height, tag run, metadata boundary and flags are those `make_copy` gives the
  same nodes. `clear` puts every node back to Int 0 and the height, run and flags to what
  `Array::make` leaves. The cases that keep a command (a nested call, a `{func}` through
  `Context::call`) are as before: a command held elsewhere is never reused.
- **A task's captures are swapped, not rebound** (finding 26). Each step of a script task
  bound every capture (a cell lookup, a push on the Context's saved list, a move), ran,
  copied each value back out (a count up and down), and the Rebind restored each. A
  capture is now the cell itself: a variable's cell stays where it is for the Context's
  life (its page is freed only with the Context) and is one to a name, so the task keeps
  the cell's address in place of the name, the same 8 bytes (zeroed when the task is
  made), and the frame is the size it was. A step swaps its values into the cells, runs, and swaps them out: moves, with no
  count touched and nothing for Rebind to save. What the step sees and leaves is as
  before: the task's `{set}`s stay in its copy, and the caller's values are back after
  each step, including under a binding a step makes and undoes itself. `$this` and an
  `interp_task`'s variable, never captures, are still bound.
- **Globals are a bitset** (finding 31). Capturing tested each named variable against the
  list of globals, a scan per name; the Context now keeps a bit per global, by the
  symbol's index, beside the list, which still holds the docs for the reference. Naming a
  global again scans the list only when the bit says it is there.
- **Numbers** (release, not shipping, this machine, a 4-core Xeon at 2.1 GHz; best of nine
  runs in each of three rounds, main and this commit interleaved; `ctx.call` reaches a
  native method of `int64_t` arguments):

  | | main (6eee387) | D319 |
  |---|---:|---:|
  | `ctx.call`, 1 argument | 79.8 / 81.6 / 79.7 ns | 73.4 / 70.4 / 70.9 ns |
  | `ctx.call`, 5 arguments | 149.0 / 147.0 / 148.3 ns | 120.1 / 120.3 / 119.9 ns |
  | `ctx.call`, 6 arguments | 155.5 / 149.1 / 149.8 ns, 1 allocation | 130.6 / 132.0 / 130.6 ns, 0 |
  | `ctx.call`, 8 arguments | 198.7 / 195.7 / 199.2 ns, 1 allocation | 152.6 / 152.8 / 151.4 ns, 0 |
  | a thread task polling `{wait}`, 0 captures, a tick | 32.2 / 32.2 / 32.4 ns | 32.1 / 32.1 / 32.2 ns |
  | a thread task polling `{wait}`, 8 captures, a tick | 83.5 / 84.7 / 81.6 ns | 56.2 / 57.3 / 56.6 ns |
  | making a `delay_task` that captures 4, no globals | 262.2 / 232.4 / 231.0 ns | 232.0 / 233.3 / 235.6 ns |
  | making a `delay_task` that captures 4, 50 globals | 268.4 / 265.9 / 266.5 ns | 233.0 / 235.3 / 235.3 ns |

  Instructions under cachegrind, the same workloads (runs of N and 2N, differenced):

  | per operation | main | D319 | change |
  |---|---:|---:|---:|
  | `ctx.call`, 1 argument | 1,223 | 924 | -24% |
  | `ctx.call`, 5 arguments | 2,219 | 1,372 | -38% |
  | `ctx.call`, 6 arguments | 2,288 | 1,473 | -36% |
  | `ctx.call`, 8 arguments | 2,666 | 1,700 | -36% |
  | a tick of a thread task polling `{wait}`, 8 captures | 1,983 | 1,217 | -39% |

  With 50 globals, making a task cost about 35 ns more than with none on main, and costs
  what it does with none here; the no-globals row (main's first run aside) and the tick
  with no captures are within this machine's noise. `tools/count_instructions.py --case
  call var overload declared message message_loose handle_all frame`: none of these goes
  through `Context::call` or a task; they are the neighbouring paths, which must not move:

  | case | main (6eee387) | working tree | change |
  |---|---:|---:|---:|
  | call | 312.0 | 312.0 | -0.00% |
  | var | 452.0 | 452.0 | -0.00% |
  | overload | 658.0 | 658.0 | -0.00% |
  | declared | 532.0 | 532.0 | -0.00% |
  | message | 135.0 | 135.0 | +0.00% |
  | message_loose | 114.0 | 114.0 | +0.00% |
  | handle_all | 4,772.0 | 4,772.0 | +0.00% |
  | frame | 202.0 | 202.0 | +0.01% |
- **Tests.** `test_script_costs.cpp`:
  - `Context::call` with each count from 0 to 8 arguments allocates nothing once warm, and
    the variadic form with 8 neither; with 9, one past the pool, each call allocates its
    command and nothing else (100 calls, 100 allocations). An 8-field message to a script
    handler allocates nothing. Pooling to 6 fails the first two;
  - a command `Context::call` fills equals `make_copy` of its nodes, structurally and in
    height, verb flag, infix flag, sort flag, metadata boundary, tag, values, metadata and
    each tagged child found: a tall command with metadata, a verb in the method's slot,
    then flat arguments in the same pooled command, and one past the pool;
  - a command the script keeps (`{func}` through `Context::call`) is let go and the next
    call of that size fills another;
  - a thread task with 12 captures, setting half of them, one through a function whose
    parameter has a capture's name, over four ticks while the caller changes two: the task
    sees its own copies and the caller's values are its own after; a `{wait}` condition
    sets and reads captures;
  - 300 globals: those a task names are read live, a variable captured, a global named
    twice keeps the second doc.

## D320. Sorted lookup reads only the tag run; a table reads each record once

*The November review's findings 14 and 22 (`dev/td-review-2026-11.md`), both marked fix.*

- **Sorted mode missed cache at every probe.** D28's binary search was a `partition_point`
  over the nodes: each probe loaded a node, the child it points at, and the child's tag
  symbol to compare hashes and text, three dependent misses a probe, so cold it lost to
  the linear scan at every size the review tried. D77's tag run did not help it: its keys
  are pointer bits, in no order the sort knows.
- **Now a sorted array's run holds keys in the sort's order:** the metadata bit, the top
  30 bits of the tag's hash, then 1 (`Array::sorted_key`). Untagged children are 0, the
  other tags ascend by hash, metadata's follow with the top bit set, so the run ascends as
  D28's order does, and the order itself, by hash then text, is unchanged: printing and
  `at(i)` after a sort are what they were. `find_sorted` is a branchless lower bound over
  the run, then confirms each child whose key equals the one asked, by its tag, as the
  scan does (two tags can share 30 bits; the first one confirmed is the first of its
  duplicates). It loads the query's symbol entry for its hash, which the old search did
  too, and one child.
- **What keeps the run right.** `sort_for_lookup` writes the sorted keys after `finish()`,
  which now clears the sorted flag, since the keys it writes are identity keys. `set()`
  on a sorted array turns sorting off and first writes the whole run back to identity
  keys (`Array::unsort`), an O(n) step only at that transition, so the scan that follows
  finds every child; D77's rule for a child re-tagged in place holds in both modes.
  `meta()` scans with whichever key the array holds. A cache keeps the sorted flag in the
  header, and its loader writes each child's key as its parent's run takes it
  (`Array::run_key`); the format is unchanged, since a cache stores no run.
- **The threshold.** Sorting stays opt-in: it reorders the children, which is not only a
  speed choice. Cold, sorted now ties linear at 16 to 20 children and wins from 100 up;
  at 8 it is still about 35 ns slower (130 against 96 ns), with the same cache misses
  under cachegrind and about 45 more instructions. A scan of the sorted run below 17
  children was tried: 10 to 15 ns better cold at 8, but twice the warm cost there (20
  against 10 ns) and 12 ns worse cold at 16, so the search stays one loop. Warm, sorted is
  faster than linear from 8 children on.
- **A table read every record twice** (finding 22). `build_table` read each record into a
  scratch row to measure the pool, then read it again into the block. Now each record is
  read once, into a zeroed buffer from the Config's allocator laid out as the block's
  rows, its pool measured from the row as read and its errors reported then; once the
  block is sized the rows are copied in and relocated in place, in the same order, so the
  block is byte for byte what it was, padding included. The buffer is the rows' size
  (655 KB at the review's 10,240 rows of 64 bytes), held for the build. A list of nested
  views still reads each element twice, once to measure and once in place: the review's
  stack has none, and keeping read elements would need a growable store whose pointers
  move under the recursion.
- **A curve's padding came from the stack.** The relocator built a moved `Curve` on the
  stack and copied the whole object into the block, so its two padding bytes were whatever
  the stack held: under ASan the test below saw `53 57` where the build had left 0, in
  the two-pass build as much as this one. The moved curve is now made in zeroed bytes, so
  a block, and the image written from it, no longer varies there from build to build.
- **Numbers, lookup** (release, not shipping, this machine, a 4-core Xeon at 2.1 GHz):
  `find_float` by a held Symbol, at a random array and key. Cold: about 4M children in
  arrays of each size, each read from its own text, far beyond the caches; warm: one
  array. Median ns of five rounds, main and this commit interleaved, each round the
  median of five runs of 2M lookups (range in parentheses):

  | children | | linear, main | linear, D320 | sorted, main | sorted, D320 |
  |---:|---|---:|---:|---:|---:|
  | 8 | cold | 95.4 (90-104) | 95.6 (88-104) | 315.8 (311-344) | 130.1 (120-135) |
  | 8 | warm | 18.0 (18-19) | 17.1 (17-18) | 36.1 (36-38) | 10.8 (10-11) |
  | 20 | cold | 133.6 (122-170) | 136.5 (117-178) | 462.4 (445-494) | 142.0 (120-149) |
  | 20 | warm | 20.9 (21-22) | 20.6 (20-23) | 46.5 (46-48) | 11.4 (11-12) |
  | 100 | cold | 225.0 (210-244) | 222.8 (206-241) | 576.2 (500-778) | 147.0 (140-165) |
  | 100 | warm | 33.6 (33-35) | 34.6 (33-37) | 68.3 (68-72) | 13.2 (13-14) |
  | 1,000 | cold | 525.1 (508-533) | 516.7 (503-520) | 786.1 (710-856) | 208.5 (199-219) |
  | 1,000 | warm | 175.1 (171-180) | 181.1 (170-188) | 115.7 (114-119) | 21.1 (21-22) |
  | 10,000 | cold | 1,978.7 (1,956-2,088) | 1,961.8 (1,951-1,982) | 1,172.7 (1,114-1,273) | 249.1 (247-260) |
  | 10,000 | warm | 1,546.1 (1,533-1,571) | 1,549.3 (1,545-1,561) | 204.7 (198-211) | 32.3 (31-33) |

  The linear columns are the same code; their differences are this machine's noise.
  Cachegrind with cache simulation (D1 32 KB, LL 8 MB; cold over 400k children, about
  four times the LL), per lookup, instructions / D1 read misses / LL read misses, runs of N and
  2N differenced (the counts include the benchmark's loop and the float conversion):

  | children | | linear (both) | sorted, main | sorted, D320 |
  |---:|---|---:|---:|---:|
  | 8 | cold | 215 / 6.0 / 3.76 | 350 / 8.5 / 5.91 | 259 / 6.0 / 3.77 |
  | 20 | cold | 251 / 6.4 / 3.61 | 397 / 11.9 / 7.57 | 268 / 6.5 / 3.56 |
  | 100 | cold | 490 / 8.4 / 3.09 | 485 / 18.0 / 8.58 | 285 / 8.5 / 3.11 |
  | 1,000 | cold | 3,199 / 35.4 / 9.39 | 609 / 31.4 / 12.85 | 314 / 11.2 / 4.54 |
  | 10,000 | cold | 30,246 / 314 / 2.91 | 742 / 49.1 / 9.97 | 348 / 14.9 / 3.20 |
  | 1,000 | warm | 3,199 / 2.3 / 0 | 610 / 11.9 / 0 | 313 / 3.4 / 0 |
  | 10,000 | warm | 30,247 / 93.2 / 0 | 742 / 32.9 / 0 | 349 / 7.7 / 0 |

  Below 1,000 children every warm row misses 0.25 a lookup in D1 and none in the LL, in
  both modes and commits. `tools/count_instructions.py --case lookup lookup_text` (the
  linear path, which must not move): lookup 209.0 against 209.0, lookup_text 377.0
  against 377.0.
- **Numbers, table build:** the review's stack (10,240 rows of `Move`, 64 bytes, a symbol
  list and two strings each), the rebuild a record-field `set` and `apply_edits` cause,
  less the same edit without the table. Median ms of 101 edits (21 at -O0), five rounds
  interleaved; the -O0 row builds Baker and the game's generated reader at -O0:

  | | main | D320 |
  |---|---:|---:|
  | release | 1.503 / 1.493 / 1.517 / 1.507 / 1.531 | 1.362 / 1.374 / 1.342 / 1.421 / 1.365 |
  | -O0 | 26.00 / 25.17 / 25.45 / 25.42 / 25.22 | 15.95 / 15.92 / 16.03 / 17.16 / 15.92 |

  Medians 1.507 against 1.365 ms (-9%) and 25.42 against 15.95 ms (-37%). Instructions
  under cachegrind, per edit with and without the table: 21.3M against 17.7M (-17%)
  release, 275M against 179M (-35%) at -O0. The release time falls by less than the
  instructions: the copy of the rows and the buffer's first touch cost some of it back.
- **Tests.**
  - `test_lookup.cpp`: sorted and linear find agree, and agree with a scan of the nodes,
    at 0, 1, 2, 8, 20, 100, 1,000 and 10,000 children, with repeated tags, metadata,
    numbers, symbols, `''`-tagged arrays and tagged commands among them, `meta()` too;
    through a cache round trip; after three `set()` edits, which turn sorting off; and
    sorted again. Two names whose hashes share the run's 30 bits, found by hashing until
    they collide, ordinary and metadata, with duplicates of each interleaved: each finds
    its first child, and a name absent whose key is present finds nothing.
  - `test_table.cpp`: every table of the fixtures, and of 300 moves and 40 items with
    strings, symbol lists, lists of nested views, nested views, curves, aliases and a
    record in error (reported once per build), is byte for byte the block a replay of the
    two-pass build writes over it at its own addresses: each row zeroed, read in place
    and relocated into the pool in row order. Filling the read buffer with 0xAA instead of
    zero fails it, on the padding, and so did a curve's stack padding under ASan.

## D321. A layer check interns no path; the Watcher calls the system, and lists files by hash

*From the six-part TD review (`dev/td-review-2026-11.md`, findings 27 and 28).*

- **A check's paths are text** (finding 27). `Config::check_layer`, `check_layer_text`,
  `LayerChecker` and `tools::layer_effect` interned each changed leaf's dotted path as a
  `Symbol` for `LayerEffectEntry::path`, and symbols live until the program ends: a candidate
  from outside, refused and sent again with other paths, grew the table without a bound,
  past what `ParseLimits::max_new_symbols` bounds for the read. 1,000 different refused
  candidates, each one path of names the stack has, added 999 symbols; the first check of
  a 400-row overlay added 401.
  - **Breaking: `LayerEffectEntry::path` is a `Ref<String>`,** the dotted text, as a
    declaration's name is. Its callers in the repository read `path->view()` (the host
    commands, the harness and live-ops examples, the tests). The console's `config.effect`
    still writes the path as a symbol, interning it there: it reports a layer the stack
    holds, whose names were read already, and its output does not change.
  - **One arena for a report's texts.** A solo `String` per entry, the rule for anything that
    is not a load (D64), cost 3.7% more instructions than interning (a `malloc` and a `free`
    per entry); the report's texts go into one arena instead (`ReportTexts`), from the
    default allocator as `List`'s items are, sized from the leaves' paths so that a check
    allocates its first block once. Each `Ref<String>` counts the arena, which goes with the
    last entry.
  - **What is left.** The candidate's own names are interned by its read, as before, and
    bounded by `max_new_symbols`; the layer's name is interned once. The check still parses
    each leaf's path into a `Path` (finding the tags it names, not adding any): with
    `leaves_of` building each path's text, that is most of what remains of a check.
    `tools::diff` keeps a `Symbol` path: it compares two layers the stack has read.
- **The Watcher** (finding 28).
  - **Stamps from the system.** `file_stamp`, a reload's scan's stamper (D314), and each
    poll's stamp of a file without a watched directory went through `std::filesystem`
    (`last_write_time` and `file_size`, two calls, and a `path` built from the string, two
    allocations a stamp). Now one `stat` on POSIX, one `GetFileAttributesExW` (an entry's
    stored path) or `GetFileAttributesExA` (`file_stamp`'s string, in the code page
    `std::filesystem::path` converts with) on Windows, and nothing allocated: a path under 512
    bytes is terminated on the stack, as for `fopen`. The stamp reports what it did: the write time on
    `file_clock_now_ns`'s clock, the size of a regular file (0 for a directory), present if
    the call succeeds. On POSIX the write time is `st_mtim` as nanoseconds since 1970, what
    libstdc++'s file clock gave converted; under libc++ it no longer carries the conversion's
    few microseconds of drift. On Windows the FILETIME goes through `std::chrono::file_clock`,
    which counts the same 100 ns ticks from 1601, and the same `clock_cast` as before, so
    stamps and `file_clock_now_ns()` agree as they did. One difference: the Windows call does
    not follow a symbolic link, where `std::filesystem` did.
  - **`watch()` is linear.** It scanned the files listed so far for each file, the files
    listed before for each file, and the directories kept for each file. It now finds each
    in an open-addressing index by hash (`Index`), built once a call.
  - **Its state on Baker's allocator,** `default_allocator(MemoryKind::Tools)`: the entries,
    the directories, the change list, and the entries' disk paths and file names, which
    are offsets into one buffer of the system's characters (UTF-16 on Windows) in place
    of a `std::filesystem::path` and a `std::string` an entry.
  - **What is left.** `watch()` still normalizes each path with
    `std::filesystem::path::lexically_normal` and takes its file name and parent through it,
    about ten allocations a file on the global heap; a normal form of our own would have to
    match it on Windows (root names, both separators), which no test here can run. `watch()`
    runs when the stack's list of files changes, never in a frame.
- **Numbers** (release, not shipping, this machine, a 4-core Xeon at 2.1 GHz; main is a
  worktree of 201d369, and the two binaries ran interleaved):

  | the layer check, `bench_layers` (122 KB stack, 9.8 KB overlay), best of its runs | main | D321 |
  |---|---:|---:|
  | `check_layer` (tree), five rounds | 305.9 / 307.3 / 303.5 / 307.5 / 352.9 µs | 286.4 / 291.8 / 283.9 / 287.4 / 335.2 µs |
  | `check_layer_text` | 438.8 / 373.9 / 368.4 / 387.2 / 380.7 µs | 356.2 / 352.5 / 352.5 / 380.9 / 414.7 µs |
  | `LayerChecker::check_text` | 443.1 / 383.1 / 381.4 / 383.3 / 440.4 µs | 357.2 / 358.8 / 357.1 / 381.6 / 415.2 µs |

  | symbols a check adds (`Symbol::table_size`, 2,000-item stack, `existing_only`) | main | D321 |
  |---|---:|---:|
  | the first check of a 400-row overlay | 401 | 1 (the layer's name) |
  | 100 more checks of it | 0 | 0 |
  | 1,000 different refused candidates, each one path of names the stack has | 999 | 0 |

  `tools/count_instructions.py --case check check_pinned` (a check of the same 400-row
  overlay, whose path symbols exist after the first, so this is a lookup each, not a new
  symbol):

  | case | main (201d369) | D321 | change |
  |---|---:|---:|---:|
  | check | 3,960,165.2 | 3,932,918.3 | -0.69% |
  | check_pinned | 4,554,299.5 | 4,523,956.0 | -0.67% |

  The instructions move less than the time: a symbol lookup is a hash and a probe into a
  table of every name the program has, a cache miss more than an instruction count. With a
  solo `String` per entry instead of the arena the same cases were +3.66% and +3.19%.
  These counts do not show the review's 15%: with the path symbols already made, the
  dotted path's lookup was about 2% of the `check` run's instructions under callgrind (the
  symbol constructor, inclusive, 7.8% on main and 5.7% here). The rest of the symbol cost is
  the tag lookups of each leaf's `Path` (`Path::Path`, 7.6% on both sides), which remain.

  | the Watcher (files in 10 directories; best of 7, three rounds) | main | D321 |
  |---|---:|---:|
  | `watch()`, 100 files, first | 217 / 245 / 227 µs, 1,243 allocations | 148 / 152 / 134 µs, 1,050 |
  | `watch()`, 100 files, again | 202 / 203 / 210 µs, 1,213 allocations | 123 / 122 / 119 µs, 1,010 |
  | `watch()`, 2,000 files, first | 5,020 / 5,153 / 4,950 µs, 24,047 allocations | 2,641 / 2,754 / 2,622 µs, 20,055 |
  | `watch()`, 2,000 files, again | 6,160 / 6,112 / 6,156 µs, 24,017 allocations | 2,517 / 2,604 / 2,513 µs, 20,010 |
  | a poll, 2,000 files by notification and 100 by stamp, stamps not due | 0.40 / 0.43 / 0.35 µs | 0.33 / 0.34 / 0.34 µs |
  | the same, stamps due | 160.6 / 160.9 / 163.9 µs | 117.5 / 117.2 / 114.0 µs |
  | `file_stamp`, a file written an hour ago | 928 / 941 / 931 ns, 2 allocations | 400 / 409 / 401 ns, 0 |

  No poll allocated on either side. The test below, with paths that reach no disk, gives
  the shape: re-watching 1,000 and 16,000 files took 7.3 ms and 1,735 ms on main (debug),
  237 times for 16 times the files, and 0.25 ms and 5.0 ms here, 20 times.
- **Tests.**
  - `test_layer_check.cpp`: a refused candidate whose paths are new combinations of names
    the stack has adds no symbol at its first check, nor in 1,000 more through
    `check_layer`, `check_layer_text` and a `LayerChecker`; 1,000 different refused
    candidates add none. Interning the path again fails it at the first check. The other
    layer tests read `path->view()`.
  - `test_watcher.cpp`:
    - `file_stamp` of a file and of a directory, written an hour before, equals the stamp
      made from what `std::filesystem` reports of them (through the stamp hook); a missing
      file has none. It passes on main too: the stamps are the same;
    - five `file_stamp`s of an unchanged file allocate nothing, nor do five polls that stamp
      a file whose directory appeared after `watch()`; main allocates 15 times;
    - re-watching 16,000 paths takes less than 64 times re-watching 1,000; main takes 237
      times.
  - `test_watcher.cpp` and `test_live.cpp` pass unchanged otherwise.

## D322. The console's budget and byte cap; tool code out of a shipping Live

*From the six-part TD review (`dev/td-review-2026-11.md`, findings 18, 19 and 20).* The
console answered every queued line in one poll, 1,000 requests in 1.74 ms of one frame, and
kept whatever a client sent or would not read. A shipping build linking `host::Live` carried
the console's `config.*` commands and what they reach, and bound them; the shape validator
carried the shape library's tool code. The owner chose a per-frame budget set by the host
and a byte cap per connection, and to split tool code out of shipping, binding `config.*`
only outside it.

- **`ConsoleOptions`** (`Console(ctx, options)`, and `LiveOptions::console`, whose log is
  Live's unless set):
  - `budget_ns`, 0.5 ms by default. A poll answers lines until that much of it is spent and
    leaves the rest, in order, for the next poll. The clock (`steady_now`) is read when the
    poll answers its first line and after each line, never in a quiet poll, so a poll
    overruns by at most one line and always answers one. The budget is the poll's, shared
    by every client; the client answered first turns each poll, so a busy client cannot
    keep the others waiting. 0 answers everything, as before.
  - `max_bytes`, 1 MB by default. A client holding more than the cap of unanswered input is
    dropped and `log` told. Output is capped by holding the client's lines unanswered while
    more than the cap of its replies waits unsent, not by dropping: one reply may be larger
    than the cap (the 4 MB reply the console's tests send, or a reference written as JSON),
    and a tool that sent one request must get it. A client that sends without reading
    stops being answered, then fills its input and is dropped. 0 is no cap.
- **A shipping `Live` binds no `config.*`,** so `tools::bind_config_tools` and `layers.cpp`
  (`diff`, `layer_effect`) are not linked. The commands are tool code a game links on
  purpose, and `eval {config.get ...}` is tested in shipping, so under `kShipping`
  `run_command`'s load binds them itself before the open, where Live binds them before
  `#autorun` elsewhere. A shipping `Console::poll()` is empty, and `Watcher::Impl::watch`,
  which only a development build calls, is inline, so neither is emitted.
- **The shape library's tool code is its own file,** `src/shape/shape_tools.cpp`:
  `write_json`, `unused`, `asset_uses` and `key_uses`. The check's walk, `type_text` and
  `table_path` are shared through `src/shape/impl.hpp`. A static library links an object
  only for a symbol it needs, so a game that adds only `shape::validator()` no longer
  carries them. Still in `shape.cpp`, because the views code beside it is being changed
  elsewhere: `view_digest` and its helpers and `contract_set`, about 5 KB.
- **Sizes** (GCC, Release, `BAKER_SHIPPING=ON`, this machine; bytes of text from `size`, and
  the stripped file):

  | program | main (0509a61) | D322 | change |
  |---|---:|---:|---:|
  | opens a `Live` (with the four validators), three frames: text | 1,779,179 | 1,621,251 | -157,928 |
  | the same, stripped | 1,797,232 | 1,633,040 | -164,192 |
  | adds `shape::validator()` to a Config and loads: text | 1,155,275 | 1,141,715 | -13,560 |
  | the same, stripped | 1,166,096 | 1,153,808 | -12,288 |
  | `examples/host` (the commands too), stripped | 2,247,712 | 2,239,520 | -8,192 |

  By object, in the first program: `tools/console.cpp` 40.8 KB and `tools/layers.cpp`
  60.0 KB gone, `host/watcher.cpp` 20.2 to 2.2 KB, `host/console.cpp` 9.7 to 0.8 KB; and
  `shape.cpp` 152.5 to 138.9 KB in the second. The review's 420 KB was not reproduced here:
  in this build what a shipping Live linked that only tools use came to about 130 KB, now
  gone. What remains is not tool code by this measure: `rules.cpp` is the rules validator,
  which a shipping Live keeps for the checks of an overlay (D307), and `config_write.cpp`
  (72 KB) is reached from `config.cpp` through a shared helper; splitting that is a
  question for the core.
- **Console timing** (Release, not shipping, this machine; 1,000 queued `(I {+ I 1})`
  requests from one client, five rounds):

  | | main (0509a61) | D322 |
  |---|---|---|
  | polls that answered | 1 | 4, then 2 in each later round |
  | the slowest poll | 1.64 to 1.91 ms | 0.546 to 0.562 ms |
  | all 1,000 answered, total | 1.64 to 1.91 ms | 0.90 to 1.79 ms |

- **Tests.**
  - `test_console.cpp`: 1,000 requests of 10 µs each are answered once each, in order, each
    reply its request's, over at least 20 polls, the slowest under 50 ms (0.54 ms here); a
    budget of 1 ns answers exactly one line a poll, and 0 answers more than 100 of 500
    10 µs requests in one poll; a client
    sending 10,000 bytes with no line end past a 4 KB cap is dropped with a log line while
    another is served; a client that does not read, sending 100 requests of 400 KB replies
    past a 64 KB cap, stops being answered and is kept, then reading gets all 100 in order.
  - `test_live.cpp`: Live passes `console` and its log to the console (a client past the
    cap is logged, the next request answered); under `kShipping`, `config.get`,
    `config.layers` and `config.explain` are not bound, and the first test's `#autorun`
    function, which calls `config.get`, fails there and returns 6 elsewhere; outside it,
    `config.get` and `config.set` are bound, and `config.write_back` only with
    `console_write`.

## D323. A curve read from a load bakes at its first sample; float results stay as they are

*Findings 25 and 29 of `dev/td-review-2026-11.md`, and the owner's decisions on them.*

- **Curves (finding 29).** A curve read from a tree sampled its nodes: each key's numbers
  read through their arrays, about three times a host's points, and `find<Curve>` checked
  every point at each read. The owner chose that the first sample bake the curve and cache it
  beside the node until it changes.
  - **Where the copy lives.** In the load that holds the curve's array: an `Arena` gains an
    atomic pointer to a `CurveCache`, made at the first sample of one of its curves and freed
    in `Arena::free` with the load's blocks. The `Array` header, the `Owner` and a solo
    block are unchanged, so no array pays for it. A copy cannot outlive its nodes, and a
    later array at the same address belongs to a later load with its own cache.
  - **Threads.** The cache is a fixed table of 128 slots. A slot is filled once by a
    compare-and-swap and never emptied before the load is freed, so a reader finds a copy
    with acquire loads alone, takes no lock, and no copy is freed while a `Curve` may view
    it. Two threads that bake the same curve at once both bake it; the one whose
    compare-and-swap loses frees its copy and takes the winner's. Copies come from the
    default allocator (tagged Trees), which already serves any thread, and not from the
    load's own allocator, which need not.
  - **Bounded.** At most 64 copies and 8,192 points a load (about 330 KB at the worst);
    a curve past either, or one in an array built outside a load (a solo array: a host's
    `set`, a script's array), samples its nodes, as before. A miss costs one allocation and
    a read of each point.
  - **Until it changes.** A changed curve is a new array, from a new load or a layer,
    and bakes at its own first sample. `Array::set` on an array of a load moves the load's
    cache to a new epoch, and a copy of an older epoch is passed over, so the curve bakes
    again; the stale copy keeps its slot until the load is freed.
  - **The read.** `read_curve` on an array's own values looks for a copy (without baking)
    and, when it finds one, returns a `Curve` over it without checking the points again:
    they were checked when it was made, and the load's arrays have not changed since. A
    `Curve` read from a tree carries the array it was read from, in a union with the points
    pointer and a flag in its padding, so `sizeof(Curve)` stays 24 and the views' layouts do
    not change. `Curve::sample` on such a curve finds or makes the copy and samples it.
  - **Numbers** (release, this machine, 4 cores at 2.1 GHz; main is a worktree of 0509a61,
    both built with this commit's `bench_lookup.cpp`, five runs a side interleaved; median
    and range):

    | row (`bench_lookup`) | main | D323 |
    |---|---:|---:|
    | curve sample, 4 points monotone, from a load | 63.4 ns (63.1–64.2) | 25.8 ns (25.8–26.4) |
    | the same, 16 points | 64.9 ns (64.8–109.8) | 26.8 ns (26.7–26.8) |
    | the same over a host's points, 4 / 16 | 19.9 / 21.1 ns | 20.0 / 21.5 ns |
    | `find<Curve>` and a sample, 4 points | 93.1 ns (92.3–95.1) | 45.4 ns (45.3–45.6) |
    | the same, 16 points | 133.7 ns (133.5–219.3) | 46.3 ns (46.1–49.3) |

    The review's 95 ns is the `find<Curve>` row: it is now 45 ns, whatever the points. What
    is left over a host's curve is the lookup, the check of the leading symbols and the
    cache's probe.
  - **A row that moved with layout.** In the same binaries `find_float, avg` and `last`
    read 9.1 and 11.3 ns on main against 11.6 and 17.1 ns here. Their code is inline and
    unchanged: `tools/count_instructions.py --case lookup lookup_text call` gives 209.0,
    377.0 and 312.0 instructions on both sides, and built with main's `bench_lookup.cpp`
    (no curve rows) the two sides read 8.7–9.2 / 10.8–11.4 ns against 8.5–8.8 / 10.5–11.4
    ns. The curve rows' inlined code moves the loop in the benchmark's `main`.
    `tools/bench_compare.py --bench lookup call` (whose base builds main's benchmark file)
    found every `call` row within its ranges.
  - **Tests** (`test_curve.cpp`): four curves (monotone, catmull-rom looped, linear with
    slopes extrapolated, constant) sample to the same bits from the tree's nodes, from the
    first (baking) sample, from a host's copy of their points, and from a later read, which
    views the copy with the same mode, extension and points; reading alone bakes nothing. A
    new tree bakes its own; `Array::set` on a load's point makes the next read unbaked and
    its sample the new value, then baked again (without the epoch it reads the stale copy);
    a solo array's curve is never baked. 70 curves in one load: 64 are baked, and all
    sample right. Four threads read and sample a load's eight curves 400 times each, over
    four loads, racing to bake them; CI runs it under ThreadSanitizer. The golden-bits test
    of D245's FMA check now samples baked copies, and passes unchanged.

- **Float results (finding 25): not changed.** The owner chose to widen a native `float`
  result exactly (`static_cast<double>`) and to print a double with the float's shortest
  digits when `double(float(d)) == d`. Before applying it, the print rule was measured
  against existing output, as the brief asked, and it changes output and breaks the
  writer's promise that text reads back as the same double, so nothing of it is applied
  here and the owner decides again:
  - **Read-back.** `format_double` writes the shortest text that reads back as exactly `v`.
    For 1.1f widened, that rule would print `1.1`, which reads back as the double nearest
    1.1, not as 1.100000023841858: the value changes on a write and a read. Of 199,254
    random finite float bit patterns, 4,929 (2.5%) print float digits that read back as the
    same double; the other 97.5% do not. So "print, then parse, gives the same double" over
    floats cannot hold under the rule; what can hold is that the parsed double narrows to
    the same float and prints the same text again.
  - **Existing output that would change.** `test_write.cpp` pins `Node(0.1f)` as
    `0.10000000149011612` ("a float widened exactly"), which would print `0.1`. A double
    that is float-exact but whose shortest text is longer than the float's would print
    differently and read back as another value: every whole double from about 2^47 up with
    24 significant bits, such as 2^53, now `9007199254740992`, which would print
    `9.007199e+15`; and an authored long decimal such as `0.10000000149011612`.
  - **The corpus.** Of 37,417 numbers in the repository's `.dta`, C++, Markdown, text,
    JSON and Python files (outside `third_party/` and builds), 34,321 are float-exact, and
    24 would print differently: none in a `.dta` file of `tests/` or `stacks/`, and all of
    them integers in C++ (which Baker reads as ints, so they are unaffected) or the cases
    above: 2^53 in `stacks/base/include/base/rng.hpp` and `tests/data/test_core.cpp`, 2^60
    and 2^63 as doubles in tests and `node.cpp`, and `0.10000000149011612` in
    `test_write.cpp` and `dev/syntax-survey.md`.
  - **What the widening alone gives.** With `to_result` widening (a trial, not committed),
    `bench_call`'s `{bob grow 0}: native method` went from 52.9 to 25.0 ns (6.0f, which the
    present code converts at its first digit). A standalone loop over the conversion:
    58.2 ns a float for authored values of up to four digits, 1,453 ns for random bit
    patterns (most fall to the `%g` search), against 0.6 ns widened.
    `std::to_chars(float)` followed by fast_float, a faster exact conversion with the same
    output for authored values, measured 57.3 and 61.7 ns: no gain where it matters, and it
    writes large whole floats with their exact digits where the present code rounds them.
  - **Options for the owner:** the rule as chosen, with `test_write`'s pin changed and
    read-back promised only to the float (and, to keep whole doubles exact, applied only
    where the float's digits are no longer than fixed notation would be); widening with
    exact printing, so logs show `1.100000023841858`; or the present conversion kept.
  - **The owner kept the present conversion.** A native function's `float` result is still
    converted through its shortest decimal (1.1f becomes 1.1 exactly), at 25–45 ns a result;
    every written value reads back as the same double, and no output changes.

## D324. A table section without relocations, IDs on request, strings once; view members by alignment

*The November review's findings 21 and 30 (`dev/td-review-2026-11.md`), as the owner decided
them: a table keeps an ID column only if its view asks for lookup by ID, strings are
de-duplicated, and generated struct fields are reordered by alignment.*

- **`(@view by_id)`: the view asks for lookup by ID** (finding 21). Nothing declared it: a
  shape says nothing of IDs, which records carry as `(@id ...)` metadata, so every table kept
  a `RecordId` per row and a sorted `(RecordId, row)` index, 40 bytes a row, whether or not
  the game ever called `index_of(RecordId)`. The rule chosen is the simplest the owner's
  words allow: a shape marked `(@view by_id)` in place of `(@view)` keeps both; any other
  keeps neither. The generator writes `static constexpr bool kById` on every struct,
  `add_table<T>` passes it as `TableSpec::by_id`, and `BakedTable::by_id()` reports it.
  Without it, `index_of(RecordId)` is nullopt and `id_of(i)` empty; the tree keeps the IDs
  for `find_by_id`, `id_validator` and the tools. `by_id` is in the view digest (a header
  generated without it reads as drift) and is refused on a shape that is not `(@keyed)`.
  The golden `move` and the content-tables example are `(@view by_id)`; `item` is not. The
  shape JSON (`baker.shapes/1.8`) does not report it yet.
- **Each distinct string once** (finding 21). The pool took 16-aligned room for every
  string of every row. Now strings are aligned to 1, and the measuring pass finds each
  string's place by its text: first against the last text of the same member (one slot per
  member offset, which a column of repeated values hits without hashing), then in a
  `HashMap<std::string_view, size_t>` of the texts so far; the writing pass replays those
  places in order, copying only the first of each, so no text is looked up twice. Empty
  strings share one terminating byte. Curve points align to `alignof(CurvePoint)` and a
  list's elements to the largest power of two dividing the element size, at most 16.
- **No relocation list** (finding 21). A table section was the block's bytes and then a
  12-byte record (offset, kind, value) for every pointer and symbol in it: nine a row on the
  review's stack, 36% of the section. Now the writer copies the block, zeroes its header
  (which held this process's pointers, so two builds of the same data wrote different
  images; they now write the same bytes) and writes each pointing slot in a file form in
  place: a string as (offset, size), a packed list as (offset, size, packed), a curve as
  (offset, size, mode, extend), a symbol as 1 + its index in the section's names (0 for
  the empty one); null is `UINTPTR_MAX`. The reader copies the block and walks the same
  slots the writer did, through the view's fix-up list per row (nested views and list
  elements included) and then the tags, the key entries' alias symbols and the parents'
  tags, checking every offset and extent against the block and every array the header
  places for alignment and size; key, parent and ID entries must name rows that exist. The
  slots are found by the fix-up list, so the section carries no list of them. The name
  table is found by a `HashMap<Symbol, uint32_t>`, where it was a linear search per symbol.
- **The image is version 3** (D309 made it 2): the table section's layout changed. A
  version-2 image is refused by name ("of version 2; this build reads version 3"), and a
  section whose `by_id` differs from the compiled view's is refused as "the view's lookup by
  ID differs", beside the digest, size and fix-up checks.
- **Members by alignment** (finding 30). The generator kept the shape's field order: the
  golden `Scalars` was 40 bytes with 33 used, `Move` 104 with a 2-byte and a 7-byte hole.
  Now `view_members` (`src/shape/view_members.hpp`) orders a view's members by alignment,
  largest first, in declaration order within one alignment (a stable sort): a pointer and
  what holds one (`string_view`, `Symbol`, `ListView`, `Curve`) count as 8, `int64`,
  `uint64` and `double` 8, `int32`, `uint32` and `float` 4, 16-bit ints 2, 8-bit ints and
  `bool` 1, and a nested view its largest member. On a 32-bit target the pointer members
  are 4 and the order is still the generated text's, which may leave padding there. Names
  are unchanged; the struct and its fix-up list follow the order, so the fix-up list's
  offsets ascend; the reader's cases and its required bits keep the shape's order, so a
  missing field is still named as before.
  - **The digest spells the fields in the struct's order**, so it is a digest of the
    layout: two shapes whose fields differ only in order across alignments make the same
    struct and the same digest; an order change within one alignment moves it, as does
    `by_id`. Every golden digest changed. A header the old generator wrote has the old
    digest: `check_views` reports it, and the image check refuses its sections by digest.
  - **What depends on member order:** the fix-up lists (generated with the struct, so
    `fixups_hash` in the image check follows), the digests (above), and aggregate
    initialization: no code in the repository initializes a generated view by position (the
    `Vec2{0, 1}` in the tweak tests are their own structs). `docs/cpp.md` says to
    initialize a view by member name.
  - Golden headers regenerated by the shape test (`BAKER_UPDATE_GOLDEN=1
    baker_shape_tests`).
- **Sizes**, 64-bit:

  | struct | before | after |
  |---|---:|---:|
  | golden `Move` | 104 B | 96 B |
  | golden `Scalars` | 40 B | 32 B |
  | golden `Item` | 40 B | 40 B (4 bytes of tail padding either way) |
  | golden `Vec2` | 8 B | 8 B |
  | the review's `Move` | 64 B | 64 B (no padding either way) |

  The review's stack (64 fighters × 160 moves, 10,240 rows of `Move`, two strings and a
  symbol list each, not `by_id`), its views regenerated by each side's `baker_bake`:

  | | main (0509a61) | D324 |
  |---|---:|---:|
  | the table's block | 1,967,208 B | 1,229,960 B (-37%) |
  | the image's table section | 3,075,780 B | 1,231,840 B (-60%) |
  | the image | 9,610,896 B | 7,766,952 B |

  Of the block's 737,248 bytes: 409,600 are the ID column and index (40 B a row) and
  327,663 the strings (two 16-byte slots a row, now one copy each of the few texts). Of the
  section's further 1.1 MB, the relocation list was 1,105,920 bytes (nine records a row).
- **Costs** (release, not shipping, this machine; main is an export of 0509a61 built beside
  it, the same data and driver):
  - **Cold open from the image**, the whole process under cachegrind: 40.67M instructions
    against 37.41M; peak 18.2 MB against 15.7 MB, page faults 4,693 against 4,072. Timed,
    five interleaved runs: 14.81 / 14.12 / 11.02 / 13.91 / 12.37 ms against 12.64 / 9.70 /
    9.26 / 9.96 / 10.75 ms. Warm open, best of three, five rounds: 3.63 / 3.59 / 3.64 /
    3.99 / 3.59 ms against 3.36 / 4.82 / 3.28 / 3.27 / 3.32 ms (the 4.82 a noisy round).
  - **The table's rebuild after a record-field edit:** per edit under cachegrind, 17.62M
    instructions against 18.36M (+4%), the same edit without a table 51k against 69k. The
    measuring pass's lookup and the replay cost about 53 instructions a string; a smaller
    block saves memset and copy (57.7M against 41.5M memset over 21 builds). A first
    version looked every string up in the hash map, at +18%; two texts of the review's rows
    shared one slot of a cache keyed by the text's length and ends, so the cache is keyed
    by the member's offset. Timed, `set` and `apply_edits` with the table, medians of 40,
    five interleaved rounds: 1.316 / 1.356 / 1.366 / 1.442 / 1.354 ms against 1.359 /
    1.377 / 1.382 / 1.376 / 1.351 ms; four more allocations an edit (79 against 83: the
    map's buckets and node, the places).
  - `bench_view`'s table rows, golden `move` (`by_id`): by index 0.68 ns, by ID 6.29 ns,
    as before.
- **Tests.** Block byte-identity with the two-pass build (D320's test) is no longer the
  test, since the pool's layout changed. In its place:
  - `test_table.cpp`:
    - every row of every table, of the fixtures and of 300 moves and 40 items (strings, ten
      texts among 225 names, symbol lists, lists of nested views, nested views, curves,
      aliases, IDs, a record in error), reads back what `ViewReader<T>::read` reads from
      its record, found by the row's path;
    - rows with the same name point at the same bytes, empty strings share one, and the
      same rows with every name distinct take more than 2,600 bytes more;
    - `Item` (not `by_id`) keeps no IDs: `by_id()` false, `id_of` empty and
      `index_of(RecordId)` nullopt for a record with an `(@id ...)`; the golden `Move`
      registered through a `TableSpec` without `by_id` builds a block exactly 300 × (16 + 24)
      bytes smaller, finds no ID, and reads every row the same;
    - a section written and read back gives tables whose every row, ID, alias and parent
      reads as the tree's; two builds write the same bytes (under ASan they did not until
      `IdEntry` and the curve's file form carried their padding as a zero member, since a
      struct copied from the stack keeps the stack's padding); a section is refused for a
      view whose `by_id` differs, and as damaged when truncated or when its row count
      reaches past the block; a version-2 image is refused naming both versions.
  - `test_view.cpp`: the golden structs' member offsets follow alignment, `Scalars` is
    32 bytes and `Move` 96 on 64-bit, and the fix-up list's offsets ascend.
  - `test_shape.cpp`: the digest's text lists fields in the struct's order; the same
    fields across alignments in another order hash the same, an order change within one
    alignment and `by_id` do not; `(@view by_id)` on an unkeyed shape is refused, and on a
    field is "(@view) or (@view no)".

## D325. An image's layer sections trust the image's checksum

*The follow-up the review left after D309: loading the stack image in place.* The owner
weighed loading the image without copying it, which would make one buffer, shared by every
layer and table from the image, the owner of their bytes, against what it saves: about 7–8 MB
of peak memory and 1–2 ms on the review's 8 MB image. The owner chose only the cheap part.
The copies stay; the second checksum goes.

- **Why there was a second checksum.** `read_image` checks the whole file's checksum (D309)
  before handing out any section. Each layer section was then read by `read_cache_bytes`,
  which checked the section's own cache checksum over the same bytes again.
- **`detail::read_image_layer`** reads a layer section as `read_cache_bytes` does, with the
  cache's checksum skipped (`load`'s `trusted`). Every structural check still runs: magic,
  version, platform, sizes, offsets, the symbol table's bounds, the cipher. The public
  `read_cache_bytes` still checks everything, since its bytes come from anywhere. Someone
  who can rewrite an image can rewrite both checksums, so nothing is weaker against
  tampering; a corrupted image is still refused by the image's checksum.
- **Not done, by the owner's choice:** in-place loading (a shared buffer, sections padded to
  16, a version-4 format), and a host hook for memory-mapped images.
- **Numbers** (release, not shipping; the review's stack regenerated for D324's views, a
  cold open of the image, main against this commit):

  | | main | D325 |
  |---|---:|---:|
  | instructions, whole process | 37,418,988 | 34,151,879 (−8.7%) |
  | cold open, 5 interleaved runs | 13.01 / 13.82 / 14.64 / 14.79 / 17.26 ms | 13.23 / 13.38 / 13.55 / 14.75 / 14.79 ms |
  | peak memory, allocations, faults | 15.7 MB, 84, 3,805 | 15.7 MB, 84, 3,804 |

- **Tests.** The image tests in `test_table.cpp` pass unchanged, the damaged image among
  them.

## D326. Evaluation is a function of its inputs, and a test holds it to that

*From a host's requirement: lockstep multiplayer, replays, deterministic simulation for tests,
and results cached by content hash need evaluation to depend on the data, the script, the
arguments and the bound functions alone, on the same build.* Baker already said the digest
was the same everywhere (D250) and that the library had no random source (D284); it did not
say evaluation was a function of its inputs. An audit found that it is, with one formatting
difference across platforms, fixed here. The rest is a test and a cookbook section ("Same
inputs, same results").

- **The audit.** Every way parsing, merging, reads, script, objects and messages, tasks,
  printing and the tools' output could depend on something else:
  - *Pointer-keyed tables.* `HashMap<const Array*, ...>` in `shape.cpp` (656, 1084, 1085,
    1109), `repeats.cpp` (43, 44, 127) and `parse.cpp` (1811), and the open-addressed
    pointer probes in `source_map.cpp` (32), `cache.cpp` (185) and the curve cache's slots
    (`curve.cpp` 245), are only looked up, never iterated. Holds.
  - *Sorts by address.* `parse.cpp` 680 groups a file's rows by tag pointer, then joins them
    in written order; `config.cpp` 818 (scratch as one pass, D317) and `tweak_index.cpp` 90
    group paths by symbol pointer, then place keys by first appearance (`config.cpp` 859)
    and bind in registration order (`tweak_index.cpp` 48); `object.cpp` 49 sorts a type's
    methods by symbol pointer for binary search, and the reference re-sorts them by name
    (`reference.cpp` 291, 459). `config_check.cpp` 40, `config_write.cpp` 280 and
    `config.cpp` 2110 sort pointers to find duplicates or members. Holds: the order is
    internal.
  - *Hashes of addresses.* `repeats.cpp` 28 hashes a symbol by address, so the repetition
    groups iterate in an address-dependent order; classes of equal size cannot nest (an
    enclosing occurrence is larger), so `covered` decides the same, and the report is sorted
    by its data (146). `config_check.cpp` 531 and 540 hash a tree pointer and symbol
    pointers into a check's stamp, compared only in the same process. Holds.
  - *The symbol table.* Nothing iterates it. Its per-process seed (D312, `symbol.cpp` 107)
    moves only probe positions. `Symbol::index()` (intern order) indexes the Context's
    function, global, class and handler tables (`context.cpp` 196, 224, 496; `object.cpp`
    233, 614, 636) and a cache writer's dense map (`cache.cpp` 361), whose names are listed in
    traversal order and then by hash (222); no output carries an index. Hash maps keyed by
    `Symbol` hash its fixed `symbol_hash`. Holds.
  - *Clocks.* `steady_now` (`clock.cpp`) is the default time source of a Config (change log,
    journal and transaction `time_ns`, reload telemetry: `config.cpp` 138–414,
    `config_loop.cpp` 76, `{config.journal}`, `{config.loop}`, the changes JSON) and of a
    Context (call statistics, `context.cpp` 330). Both are metadata, never a value, and
    `set_time_source` replaces them. The symbol table's seed reads the clock (above). Tasks
    take `tick(dt)` from the host and read no clock (`task.cpp` 286). The host kit's console
    budget (`console.cpp` 104) decides how many requests a poll answers, not the answers;
    `Live` stamps reloads with the file clock (`live.cpp` 127). Holds.
  - *Randomness.* None in the library. The host kit's `mint_id` (`commands.cpp` 1060) uses
    `std::random_device` for `format --baker-mint-ids`, an authoring command that writes IDs
    into files (D284). Listed in the cookbook.
  - *Threads.* The thread-locals (`context.cpp` 17, `symbol.cpp` 35–36, `rules.cpp` 15,
    `commands.cpp` 35) hold the current Context, an intern site for collision reports and
    tool state, none a result. Atomics: reference counts, the symbol table's publication, the
    curve cache's slots (a race to bake gives the same bits, D323), and process-wide ids for
    tweak indexes (`tweak_index.cpp` 34), compared only for identity. Holds.
  - *Allocation.* Nothing orders by address beyond the above, and the depth budget counts
    stack bytes relative to the outermost call (`context.cpp` 286), the same on any thread of
    one build. The curve cache keeps at most 64 copies, and which curves get one depends on
    slot collisions, so on addresses, but a copy and the nodes sample to the same bits (D323's
    golden-bits test). Holds.
  - *Floating point.* Script's arithmetic is the IEEE operations (`builtins.cpp`); curves add
    `fmod`, which is exact; there is no transcendental call anywhere in `src/`. Contraction
    is off (`CMakeLists.txt` 59, `/fp:precise`, D250). Text is parsed by fast_float on every
    platform and printed by `std::to_chars`, or the byte-identical fallback; the `%g` and
    `%e` paths map the locale's decimal point (`text.cpp` 148, 223). `float_to_decimal_double`
    takes `floor(log10(x))` and corrects it by one either way (`text.cpp` 400), so a libm
    that rounds `log10` differently gives the same result. The one difference found:
  - **A break across platforms, fixed.** `std::to_chars` writes a NaN's sign, and `0.0 / 0.0`
    makes a NaN with the sign set on x86 and clear on ARM, so `{/ 0.0 0.0}` printed `-nan`
    on one and `nan` on the other, and the Apple fallback printed `nan` everywhere, as
    `text.hpp` said it would. `format_double` now writes every NaN as `nan` (`text.cpp`),
    as the digest already counts every NaN as one value. It is not a break on one build.
- **What is the host's.** Bound natives and what they read, the `dt` ticked, the step hook,
  and the thread's floating-point environment (round to nearest, subnormals kept: a worker
  that sets flush-to-zero gets other results near zero). Across platforms, natives' math
  library calls, and the depth at which the stack budget stops a script (frame sizes differ
  by build).
- **The test,** `tests/determinism/determinism.cpp`, registered as `baker_determinism` (a
  CMake script, `check_determinism.cmake`, runs it twice and compares the files). The corpus:
  two text layers with macros, a define, `#autorun`, commands read as values through
  `Context::Scope`, a curve, `#append` and `#drop`, records repeated three times and a call
  nobody wrote; the merged tree written, both digests, typed reads; about sixty script forms
  (int wrap, float printing at the edges: 0.1 + 0.2, inf, NaN, the smallest subnormal, a
  native `float` result; strings, symbols, arrays, a recursive `{func}`, infix, a script
  class with properties, `{new}`, `{delete}` and a reused handle, a bound type's typed
  messages and a script handler over one, `{config.get}`, `{config.explain}`,
  `{curve.sample}`, errors) and two `eval_request` replies; script and C++ tasks ticked by
  fixed steps, some not exact in binary (1/3, 0.1); then `check()`'s JSON, the repetition
  report and the reference JSON. A run is 37,044 bytes of text and takes 9 ms in release
  (the whole ctest entry, two processes, 0.04–0.26 s; 1.2 s under ASan). On this machine the
  debug and release transcripts are byte for byte the same too, which is not promised.
  - *Two allocators, two threads.* Each process runs the corpus twice, once with the default
    allocator and once with a scrambling one (allocations from the top of 8 MB blocks
    downward, each after a padding of 16 to 384 bytes from a fixed xorshift, never reused),
    one pass on the main thread and the other on a thread started for it, and fails unless
    the two transcripts are equal.
  - *Two processes.* `plain` keeps the library's default allocator and runs the main thread
    first. `scrambled` installs the scrambling allocator as the default too (symbols, curve
    copies, everything without an owner), interns a thousand unrelated names and then every
    word of the corpus backwards before anything runs, and runs the worker first. The CMake
    script compares the two files: every address, every name's intern index and address
    order, the symbol table's seed and the thread order differ between them.
  - Shipping, EASTL, plain reference counts and the sanitizers run it as they run every
    test; the data-only build has no script and builds no test.
- **Not changed.** The repetition finder's address hash and the other internal orders above
  stay: changing them would change nothing a caller sees.

## D327. Many Configs, one owner thread each: what they share, and the host's part

*A requirement: a host runs many Configs and Contexts in one process, each created, changed
and read on its own thread, concurrently, and sometimes several Contexts on one thread (batch
simulation, a server hosting many sessions, a tool checking many projects at once). The
cookbook's "Threads" covered one Config read from several threads.* The pattern already held;
an audit, two small fixes outside the core, a test under ThreadSanitizer and a subsection of
the cookbook answer it. No lock was added anywhere. (D326 is a sibling's determinism note.)

- **The audit: process-wide state, and its verdict** for many owner threads.
  - *The symbol table* (`src/data/symbol.cpp`, D197, D312): safe. The probe is lock-free over
    an atomic table pointer and atomic slots; an insert takes the mutex, probes again, and
    grows by publishing a new table whole and keeping the old one (a reader may still be
    probing it). Entries are immutable once published. The collision handler is an atomic
    pointer, called on the interning thread. The intern site and the new-symbol counter are
    thread-locals, saved and restored around every use. A symbol's index follows interning
    order, so with several threads it differs from run to run; it was never a promise across
    runs (the hash is, `symbol_hash`), and the sibling determinism note is where an output
    that depends on it would be. A load's
    `max_new_symbols` counts names new to the process, which other workers' loads change.
  - *Tweaks* (`src/data/tweak.cpp`, `config.cpp:1101`): safe if the host gives each Config
    its own `TweakRegistry` (`ConfigOptions::tweaks`, which exists) or none. The default is
    `TweakRegistry::global()`: two Configs on two threads with the default both write
    `config_` and bind the same tweaks. ThreadSanitizer reports it at the constructor's
    `reg->config_ = this`. The owner chose to refuse a second Config on a registry (below);
    the default stays the global registry, so a game with one Config is unchanged. The
    registry's spinlock guards registration and indexing, not reads.
  - *Allocators* (`src/data/allocator.cpp`): safe if the host sets `set_default_allocator`
    before any Baker call (it refuses afterwards; its test and the write are not one atomic
    step, so a first use racing it is the host's to avoid) and the allocator it sets is
    thread-safe: symbols, bound types' records, `Shared` boxes and solo trees come from it on
    every thread. No allocator keeps counters; arenas are per load.
  - *Global hooks*: the fatal handler, the fatal stack and the evaluator are atomic pointers
    (`error.cpp:216`, `lookup.cpp:313`); every Context's constructor stores the same two
    functions into the last two, which is benign. Safe; a handler runs on the failing thread.
  - *Counters*: the Config generation and the TweakIndex ids are atomic `fetch_add`s
    (`config.cpp:1093`, `tweak_index.cpp:34`). Safe.
  - *Function-local statics*: the symbol arrays of `markers.hpp`, `shape.cpp`,
    `config_check.cpp`, `script_tasks.cpp`, the tweak keys, the curve names, `symbol.hpp`'s
    literal: initialized once under the language's guard, constant after. Safe. Bound types'
    records (`Object<T>::record()`, `object.hpp:418`) are built once under the same guard and
    only read after: a script class's handlers are kept in the Context, not the record; the
    record's callables are `Shared`, whose count is atomic in every build. Safe. The shape
    validator's `told` (`shape.cpp:1819`) is atomic.
  - *Thread-locals*: the current Context (`context.cpp:17`), the tree a rule checks
    (`rules.cpp:15`), the command output gatherer (`commands.cpp:35`): each set and restored
    in a stack, so nested use on one thread is safe. Every call into a Context (`eval`,
    `run`, and `call`, which messages and script tasks go through) makes it current until it
    returns, so a native of one Context may call another's. Outside a call, a typed lookup of
    a command value evaluates in the thread's first Context (as `script.hpp` documents); the
    host names another with `Context::Scope`. Safe if a Context lives on one thread: one
    made on thread X and destroyed on Y leaves X's fallback dangling, which only a change of
    the fallback could cure, not made. Stack budgets count from each Context's outermost
    call, so nested Contexts on one thread add theirs: the host's to keep under the stack.
  - *Reference counts*: atomic by default. With `BAKER_ATOMIC_REFCOUNT` off they are plain,
    and no process-wide object holds a tree (no static `Ref`, `Node` or array anywhere;
    `#require`'s packs are per session; the curve cache is per load), so the pattern holds if
    no tree crosses threads, which the cookbook states.
  - *Per owner, not shared*: the curve cache (D323, in the load's arena), sessions, macros
    and packs, the Scheduler, a Context's type table (`type_named`), the Watcher, Live and
    the console. Files are shared only through the host: Configs on one `cache_dir`, or
    writing back the same files, overwrite each other (`write_disk_file` truncates in place);
    the cookbook says to give each its own directory or build the caches first.
- **Fixed, both outside the core.**
  - *The console's Winsock count* (`src/host/console.cpp`): consoles counted their users in
    an atomic and started Winsock for the first; a second console on another thread could
    listen between the first's count and its `WSAStartup`. Each console now starts and
    stops Winsock itself, which counts its callers. Windows only.
  - *A second Config on one registry* (`src/data/config.cpp`, the owner's choice): the
    constructor takes the registry under its lock only if no live Config holds it. If one
    does, the new Config binds no tweaks (`tweak_registry()` is null), `tweaks_refused()` is
    true, and setting its warning handler reports `Config::registry_refusal()`, which names
    the fix. The destructor releases the registry under the same lock, so a registry freed
    by one Config binds the next. Before, a second Config on one thread silently took the
    tweaks over from the first, and on two threads raced with it. No test or example in the
    repository made two live Configs on one registry; `test_config.cpp` covers the refusal
    and the release.
  - *`reference --json`* (`src/host/commands.cpp`) wrote the global registry's tweaks, not
    the Config's; it now writes `cfg.tweak_registry()`'s, and none when the Config has no
    registry.
- **The test** (`tests/script/test_many_configs.cpp`, in `baker_script_tests`, so every
  configuration with script runs it, CI's ThreadSanitizer job among them). Eight threads,
  twelve rounds each; each round makes an owner: a registry and three tweaks in it, a Config
  bound to it with the shape validator, a Context, files served from memory by the session's
  reader. It pushes two file layers that both `#require` one pack of macros (the second
  `#require` splices nothing and its macro still expands), a `#shape`, an `#autorun`
  function and a value that is a command; pushes a text layer and replaces its text; makes
  a live edit (`if constexpr (!kShipping)`); pushes a value the shape warns about, to that
  Config's handler alone; runs `#autorun`; calls the function; reads the command value
  through a typed lookup; adds a bound type, gives it a script class handler, sends it a
  message from C++ and from script; and ticks a task. Each round interns 40 names new to
  the process, so the symbol table inserts and grows while the others probe. Results are
  checked against the thread's key on the test's thread after the join. A second case puts
  two owners on each of four threads, interleaved step by step: a native of the first
  Context calls into the second (each current in turn), a typed lookup of the second's
  command value evaluates in the first outside a Scope and in the second inside one, and
  the two Schedulers tick alternately. The workers share nothing but process-wide state, so
  the test holds with plain reference counts.
- **ThreadSanitizer.** CI's `tsan` job (clang-18, `-DBAKER_SANITIZE=thread`) runs every
  test binary. The container's clang-18 lacks its TSan runtime, so it was run locally with
  GCC 13's: clean, five runs of the new cases and one of the whole script suite. A scratch
  program with two threads making Configs with the default registry was reported at once,
  so the test would see the race the rule avoids.
- **Numbers** (release, 4 cores, one machine, three runs; ns per intern per thread):

  | threads | existing names | new names |
  |---:|---:|---:|
  | 1 | 31 / 31 / 34 | 315 / 300 / 227 |
  | 2 | 29 / 17 / 22 | 1,152 / 846 / 1,095 |
  | 4 | 38 / 32 / 24 | 1,994 / 1,850 / 1,994 |

  Finding a name scales: it takes no lock. A new name serializes on the table's lock, and
  four threads inserting nothing but new names get about 2 million a second between them
  against 3–4 million on one: that is a load's first sight of a name, once per process, and
  workers loading the same stack find its names already made.

## D328. A class declares the messages it handles: `(@handles ...)`, and check's first finding

*From a host's requirement (note 0004 of `dev/requirements-0003-0005.md`, §2, step 1 of §5):
event-driven gameplay written as data needs a class to say what it listens to, so that a
handler for a message nobody sends, or a misspelled one, is found before it runs.* Step 1
of 2: the declaration, stored and never read by dispatch, and the finding for a handler a
declaring class does not list. Step 2 (D329) adds the senders.

- **The syntax.** A `{class}` or `{extend}` form may carry `(@handles name...)`, metadata by
  spelling (D248). `read_handlers` (`object.cpp`) now skips every `@` array: before, it read
  `(@handles ...)` as a handler named `@handles`, and `(@note ...)` as one named `@note`.
  `(@handles ...)` adds its names to the class's set; anything but a name in it is a
  syntax error, and the form changes nothing. Other `@` arrays are skipped, so a class can
  carry a `(@note ...)`.
- **Stored on the ScriptClass, cold.** `ScriptClass::handles` (a `Vec<Symbol>` from the
  Context's allocator) and `declares`, after `handlers`, so the fields `handler()` reads keep
  their place. `{class}` sets them, replacing a redefined class's with its handlers (a
  reloaded script); `{extend}` adds to them (the union, each name once). `run_autorun`'s
  saved state keeps and restores them with the handlers (D146), so an uninstalled
  extension's declaration goes with it. `send`, `handle`, `handle_all`, `handler_for` and
  `handled_names` never read them; the names are not set in `handled_names`, so a declared
  message with no handler costs dispatch nothing either.
- **Who declares.** A class declares if any of its forms has `(@handles ...)` (the note: "a
  class with no `(@handles ...)` behaves as today and gets neither finding"). For a bound C++ type, each typed handler (`on<M>`, a method whose
  `message` is set) counts as declared, and so does everything a base declares or binds;
  but typed handlers alone do not make a type declare. That keeps every existing program
  quiet: a script method added to a type with typed handlers is not a typo until the type
  opts in.
- **The finding** (`check.cpp`, a warning, owner's Q5): `collect` records each handler
  written in the trees with its class, in order, and each class's `(@handles ...)` names
  (it skips `@` arrays as `read_handlers` does: before, `(@handles ...)` was collected as a
  handler too). After the walk, `undeclared_handlers` warns at each handler of a declaring
  class that neither the trees' declarations, the Context's `ScriptClass`, the type's typed
  handlers nor its bases' list: "Turret handles 'damge', which its (@handles ...) does not
  list", `ErrorCode::NotFound`, at the handler's line. A class declares if the trees or the
  Context say so, so a pack's `{extend}` is checked against the declaration its base layer
  ran. Handlers the Context already has, not in the trees, are not checked again: check
  checks the trees it is given. Warnings never fail `ok()`; `CheckOptions` is unchanged and
  a host that wants them to refuse does so as for any warning.
- **Shipping.** The names are kept in shipping (they are dispatch names anyway), and the
  finding runs in every build, as check's demand and one-way warnings do: check is a
  development and build-step tool that a shipping game links only if it calls it, and the
  kit's `check` command answers the same in every build. Only check's fold pass, which
  re-merges every layer, is development-only (D291), and this one is not of that kind.
  Measured (GCC 13, shipping, Release, `libbaker_script.a`'s text): 368,577 → 372,418 bytes,
  +3.8 KB: `check.cpp` +2,021 (the finding and its two maps), `object.cpp` +1,942 (reading
  and merging the declaration, and saving it for `run_autorun`). A game that never calls
  check links none of the first half with `--gc-sections`.
- **Costs.** Dispatch: none, by construction and by count. `tools/count_instructions.py`
  against main (200682a), release, this machine:

  | case | main | step 1 | change |
  |---|---:|---:|---:|
  | call | 312.0 | 312.0 | 0 |
  | var | 452.0 | 452.0 | 0 |
  | overload | 658.0 | 658.0 | 0 |
  | declared | 532.0 | 532.0 | 0 |
  | message | 135.0 | 135.0 | 0 |
  | message_loose | 114.0 | 114.0 | 0 |
  | handle_all | 4,772.0 | 4,772.0 | 0 |
  | parse | 1,915,903.1 | 1,915,912.1 | +0.00% |
  | set | 687.5 | 688.0 | +0.07% |
  | merge | 1,227,656.4 | 1,227,745.7 | +0.01% |
  | check (`check_layer`) | 3,934,556.5 | 3,935,835.0 | +0.03% |
  | lookup_text | 377.0 | 385.0 | +2.1% |
  | frame | 194.0 | 199.0 | +2.6% |

  `lookup_text` and `frame` run their loops in the driver's `main()`, not in a function of
  their own, and nothing on their paths changed: the driver's code generation, as D231
  recorded for `lookup_text`. The driver gains a case, `script_check`: `baker::check` over 50
  script classes, each declaring and handling two messages, an object of each and three
  sends to it. Counted in a second run with the new driver on both sides (adding the case
  moved the driver's code: `call` read 361 on both sides of that run, `message` 136,
  `message_loose` 115, `handle_all` 4,772, each equal across the two sides):

  | case | main | step 1 | change |
  |---|---:|---:|---:|
  | script_check | 1,785,846.4 | 1,852,867.8 | +3.75% |

  67,000 instructions a check of 150 handler sites: the list of sites, the second map of
  names, and the pass, about 450 instructions a handler.
- **Tests** (`tests/script/test_messages.cpp`): `(@handles ...)` and `(@note ...)` are not
  handlers (`{t @handles}` has no method), dispatch on a declaring class is unchanged, and
  a bad name is a syntax error that changes nothing; the finding at its line, its code,
  `ok()` still true, in the text and JSON reports; a class with no declaration gets none;
  `{extend}` declaring in the trees and in the Context, a redefinition dropping the
  declaration; a bound type's typed handlers count as declared and a plain method does
  not; a type with typed handlers and no `(@handles ...)` gets none; a derived type takes its
  base's declarations and typed handlers; `run_autorun` restores the declarations. The
  determinism corpus (D326) gains a declaring class in `#autorun` with a misspelled
  handler, so check's JSON there carries the finding, and a declaring class among its
  forms.
- **Docs.** `docs/language.md` ("Declaring the messages a class handles: `@handles`"), and
  the `class` and `extend` docs (so `docs/script-reference.md`).

## D329. Who sends: the message registry, `sends`, script senders, and the kit's `messages`

*Step 2 of note 0004 (`dev/requirements-0003-0005.md` §2, owner's answers Q5–Q7): the
other half of D328. Baker sees what script sends, but a C++ `handle<M>()` leaves no record,
so C++ declares its senders; `check` finds the script senders and reports a declared
message that nothing sends; the reference and check's JSON carry both directions; and a
kit command answers "what listens to `damage`, and who sends it" for one message.*

- **The registry** (owner's Q6). `Context::add_message<M>(doc)` (object.hpp, out of line
  in `add_message_record`) records M's name, its C++ type name (`type_name_of`, no RTTI),
  its fields as a method's parameters (`ParamTable` of M's field types: static, nothing
  allocated for them) and a doc, dropped in shipping as other docs are (D268); registering
  M again replaces the doc. `Context::sends("name")` records a name the host sends untyped
  (its loop's `call(obj, "tick")`). Both live in `Context::Impl` (`messages`,
  `host_sends`, from the Context's allocator). `on<M>` fills the registry without a call:
  `Impl::message_list()` reads every known type's typed handlers (methods whose `message`
  is set, their overload's params being M's fields) beside the explicit entries, so a type
  bound before or after the call is counted, and nothing is copied per Context. Entries
  are keyed by name and C++ type; an untyped name that a message type also carries is that
  type's entry. Sorted by name, then type.
- **`Binder<T>::sends<M>()` and `sends("name")`** (optional) record on the type's record
  (`TypeRecord::sends`, a cold `Vec<SentMessage>`: name, type, fields), inherited by derived
  types as methods are, and join the registry of every Context that knows the type.
- **Dispatch never reads any of it.** `send`, `handle`, `handle_all`, `handler_for` and
  `handled_names` are unchanged; the registry is read by check, the reference and the kit.
  `TypeRecord` gains one `Vec` after `properties`, past every field dispatch reads.
- **Script senders, statically** (`check.cpp`). Every command whose head is an object and
  whose second element is a symbol sends that name: a named object, a declared object, one
  the trees `{new}`, and, where `call` used to skip "an object computed at run time", a
  `$var`, `$this`, a command or an Object node (evaluation fails such a head unless it gives
  an object, so its second element is a message name). The walk carries `by`: the class of
  the `{class}`/`{extend}` whose handler holds the command, or the `{func}`/`{override}`
  whose body does, else empty. Sites accumulate across calls into one report, as demand
  does: `CheckReport::sends` (a `Send` per name, in first-appearance order, each `SendSite`
  a file, line and `by`). `get`, `set`, `type` and `name` are sends like any other: they
  are what the data says.
- **The second finding** (a warning, owner's Q5): for each name a class in the trees lists
  in a `(@handles ...)`, once per class and name at its first form, when no command in this
  call's trees or the report's earlier sends sends it and the registry has no entry of that
  name: "Turret declares it handles 'overheat', which nothing sends: no script sends it, no
  C++ message type is named so, and no type declares it sends it", `ErrorCode::NotFound`.
  Typed handlers count as declared (D328) and are registered, so they are never reported.
  Like the first, it is for classes that declare.
- **Reference JSON 1.7** (`docs/reference-json.md`). Each type gains `handles` (its
  `(@handles ...)` names and typed handlers, sorted; `null` when it has no `(@handles ...)`;
  typed handlers alone do not make a class declare) and `sends` (`Binder::sends`); each
  script class `handles`; a top-level `messages`, the registry: `name`, `type` (`""`
  untyped), `fields` (as an overload's `params`, through a `json_params` factored out of
  `json_overloads`), `doc`, and `handled_by`, each type with a native method of that name
  and each class with a script handler of it, `{type, from: "native" | "script", declared}`,
  sorted by type then from. `declared` is true for a typed handler and for a name the
  class's or a base's `(@handles ...)` lists (`Impl::lists`, shared by check and the
  reference). The Markdown reference gains a `handles:` and a `sends:` line per class and a
  Messages section, only when there is something to list, so `docs/script-reference.md` is
  unchanged.
- **Check JSON 1.6** (`docs/check-json.md`): `sends` after `demand`, by name, each site
  `{file, line, by}` sorted by file, line, by. The text report does not list sends: every
  message the data sends would drown the problems it is for.
- **Checking without the game.** A tool declares each `messages` entry with `ctx.sends(name)`
  and each method's `message` through `MethodDescription::message` (new, defaulted empty,
  its text interned so the declared type outlives the caller's strings): the test declares
  a game's types, objects and messages from its parsed reference and gets the game's
  findings, both kinds. A `tools::declare_message` with fields was not added: the findings
  need only the name.
- **The kit's `messages NAME [--baker-json]`** (owner's Q7). It loads the stack as `check`
  does, runs `check` over the data, the project's scenarios and objectives and
  `extra_trees` for the script sites, and writes what handles the message (`handled_by`, as
  the reference's) and what sends it: each registered C++ message type (`registry`), each
  type's `Binder::sends` (`type`), the host's `sends` (`host`), then each script site
  (`script`, with `by`). Text, or one `baker.message/1` object (`docs/tools.md`). Exit 0
  whatever it finds, 2 without exactly one NAME. The writers are `tools::message_report`
  and `tools::write_message_json`, so an editor can ask the same without the kit.
  Documented in `commands.hpp`'s block, the help text and `docs/tools.md`.
- **Shipping.** The registry, `Context::sends` and `Binder::sends` compile and keep their
  names in shipping (they are dispatch names anyway); `add_message`'s doc is dropped, as
  `doc()` is (D268), which the tests check. The finding and `CheckReport::sends` exist in
  every build, as D328's finding does: check is a tool a shipping game links only if it
  calls it. The reference additions and `messages` run in shipping as `reference` and
  `check` do; `messages` writes nothing. Measured (GCC 13, shipping, Release, `.text`,
  against D328's commit): `libbaker_script.a` 372,418 → 385,005 (+12.6 KB: send sites and
  their map, the finding, `message_list`, `lists`, `add_message_record`),
  `libbaker_tools.a` 401,362 → 441,535 (+40.2 KB: the reference's handles, sends and
  messages, check's `sends`, the two message writers), `libbaker_host.a` 254,106 → 257,648
  (+3.5 KB, the command). A game that calls none of check, the reference or the kit links
  none of it with `--gc-sections`.
- **Costs.** `tools/count_instructions.py` against D328's commit (`req-0004-handles`),
  release, this machine, instructions per operation:

  | case | D328 | D329 | change |
  |---|---:|---:|---:|
  | message | 136 | 136 | 0 |
  | message_loose | 115 | 115 | 0 |
  | handle_all | 4,772 | 4,772 | 0 |
  | var | 511 | 511 | 0 |
  | overload | 678 | 678 | 0 |
  | declared | 531 | 531 | 0 |
  | lookup | 209 | 209 | 0 |
  | lookup_text | 377 | 377 | 0 |
  | set | 689 | 689 | 0 |
  | frame | 200 | 200 | 0 |
  | call | 361 | 331 | −8.3% |
  | parse | 1,915,829.7 | 1,915,902.1 | +0.004% |
  | merge | 1,227,693.2 | 1,227,761.9 | +0.006% |
  | merge_pinned | 1,367,361.8 | 1,367,494.8 | +0.010% |
  | merge_append | 1,664,874.6 | 1,665,391.9 | +0.031% |
  | check | 3,934,891.5 | 3,936,106.6 | +0.031% |
  | check_pinned | 4,537,059.2 | 4,537,273.3 | +0.005% |
  | script_check | 1,854,229.9 | 1,910,418.9 | +3.03% |

  The message and handle cases are unchanged. `call` moved, so it was counted by function
  (cachegrind, 20,000 calls): `Context::Impl::call` is 2,460,000 on both sides; the
  difference is all in the native's thunk (`describe_native<...>::_FUN`), which the driver
  instantiates in its own translation unit from the headers, and which in the new build
  inlines part of `Args::read_into<long>` differently (thunk 1,200,000 → 1,540,000,
  `read_into` 1,880,000 → 940,000). The headers' new templates changed GCC's inlining in
  the driver's TU; the library's call path is the same code. `script_check` (D328's case,
  50 declaring classes) grows about 56,000 instructions a check: the send sites, the map of
  names, and the registry read once for the finding.
- **Tests.** `tests/script/test_messages.cpp`: the second finding at its `(@handles ...)`,
  once per class and name, none for an undeclared class; each sender alone silences it (a
  send to a named object, to one the trees `{new}`, to a variable, to `$this`, to a
  computed object; `add_message`, a typed handler of a known type, a type's `sends`,
  `ctx.sends`), and a function call does not; check's `sends` with `by`, accumulated over
  two calls, and its JSON parsed back; the registry through the reference JSON parsed back
  (entries and order, fields, the doc replaced and dropped in shipping, `handled_by` with
  `declared` both ways, `handles` null and listed, inherited `sends`) and the Markdown
  sections; the round trip from the reference. `tests/support/json.hpp` is a small JSON
  reader for tests. `tests/host/test_commands.py`: `messages` as text and JSON (handlers,
  senders of every kind, a name nothing handles, a missing NAME) in development and
  shipping. `check_expected.json` gains a send to a variable's object; the determinism
  corpus registers a message, a type's sends and a host send. The schema bumps reach
  `examples/CMakeLists.txt` and the stacks' command test.
- **Docs.** `docs/language.md` (the second finding), `docs/cookbook.md` ("Events in data: who
  handles and who sends"), `docs/tools.md` (`messages`), `docs/reference-json.md` (1.7),
  `docs/check-json.md` (1.6).

## D330. `(@whole)` in shapes, and the merge rules a session reads from them

*Step 7 of `dev/requirements-0003-0005.md` (note 0005, §3; the owner's Q8 and Q9): a field
whose nested lists are one value. This step declares and records it; the merge reads it in
step 8 (D331).* An expression written as data, `(when (all a (not b)))`, is a tagged list,
so a layer that restates it as `(when (any c d))` merges by tag and leaves `(when (all a
(not b)) (any c d))`. Small expression languages compiled from data need the field replaced.

- **The declaration (Q8).** `(@whole)` is field metadata on any type: `(when any
  (@whole))`, `(reward (list reward_item) (@whole))`, `(n int (@whole))`.
  `shape::Field::whole` stores it; it takes no values (`(@whole yes)` is an error). A
  redeclaration that omits it keeps it, as other metadata is kept, so there is nothing to
  drop.
- **Refused.**
  - *Views:* a whole field in a `(@view)` shape must be `(@view no)`, as an `any` field
    must be (D277): `view_shapes` reports "is (@whole), one value of any shape, which no
    member holds yet". A `Node` member can come when a host asks.
  - *The pack rule (D145):* a softer pack's redeclaration that adds `(@whole)` to a harder
    pack's field loosens it (`loosens`): a warning, and the harder declaration stands. A
    harder pack may add it to a softer pack's field; a field a softer pack declares first is
    its own.
- **The rules in the session.** `LoadSession` keeps `Rc<WholeRules> whole`
  (`src/data/whole.hpp`): one `WholeRule` per whole field, with its shape's name, `(@at ...)`
  path (split at dots, as the shape library splits it) and `(@keyed)`, read straight from the
  forms. `baker::data` still does not depend on `baker::shape`.
  - *When they are built.* `SessionAccess::add_shape`, which the parser and a cache's replay
    both call, asks `touches_rules(form, rules)`: one pass over the form's fields for a
    `(@whole)` metadata child (`Array::meta`, nothing for a field without metadata), plus a
    scan of the rules' shape names when there are rules. Only a form that marks a field
    whole, names a shape the rules hold (a new `(@at ...)` moves its rules), or replaces a
    form while rules exist rebuilds them, from all the session's forms
    (`build_whole_rules`), combined as `shape::Set::add` combines declarations: a shape's
    last `(@at ...)` holds, `(@keyed)` once is keyed, a whole field stays whole, a form
    holding a verb is skipped, and the pack rule above. A session with no `(@whole)` holds
    null.
  - *Per declaring layer (Q9).* A Config's layer reads into a copy of the session after the
    layer below (`LayerState::after`), so the session after layer *k* holds the rules of
    layers 0 to *k*: the rules in force above *k*. Copies share the `Rc`; a form that
    changes the rules replaces it, never changes it. Step 8 hands layer *k*'s merge the
    rules of the session below it.
  - *The cache* needs no format change: it keeps the forms (`(shapes (file line root
    FORM))`, D261), `(@whole)` is not a note so `--drop-metadata` keeps it (D268), and the
    replay calls `add_shape`, which rebuilds the rules. A stack image's layer sections record
    no forms; step 8 gives them the rules.
- **Where step 7 ends.** The merge, the per-layer rules a merge site reads, the stack image,
  and the one merge helper are step 8: they change the merge and are measured together. The
  tools (leaves, folds, `promote`, write-back and `config.set`, the shape walk, `format`),
  the shapes JSON and the documentation are steps 9 and 10.
- **Tests** (`tests/shape/test_whole.cpp`, white-box: the shape tests now see `src/`): the
  metadata on `any`, a list of shapes and `int`; `(@whole yes)`; a view refuses a whole
  field unless `(@view no)`; the pack rule both ways; the rules follow a shape's later
  `(@at ...)` and `(@keyed)`, and dotted paths; a session without `(@whole)` holds null, and
  copies and unrelated forms share the rules; a cache replay, with and without
  `drop_metadata`, gives the same rules. And the session's rules equal `shape::Set`'s flags
  for every `.dta` file under `tests/`, `stacks/` and `examples/` that declares a `#shape`
  and reads alone (17 files, none with `(@whole)` yet) and for fixtures that mark fields
  whole.
- **Numbers** (`tools/count_instructions.py` against main, 200682a; instructions per
  operation): parse 1,915,327 to 1,915,889 (+0.03%, the field pass and the session's copy
  of one more `Rc`), merge 1,227,976 to 1,227,758 (−0.02%, the merge is unchanged: layout),
  lookup 209 and set 688 unchanged. No benchmark: nothing on a merge, a read or a lookup
  changed.
- **A limit.** A rule finds a field by its shape's tag, `(@at ...)` path or `(@keyed)`
  place, as the note says. A shape reached only as another field's type (`(boss boss_def)`,
  checked as `boss_def` though tagged `boss`) is checked by the shape walk but governs no
  merge. The merge rules come from the forms alone, and following field types would need
  the shape library's resolution; left until a host asks.

## D331. The merge replaces a whole field, under the rules declared below each layer

*Step 8 of `dev/requirements-0003-0005.md` (note 0005, §3.3; the owner's Q9), over D330's
rules.* A field a `#shape` marks `(@whole)` is now replaced by the layer that restates it:
`(cond (any c d))` over `(cond (all a (not b)))` reads `(cond (any c d))`.

- **Which rules govern a merge.** Layer *i* merges under `Impl::rules_below(i)`: the rules of
  the session after the layer below it (`LayerState::after`, D330), or of the base session
  for the bottom layer; scratch, and the overlay its entries build, under those of the
  session after the top layer. So a rule declared by layer *k* governs every layer above *k*
  and scratch, never *k* or below: a layer that declares and writes a field in one file adds
  it whole, as a new key. The rules are those of the layers *read* below, enabled or not, as
  the note has them built at read; a disabled layer's `#shape` still governs above it, as its
  macros still reach the layers above. The shape check reads enabled layers only; the two
  differ only for a stack that disables the layer declaring a rule. (Revised by D336: the owner
  chose enabled layers only, as the shape check.)
- **One helper.** `detail::merge_layer(stack, layer, rules, scratch)` (`whole.hpp`) sets
  `MergeScratch::whole` for one merge, and `Impl::merged_below(i, skip)` merges the enabled
  layers below *i*, each under its rules. Every merge of layers goes through them:
  `merged()` and scratch; the overlay nest of scratch's entries (`scratch_root`); the push's
  verb check (`config.cpp`, was 1299); `write` with a pin and `promote` (`config_write.cpp`,
  was 738, 770–772); the layer check, both `check_candidate`'s stack below a placed candidate
  and the candidate's own merge (`run_check`, via `Basis::whole`), `check_left_out`, and a
  `LayerChecker`, which keeps the rules above its stack in an `Rc` (`config_check.cpp`, was
  441, 492, 504); `layer_effect`'s stack without the layer (`tools/layers.cpp`); and
  `check()`'s fold walk (`script/check.cpp`), which read the public `merge()` and now walks
  the Config's layers, with its own scratch. `baker::merge(base, over, policy)` and `#merge`
  stay shape-free.
- **In the merge.** `merge_into` tests `scratch.whole` once and runs
  `WholeMerge::run<false>`, the merge as it was, or `run<true>`; the recursion stays in the
  instantiation it started in, so a stack with no `(@whole)` pays one test per merge, not
  per key (the note allowed one per matched key). Under rules, at each matched tagged child:
  a bit test of its tag's symbol index in `WholeRules::names` (the field names some rule
  mentions); only for a mentioned name, and a child without its own `#append` or `#drop`,
  `is_whole` gathers the ancestors' tags, which each recursion level keeps in its `Level`
  slot (`Level::tag`), and matches the rules' `(@at ...)`, `(@keyed)` or tag against them, as
  the shape walk's `governs` does. Then `replace_whole`: the layer's values and tagged
  children (cleaned of verbs, which resolve against nothing as in a new key), then the
  stack's metadata, into which the layer's metadata merges key by key; the field keeps the
  stack's key and is located where the layer wrote it.
- **The verbs.** `(field #remove)` removes it, as before. A whole field carrying its own
  `#append` or `#drop` takes the ordinary path, `apply_verb` on its top-level children, so
  appending a record to a whole list of records works.
- **The stack image.** A layer section's record carries, in a stack whose read session has
  rules, the `#shape` forms its layer declared (other images are unchanged: no format
  change, no version). `push_image_layers` replays each section into a copy of the base, not
  the base, keeps the forms on the layer (`LayerState::shapes`), and gives the layer a
  session with them over the one below (`Impl::overlay_session`), rebuilt the same way
  wherever an overlay's session is (`reread`, `set_defines`). A cached layer replays its
  forms at read (D330). The test: text, caches and the image give the same tree, and a layer
  pushed above the image's obeys the image layer's rule.
- **Tests** (`tests/data/test_whole_merge.cpp`): the expression replaced, and merged without
  the rule; an undeclared field and a same-named field under another tag merge as before;
  a rule in layer 2 leaves layer 2's own merge alone and governs layer 3; scratch (`set` of
  a tagged value); metadata below kept and the layer's merged in; `#remove`, `#append`,
  `#drop`, and a verb deeper inside; a typed list of records marked whole restated in a new
  order, and a record appended; a keyed shape at an `(@at ...)` path governs there and not
  under another parent; the cache and image test above; `check_layer_text` and a
  `LayerChecker`'s candidate merged under the rules; `promote`. The determinism corpus gains
  a whole field its upper layer replaces, and `baker_alloc_tests`' Config scenario one too
  (no `operator new`).
- **Numbers.** `tools/count_instructions.py` against step 7 (b568a4e), instructions per
  operation; three new driver cases merge a Config's stack (a 2,000-item table layer and a
  400-row layer toggled each op): `merge_stack` with no rule, `merge_ruled` with a rule on a
  field no row writes, `merge_whole` with 400 whole lists restated:

  | case | step 7 | step 8 | change |
  |---|---:|---:|---:|
  | parse | 1,915,233 | 1,915,935 | +0.04% |
  | merge | 1,227,821 | 1,226,613 | −0.10% |
  | merge_pinned | 1,367,087 | 1,367,902 | +0.06% |
  | merge_append | 1,665,067 | 1,672,873 | +0.47% |
  | merge_stack | 561,526 | 560,796 | −0.13% |
  | merge_ruled | 598,178 | 614,037 | +2.65% |
  | merge_whole | 641,389 | 658,038 | +2.60% |
  | check | 3,934,036 | 3,924,618 | −0.24% |
  | lookup | 209 | 209 | 0 |
  | set | 689 | 689 | 0 |

  - *No rules.* The counts move by up to ±0.1% between runs of the same two binaries (the
    symbol table's per-process seed, D312). `merge_append`'s +0.47% (7,800 a merge) is
    inlining, not work: `run<false>` is the old body unchanged, and cachegrind puts the
    difference in what GCC inlines into it (`apply_verb`'s range insert out of line, the
    reference release in), which a first version that tested a null pointer at every
    matched key had at +0.9% to +1.3% on every merge case; forcing `same_nodes` inline and
    `apply_verb` out of line, as GCC had them, brought the others back to noise. Timings:
    `tools/bench_compare.py --bench layers layers_shape --runs 11 --pin 2` against step 7:
    `layers` −4.0% to +1.1%, two rows outside the other's range (`check_layer_text` +1.1%,
    a narrow range, read as layout; `push_layer` tree with policy, report held, −4.0%);
    `layers_shape` −5.0% to +0.5%, every row the same or faster, five outside the range.
    An earlier run of `layers` (15 runs) had every row within noise, −3.7% to +1.0%.
  - *With a rule.* +2.65% a merge of the stack, about 20 instructions a matched key: the bit
    test, the level's tag, and the `run<true>` instantiation. A first version kept the chain
    of tags in a vector pushed and popped at every recursion, out of line: +6.4%; the slot in
    `Level` and the bit test before any call took it down.
  - *Replacing.* `merge_whole` +2.6% over step 7, where the same rows merged as values: the
    match of the field's place, which `tags` makes every time, and the rebuild. A whole field
    replaced is not cheaper than a merge of its values; it is cheaper than the recursion into
    a deep expression it skips, which the stacks do not hold yet.
- **Left for step 9.** `collect_leaves` (and so `layer_effect`, `diff`, `promote`'s rows,
  `explain`, the layer check's effect) still walks into a whole field; the fold warning still
  fires inside one; `config.set` of a path inside one is not refused; the shape walk still
  descends into one; `format` and `--baker-mint-ids` are untested with one; the shapes JSON
  does not report `whole`.

## D332. A budget for one evaluation, and the error names the budget

*Step 3 of `dev/requirements-0003-0005.md` (note 0003, §1; owner's answers Q1, Q2): a host
running script it did not write (a mod, user content, a console request from an authoring
tool) needs to bound one evaluation, not only the Context, and to be told what ran out.*
Steps 4–6 (D333–D335) add declared costs, the static bound and atomic evaluation.

- **The rule** (owner's Q1): a step is a call, as D257 counts it; reads of variables,
  properties and literals stay free. `docs/language.md` states it ("Steps").
- **The error names the budget.** "the step budget of 10000 ran out", in place of "the
  step budget ran out (Context::set_step_budget)". The number is what ran out: the
  Context's budget as `set_step_budget` set it plus every grant the hook made since
  (`Impl::step_budget`, a cold field), or an evaluation's own budget. Same code (`Limit`),
  location and stack.
- **`EvalLimits{steps}`** on `Context::eval(node, limits)`, `Context::run(nodes, limits)`
  and `eval_request(ctx, line, sink, limits)` (`include/baker/script.hpp`). The existing
  `eval(node)` and `run(nodes)` are untouched, the zero-overhead form; `eval_request`'s
  `limits` defaults to unlimited. `atomic` comes with step 6, where it is used, rather than
  as a field that does nothing.
- **Nesting.** An evaluation runs on the smaller of its budget and what the level outside
  it has (the Context, or an enclosing evaluation), and what it spends comes off every
  level. Only one count is decremented, `Impl::steps`, the innermost; each level
  (`Impl::StepScope`, on the C++ stack, a list innermost first, made by `StepLimit`) keeps
  `extra`, what the level outside has beyond it, and `slack`, what its own budget has beyond
  its count. A decrement moves every level alike, so neither changes and a call pays
  nothing for them: the hot path is D257's decrement, unchanged. On the way out the level
  outside is `steps + extra`; what was spent is `limit - (steps + slack)`. A change to the
  Context's own count (`set_step_budget`, a hook's grant) reads each level's budget left
  from the innermost out and sets each count from the outermost in
  (`Impl::set_context_steps`, cold).
- **Hard per call; the hook for the Context.** When the count runs out, `more_steps` looks
  for the innermost level whose budget left is 0: if it is an evaluation's, the call fails
  with that budget named, the hook is not asked, and the Context keeps its `extra` (not left
  at 0, not `steps_out`), so the next call runs. Otherwise the Context's count is what ran
  out, and the hook is asked as before (D266): its grant raises the Context's count, and
  each evaluation inside still runs on no more than its own budget left. If, after the
  grants, an evaluation's budget is what binds at 0, it is the one named.
- **`steps_left()`** inside an evaluation with limits is what that evaluation may still
  spend; `set_step_budget` inside one sets the Context's count beneath it.
- **The reply, `baker.reply/1.3`.** `eval_request` always runs the request under a
  `StepLimit` (unlimited by default) and adds `"steps"`, what the request spent, after `value`
  or `error`; `null` with `BAKER_STEP_BUDGET` off, where nothing is counted. A request that
  runs out gets the usual error reply, `Limit`, naming the budget. The schema bump reaches
  `docs/reply-json.md`, the kit's `eval --baker-json` help and `stacks/agent.md`, the
  stacks' command test, the remote console example's expected output, and the cookbook.
- **Shipping.** None of it is under `kShipping`: the budget, the error text and the reply
  work in shipping builds. With `BAKER_STEP_BUDGET` off, `StepLimit` compiles to nothing,
  `EvalLimits::steps` is not enforced, and the reply's `steps` is `null`.
- **Determinism.** The count is D257's; the corpus (D326) gains two budgeted requests, one
  spending 2,091 steps and one running out at 500, so the replies' `steps` and the error
  text are in the transcript compared across layouts.
- **Costs.** The call path is unchanged; `tools/count_instructions.py` against main
  (9feabf5), release, this machine:

  | case | main | D332 | change |
  |---|---:|---:|---:|
  | call | 331.0 | 331.0 | 0 |
  | var | 511.0 | 511.0 | 0 |
  | overload | 678.0 | 678.0 | 0 |
  | declared | 531.0 | 531.0 | 0 |
  | message | 136.0 | 136.0 | 0 |
  | message_loose | 115.0 | 115.0 | 0 |
  | handle_all | 4,772.0 | 4,772.0 | 0 |
  | frame | 200.0 | 200.0 | 0 |

  `eval(node, limits)` adds a `StepLimit` around `eval(node)`: a load, a compare, four
  stores, and on the way out an add and two stores, no allocation.
- **Tests.** `tests/script/test_eval.cpp`: the error names the Context's budget; an
  evaluation's budget nests (spent comes off both, exactly enough succeeds); its stop names
  it, keeps the stack, does not ask the hook and leaves the Context's count usable; the
  Context's budget running out first is named and left at 0; the hook's grants inside a
  budgeted evaluation, and the evaluation's budget named when it binds after them; the
  Context's budget with grants named; a native evaluating with a budget of its own inside a
  budgeted evaluation, both ways round. `tests/script/test_request.cpp`: `steps` for one
  call, nested calls, a whole line, a line that does not parse (0), and a request with a
  budget that runs out and one that does not. The console tests and every reply
  expectation carry `steps` (`null` in the plain configuration).
- **Docs.** `docs/language.md` ("Steps"), `docs/cookbook.md` ("Budgets for script you did
  not write": the error, a budget for one evaluation), `docs/reply-json.md` (1.3).

## D333. Declared native costs, `Args::spend`, and the check after the lookup

*Step 4 of `dev/requirements-0003-0005.md` (note 0003, §1.3; owner's answers Q1, Q3): a
native counted one step whatever it did, so a native that walks 10,000 entries, or does the
work of a path search, spent what `{+ 1 2}` spends. Now it declares what it costs, or
charges for its data as it goes, and the static bound (D334) reads the same declarations.*

- **`FuncRef::cost(n)`**: a call spends `n` steps in place of one, charged before the
  native runs; its arguments spend their own. `cost_unbounded()` and `evaluates_once()` are
  for the static bound only and change nothing at run time: the first marks a native whose
  cost no bound can know (it calls back into script, evaluates a raw argument more than
  once, or spends what its data says), the second a native taking raw arguments
  (`Raw<...>`, a rest read through `Args`) that evaluates each at most once (owner's Q3: such
  a native is unbounded unless it declares this or a cost). All three are out of line and
  kept in shipping.
- **`Args::spend(n)`** charges the evaluation `n` more steps and returns `Expected<void>`:
  when they are not there, the same Limit error a call gets ("the step budget of N ran
  out"), located at the native's call with the script stack, for the native to return. It
  goes through the same slow path as a call (`Impl::spend`, `more_steps(n)`), so the hook,
  evaluation budgets (D332) and `steps_out` behave alike.
- **The check after the lookup.** `call_body` no longer decrements before the head is
  resolved. After it: `cost = f ? f->cost : 1` (a message reads no cost field, it charges
  one), then `if (steps < cost) [[unlikely]] more_steps(cost)`, then `steps -= cost`. A
  command whose head names nothing now fails without charging, as it does nothing.
- **Where the cost lives.** `Function::cost`, a `uint32_t` in the 4 bytes of padding after
  `overload_count` (the record is name, thunk, callable, min, max, count, then the 24-byte
  counters; `cost` fills offset 36), so a call reads it from the cache line it already
  reads. `cost_kind` (default, declared, unbounded) and `evaluates_once` are cold, after
  `line`. A `{func}` or `{override}` resets all three (a script function's calls count for
  themselves), and `run_autorun`'s journal (D146) saves and restores them with the rest of
  the function, so retracting an override brings the native's cost back.
- **`more_steps(cost)`** generalises D332's: it looks for the innermost level whose budget
  left (count plus slack) is short of `cost`; an evaluation's is a hard stop that takes what
  was left of that budget; otherwise the hook is asked once, seeing `steps_left()` (what is
  left, no longer always 0), and if the grant still leaves too few the Context's count goes
  to 0 and `steps_out` is set, as before. With every cost 1 this is D266's behaviour exactly.
- **Baker's own natives declare** (owner's Q3, "honestly"). `evaluates_once()`: `if`, `set`,
  `do`, `func`, `override`, `+`, `-`, `*`, `+=`, `-=`, `*=`, `/=`, `<`, `<=`, `>`, `>=`,
  `and`, `or` (raw parameters, or a rest read through `Args`, each argument at most once;
  `func`, `override`, `class` and `extend` evaluate none), `class`, `extend`, `new` (each
  parameter value once), `wait`, `wait_for`, `wait_tick` (nothing, outside a task), and the
  rule function `data`. `cost_unbounded()`: `data.sum`, which now spends a step per record
  it sums; and the console's `config.effect`, `config.diff` and `config.journal` (their work
  is the stack's size) and every `config.*` command that changes the stack (`set`,
  `clear_scratch`, `toggle`, `reload`, `restore`, `undo`, `redo`, `write_back`, `promote`),
  since a change runs the reload callbacks, the host's code. The reading commands cost one.
- **Not done: `MethodRef::cost`.** The note's design lists it, but also says a message reads
  no cost field and charges one; charging a declared cost on a message would put a load on
  `send`'s path for every message. A native method charges for its data with
  `Args::spend`. Left until a host asks.
- **Shipping and determinism.** All of it works in shipping; costs are integers fixed at
  registration, so counts stay the same on every platform. With `BAKER_STEP_BUDGET` off the
  check compiles out, `spend` succeeds without counting, and D256's count is unchanged.
- **Costs.** `tools/count_instructions.py` against D332 (d2cce51), release, this machine:

  | case | D332 | D333 | change |
  |---|---:|---:|---:|
  | call | 331.0 | 332.0 | +0.30% |
  | var | 511.0 | 512.0 | +0.20% |
  | overload | 678.0 | 678.0 | 0 |
  | declared | 531.0 | 532.0 | +0.19% |
  | message | 136.0 | 136.0 | 0 |
  | message_loose | 115.0 | 115.0 | 0 |
  | handle_all | 4,772.0 | 4,772.0 | 0 |
  | frame | 200.0 | 200.0 | 0 |

  One instruction a function call: the load of `f->cost`, where the decrement needed none
  (the compare and subtract replace the decrement and its test one for one). `var` and
  `declared` each make one function call per operation; `overload` moved within noise of
  zero; messages, which charge the constant, are unchanged.
- **Tests** (`tests/script/test_eval.cpp`): a cost-40 native spends 40 plus its arguments;
  `spend` charges and, past the budget, fails with the budget named and located; a call
  costing more than is left fails and leaves 0, unless the hook grants enough, and the hook
  sees what is left; inside an evaluation's own budget a cost is charged against it and the
  stop is hard; an `{override}` costs one, and `run_autorun`'s retraction restores the
  native's cost. The plain configuration (`BAKER_STEP_BUDGET` off) checks nothing is charged.
- **Docs.** `docs/language.md` ("Steps": natives' costs and `spend`), `docs/cookbook.md`
  ("Budgets for script you did not write": natives that do more than a call), and the
  budget's block in `script.hpp`.

## D334. `cost_bound`: the most steps a call can spend, before it runs

*Step 5 of `dev/requirements-0003-0005.md` (note 0003, §1.3; owner's answers Q1, Q3, Q4): a
host that loads script it did not write (a mod, user content, an authoring tool's preview)
could bound it only by running it under a budget. Now it can read the script first and learn
the most steps any run can spend, in the run-time count's own units, or that no bound exists
and why.*

- **The API, as the note designs it, beside `check` in `baker::script`** (Q4).
  `struct CostBound { bool bounded; uint64_t steps; Error why; }` and
  `cost_bound(ctx, function | command, options = {}, trees = {})`. It reads what `check`
  reads (the Context's registrations, the trees' `{func}`, `{override}`, `{class}`,
  `{extend}` and `{new}` over them, and the session's `#shape` forms from `options.packs`)
  and evaluates nothing. `src/script/cost.cpp`, tool code a game that never calls it does
  not link.
- **What it charges is what `call_body` charges, where it charges it** (D333): a call its
  function's cost plus its arguments; a literal, `$var` or `[property]` nothing; `{if}` its
  cost, its condition and the larger branch; `{do}` its bindings' values and its body;
  `{func}`, `{override}`, `{class}`, `{extend}` their cost (a body is not run); `{new}` the
  parameter values; a script function 1, its arguments and its body; a message 1, its
  arguments and the largest handler or native method it can reach: the named object's class,
  its bases and its method, or, for an object computed at run time, every handler and method
  of that name in the Context and the trees. `get`, `set`, `type` and `name`, which every
  object answers, count their arguments. A Scheduler's `delay_task`, `interp_task` and
  `thread_task` count their evaluated arguments, not the body, which runs in later ticks on
  its own count (they are found by the Scheduler's type, so the method table carries no flag
  for it).
- **Each body is bounded once**, memoized by its definition array; a body already on the
  path is recursion. Sums saturate at 2^63 and read as unbounded.
- **Unbounded, with the first reason, located at the call that gives it:** "'fib' calls
  itself" (", through 'pong', 'relay'" for mutual recursion); "'x' is not defined" (code
  `not_found`, as `check` lists it in demand); "'x' declares no bound
  (FuncRef::cost_unbounded)"; "'x' takes its arguments unevaluated and declares no bound
  (FuncRef::evaluates_once, FuncRef::cost)" for a native with a raw parameter, or a rest it
  reads through `Args`, that declares neither (Q3). A function declared with
  `Context::declare` evaluates its rest before its body, so its rest is not raw. The reason
  is `Limit` otherwise. The text is built only when the walk fails.
- **`CheckOptions::costs`** has `check` list each script function the trees define
  (`CheckReport::Cost{name, file, line, bound}`), in the order the trees first define them;
  file and line are the definition the bound reads, the last one. One walker serves the
  whole report, so a body shared by many functions is walked once. The text report adds
  `cost: 'name' (file:line): at most N steps` or `... unbounded: <why>`.
- **Check's JSON is 1.7, the reference 1.8.** The note named 1.6 and 1.7; D329 took those
  for `sends` and the message registry, so these are the next. Check adds `costs`
  (`name`, `file`, `line`, `bounded`, `steps` or null, `why` null or `{code, file, line,
  message}`), `[]` without the option. A reference function adds `"cost": N` for a declared
  cost, `null` for `cost_unbounded`, absent for the default, as the note says.
- **Decided where the note was silent: the reference also writes `"evaluates_once": true`.**
  The note's purpose for the reference fields is that a tool which declares the game's
  functions from it bounds as the game does; without `evaluates_once`, every raw native the
  game declares once-only (Baker's own `if`, `set`, `and`, ... and any host's) would read
  unbounded in the tool. A test declares three natives from the reference and gets the
  game's bounds.
- **Not done: `MethodRef::evaluates_once`.** A native method with a raw parameter reads
  unbounded, with the reason, as D333 left `MethodRef::cost` until a host asks.
- **The bound against the count.** `tests/script/test_cost_bound.cpp` runs each kind of
  node, natives of each kind, recursion (direct, mutual), an unknown name, a 34-deep chain
  past 2^63, messages to a known class and a computed object, the trees over the Context, the
  reference round trip, and `check`'s costs in text and JSON. On every straight-line form the
  bound is checked equal to what a run spends (under `kStepBudget`). The stacks' metric
  forms (`stacks/*/metrics/*.dta`, each `(pass {...})`) are each bounded and run: the
  bound is exactly what each spends; one that calls a game's own native, which the test's
  Context lacks, reads unbounded as `not_found`. The determinism corpus now bounds every
  form before evaluating it and writes `bound N, spent M` to its transcript; the program
  fails if a form spends more than its bound, or a form with no `if` and no recursion that
  runs to its end spends other than its bound (all 62 forms: every bounded one is exact,
  `{fib 20}` and `{not_written_yet 1}` unbounded). Its `log` native declares
  `evaluates_once()`.
- **Shipping and determinism.** `cost_bound` works in shipping, reads only registration
  data and the trees, and walks in definition order, so the bound and the first reason are
  the same on every platform and every layout (the corpus's transcript holds them).
- **Costs.** `tools/count_instructions.py` against D333 (45a46af), release, this machine:

  | case | D333 | D334 | change |
  |---|---:|---:|---:|
  | call | 332.0 | 362.0 | +9.04% |
  | message | 136.0 | 136.0 | 0 |
  | frame | 200.0 | 200.0 | +0.02% |
  | check | 3,935,476.3 | 3,934,519.2 | −0.02% |
  | script_check | 1,906,052.8 | 1,914,011.1 | +0.42% |

  The library's call path did not change, and `call` was counted by function (cachegrind,
  200,000 calls): `Context::Impl::call` is 24,800,124 on both sides; the difference is in
  the driver's own translation unit, whose native thunk (`describe_native<...>::_FUN`) now
  calls `Args::read_into<long>` for both arguments where it inlined one (thunk 15,400,077 →
  12,000,060, `read_into` 9,400,047 → 18,800,094). It is the flip D329 recorded the other
  way (361 → 331): new declarations in `script.hpp` move GCC's inlining in a TU that
  includes it. `script_check` grows about 8,000 instructions a check (0.4%), the report's
  new list and the option's test; `check` and the rest are within noise.
- **Docs.** `docs/language.md` ("Steps": the bound before running), `docs/cookbook.md`
  ("Budgets for script you did not write": a bound before running), `docs/check-json.md`
  (1.7, `costs`), `docs/reference-json.md` (1.8, `cost` and `evaluates_once`, and declaring
  them in a tool), and `cost_bound`'s block in `script.hpp`.

## D335. Atomic evaluation: a journal of what script changed, undone if it fails

*Step 6 of `dev/requirements-0003-0005.md` (note 0003, §1.3; owner's answer Q2, opt-in): an
evaluation stopped halfway, by its budget or by an error, left what it had done so far: a
mod's handler that set a variable, made an object and then failed left both. A host running
script it did not write can now ask for all or nothing.*

- **`EvalLimits::atomic`**, on `Context::eval`, `Context::run` and `eval_request`. While it
  runs the Context keeps a journal; on any error it undoes it, newest first, and on success
  forgets it. Without it nothing is recorded: `Context::eval(node)` and a non-atomic
  `eval(node, limits)` are the code they were.
- **What is undone** (the note's list):
  - a store to a variable (`Raw<Var>::store`: `{set}`, `{+=}` and the other assignments):
    the value it replaced. A store to a cell a call of the evaluation bound (its parameters,
    `{do}`'s bindings) is not restored: `Rebind` already gave the cell back when the call
    ended. Each entry keeps the `saved` index of the binding it wrote, found by scanning the
    bindings made since the outermost atomic evaluation began, and an undo skips an entry
    whose binding is above its own evaluation's mark. So nested evaluations agree: a cell
    bound between the outer and the inner mark is restored by the inner undo (the call is
    still running) and skipped by the outer one (it has returned). Every store is recorded,
    not the first only: undone newest first, the oldest value wins, with no search;
  - a loose parameter set on an object (`set_property`'s parameter path: a script object's
    properties, a native object's untyped parameters, `{o set k v}`, `{set [k] v}`, `{new}`'s
    `(k v)`): its old value, or its absence, removed again. A native type's typed property
    runs the host's setter and is the host's state, as the note says of native code; it is
    not undone, and the docs say so;
  - `{new}`: the object is removed and destroyed (deferred if a call is still running, as
    `Context::remove` does);
  - `{delete}`, and any removal deferred during it: the deferred list is cut back to its
    length when the evaluation began;
  - `{func}`, `{override}`, `{class}`, `{extend}`: through `note_function` and
    `note_class`, D146's journal generalised. `save_function`, `save_class` and `restore`
    are now shared by `run_autorun` and the journal. A class the evaluation created is
    removed, not left empty: unmapped, and kept in `retired_classes` until the Context
    settles. `run_autorun` keeps leaving it empty, since objects its commands made may be of
    it. `{extend}` of a bound type now notes before it makes the type's class, so the
    journal sees it as new;
  - a task spawned (`Scheduler::spawn`): cancelled. A task cancelled during it
    (`Scheduler::cancel`, script's `{scheduler cancel}` included) is cancelled when the
    outermost atomic evaluation succeeds, and never if it fails;
  - `Args::on_rollback(fn, user)`: a native's own undo.
- **Decided where the note was silent: `Args::Rollback` is `void (*)(void* user, bool
  undo)`, called exactly once.** `true` if the evaluation fails, in its turn among the other
  undos; `false` when the outermost atomic evaluation succeeds, so the native can free
  `user`; outside an atomic evaluation, `false` at once. Without the `false` call a native
  that allocated its undo's state would leak it on every success.
- **`config.set` registers its undo**: the path's scratch values before the set (read
  with `explain`), set again, or the path cleared from scratch when it had none. It reads
  them on every `config.set`, atomic or not: a console command at a person's pace, and no
  new API to ask whether an evaluation is atomic.
- **Nesting.** An inner atomic evaluation's mark is the journal's length, the deferred
  list's, the saved-state lists' and the bindings'. If it fails it undoes down to its mark;
  if it succeeds its entries stay for the outer one, and what waits for success (cancels,
  `on_rollback`'s release) runs only when the outermost closes. While undoing, `journaling`
  is 0, so an undo records nothing.
- **Storage.** One `Vec<Undo>` (kind, the cell or object, the old value, the scheduler and
  task, or the native's function) in the Context's allocator, kept warm: cleared, never
  shrunk. A function's or class's saved state copies its overloads or handlers, as
  `run_autorun`'s journal does. A test runs a warm atomic evaluation 100 times (a store, a
  handler that sets a property, a parameter set) and counts no allocation. A failure
  allocates its error, as any failure does.
- **Shipping and determinism.** Works in shipping. Undo order is the journal's order, the
  order the script ran, so a rollback is the same on every platform. The determinism corpus
  adds an atomic request that sets a variable, makes a named object and fails, then reads
  the variable (unchanged) and sends to the object (not defined).
- **Costs.** Off, it is one test of `Impl::journaling` on each path that changes state,
  none on a call. `tools/count` gains two cases, `store` (`{set $x 1}`) and `param`
  (`{c set lid 1}` on a script object); `tools/count_instructions.py` against D334
  (ff38be7), release, this machine:

  | case | D334 | D335 | change |
  |---|---:|---:|---:|
  | call | 362.0 | 362.0 | 0 |
  | var | 512.0 | 512.0 | 0 |
  | store | 508.0 | 516.0 | +1.57% |
  | param | 539.0 | 544.0 | +0.93% |
  | message | 136.0 | 136.0 | 0 |
  | handle_all | 4,772.0 | 4,772.0 | 0 |
  | frame | 199.9 | 199.9 | 0 |

  A store reads the Context through `Raw<Var>`, which now keeps it for variables too (its
  constructor takes the Context: `Raw(Context&, Node* cell, Symbol)`), then the flag: about
  five instructions in `store` and the rest where `read_var` builds it. A parameter set is
  already in `Impl` and pays the load and the test. Calls, reads and messages are unchanged.
- **Tests** (`tests/script/test_atomic.cpp`): each kind of change undone both after an
  ordinary error and after a `Limit` (a recursion under a 50-step budget): stores, with a
  call's own binding left alone, and a store from inside a native to a variable bound
  outside the evaluation; script-object properties and native objects' parameters,
  restored or removed; a typed property left; `{new}` removed and `{delete}` dropped; a
  redefined function, a new one, an `{override}` of a native, a redefined class, a new
  class and an `{extend}` of a bound type; a spawned task cancelled and a cancel dropped,
  then a cancel applied on success; `on_rollback`'s order and its three cases; a success
  that keeps every kind; nesting both ways; an atomic `eval_request`; `config.set`'s undo
  (development builds); and the warm allocation count.
- **Docs.** `docs/cookbook.md` ("Budgets for script you did not write": all or nothing),
  `docs/language.md` ("Steps": atomic evaluation), `docs/reply-json.md` (an atomic
  request), and `EvalLimits`' and `on_rollback`'s blocks in `script.hpp`.

## D336. `(@whole)` rules from enabled layers, through field types, and in the tools

*Step 9 of `dev/requirements-0003-0005.md` (note 0005), with the owner's two answers to what
D331 left open.* The rules now come from enabled layers only and follow nested shape types.
The tools read a whole field as one value.

- **Enabled layers only (the owner).** A disabled layer's `#shape` no longer governs, which
  revises D331's choice: the merge's rules are the shape check's. Turning a layer off takes
  its rules out of the merge, and a toggle re-merges each layer above it under the rules
  gathered again from the enabled layers below.
  - `Impl::shared_rules_below(i)` finds the session after the highest layer below *i* that
    has one. A session in which no form ever marked `(@whole)` returns null. That is the
    free path: one flag test, and the merge runs `run<false>` as before.
  - Otherwise `gather_rules` lists the disabled layers below that declare a `#shape`.
    - With none, it returns the session's rules unchanged.
    - With some, it builds the rules from that session's shape forms with those layers'
      forms left out. The result is cached on the Config by session and off-list, eight
      entries at most, so toggling between two states rebuilds nothing.
  - `LoadSession` keeps `whole_marked`, set by any form that marks `(@whole)`, even one the
    pack rule refuses. So a session whose only marking layer is off still knows to look.
  - The image replay records the shape forms of a stack whose read session is marked, so an
    image keeps a layer's forms to drop when that layer is disabled.
- **Nested types (the owner).** A `(@whole)` field of a shape reached only as another field's
  type governs at every path that type reaches. This covers types reached through
  `(list S)` and keyed records. The rule compiler (`build_whole_rules`, `places_of`)
  expands each shape's own place, its `(@at ...)`, `(@keyed)` or name, through every field
  whose type is that shape:
  - a field `g` of type `S` adds `parent places + g`;
  - a `(list S)` field adds `parent places + g *`.
  - The merge and the shape walk's matching are unchanged: a rule is still a path matched
    against the chain of tags.
  - *Cycles.* The expansion keeps a stack of the shapes it is inside. A shape reached again
    stops there, so a shape that holds itself, such as `(condition (all (list condition)))`,
    is followed one level: the field is whole at the first level, and the copy inside a
    replaced value is replaced with it.
  - A field that is itself whole is not followed: nothing inside it merges.
  - Each shape has at most 256 places (`kMaxPlaces`), a bound on a pathological diamond of
    types.
  - `WholeRules::shapes` lists every shape the expansion passed through. A `#shape` that
    redeclares one of them, or adds a field of a user shape's type, rebuilds the rules
    (`touches_rules`).
- **Step 9: the tools treat a whole field as one value.**
  - *Rows.* `collect_leaves` (and so `leaves_of`, the layer check's effect, `layer_effect`,
    `diff` and `promote`'s rows) emits a whole field as one leaf, `Leaf::whole`.
    - Its values are its children, tagged or not; its metadata are rows of their own.
    - The walk does not enter it.
    - `explain` of a whole field shows each layer's value whole.
    - The rules are those below the layer in question; `diff` and `explain` use the top's.
    - `collect_leaves` and `folds` are templates on whether there are rules, so a stack
      without them runs the walk as before.
  - *Folds.* The fold warning (D291) does not fire at or inside a whole field: the rows it
    holds are its value, not records.
  - *Edits.*
    - `Config::set` of a path inside a whole field is refused, naming the field: `'rule/cond/all' is
      inside 'cond', which is one value ((@whole)): set 'cond' whole`. So is a write-back.
    - Writing back the whole field itself replaces its row whole: the plan's targets
      include its tagged children.
    - `promote` writes a promoted whole field whole.
  - *The shape walk.* `shape::check`'s instance walk checks a whole field by its type and
    seals its array: `walk`, `here`, `step` and `along` do not descend into it. A rule's
    `RuleWalker` seals the whole fields of every shape that marks one, by the shape's own
    place.
  - *Format and IDs.* `format` lays a whole expression out as a list (test). The host's
    `--baker-mint-ids` refuses a table inside a whole field: `format: 'X' is inside 'F',
    which is one value ((@whole)): its children are not records`. An ID would make the
    value's rows look like records that merge one by one.
  - *JSON.* The shapes document is `baker.shapes` 1.9, with `"whole": true|false` on each
    field (`docs/reference-json.md`).
- **One file moved.** `leaves_of` and its walk moved from `config_write.cpp` to
  `config_leaves.cpp`. GCC was at its unit inlining budget in `config_write.cpp`
  (`-fopt-info-inline-missed` reports `inline-unit-growth limit reached` there at the base
  as well). Adding step 9's write-back code to that file pushed `Array::tag`, `rows_tagged`,
  `has_values` and the leaf `push_back` out of line in the walk: `check` was +0.85%, and
  +0.95% to +1.2% with the ruled instantiation removed or the old function copied verbatim. In a
  file of its own the walk inlines as it did before, slightly better.
- **Tests.**
  - `tests/shape/test_whole.cpp`:
    - nested and cyclic types, in both declaration orders;
    - `whole_marked`;
    - the shape walk not entering a whole field;
    - the agreement test's independent expansion of places over `shape::Set`.
  - `tests/data/test_whole_merge.cpp`:
    - a nested type's whole field merged;
    - a recursive type;
    - a layer pushed disabled, toggled, under `(when ...)`, checked, and through a
      `LayerChecker`;
    - check rows, with no fold warning inside;
    - the `config.set` refusal;
    - write-back whole, and its refusal;
    - promote whole.
  - `tests/tools/test_whole_tools.cpp` (new): `layer_effect`, `diff`, `explain`, and
    `format`'s layout.
  - `tests/tools/test_rules.cpp`: a rule does not read inside a whole field.
  - `tests/host/test_commands.py`: the JSON version, `whole`, and the mint refusal.
  - `tests/shape/test_shape.cpp`: the JSON.
- **Numbers.** `tools/count_instructions.py` against step 8's merge (1f3199b), instructions
  per operation:

  | case | 1f3199b | D336 | change |
  |---|---:|---:|---:|
  | parse | 1,915,962 | 1,915,873 | −0.00% |
  | merge | 1,226,446 | 1,226,494 | +0.00% |
  | merge_pinned | 1,366,708 | 1,366,555 | −0.01% |
  | merge_append | 1,673,546 | 1,672,683 | −0.05% |
  | merge_stack | 560,955 | 561,195 | +0.04% |
  | merge_ruled | 614,017 | 614,230 | +0.03% |
  | merge_whole | 659,908 | 660,430 | +0.08% |
  | check | 3,925,123 | 3,918,612 | −0.17% |
  | check_pinned | 4,527,365 | 4,520,679 | −0.15% |
  | lookup | 211 | 211 | 0 |
  | set | 688 | 688 | 0 |

  - Every merge case is within the ±0.1% the same binaries move between runs (D331).
    `merge_stack` is the toggle path with no rule.
  - `check` and `check_pinned` gain a little from the moved walk.
  - A new driver case, `merge_rules_off`, toggles a layer that holds only `merge_whole`'s
    rule, under the table and the restating layer. Each op re-merges both with the rules
    on or off, gathered or found in the cache: 1,224,090 an op. The base cannot build it,
    so there is no change to report; two `merge_whole`-sized merges are about 1.32M.
- **Left open.**
  - A recursive type is followed one level. A deeper copy is whole only inside a value
    replaced above it, not as a key of its own.
  - `RuleWalker` seals by a shape's own place, not through nested types.
  - `config.set`, write-back and `diff` read the top of the stack's rules.
  - `CHANGELOG.md` is step 10's.

## D337. Received text reads within its own limits; a refused read keeps at most the cap

*From a host's requirement: bound what reading text it received may cost, apart from the
game's own data (`dev/received-text-limits.md`, the owner's answers of 2026-12-08).* Measured
at 0.10.0, `check_layer_text` and `LayerChecker::check_text` honoured none of the three parse
limits, and `push_layer_text` honoured them only when they were set before the game's own
layers were read, so they capped that data too.

- **Why the checks passed.** They read with a copy of `read_session()`, which before the
  first merge is a default session, whatever `session()` held. And each layer reads with a
  copy of the session after the layer below it, limits included, so limits set on
  `session()` later never reached a layer above one already read.
- **`ConfigOptions::received`** (the owner): a `ParseLimits` for every read of text the host
  hands the Config, set once with it. `Impl::read` gives a text layer's read these limits,
  and a file layer's `session()`'s as they are now; that covers `push_layer_text`,
  `set_layer_text` and the re-read of a text layer when a layer below it changes.
  `check_layer_text` sets them on its session copy; a `LayerChecker` copies them into its
  state, so a check on another thread honours them. Under a policy or without one.
- **Tight defaults** (the owner): 16,384 new names, 1,048,576 nodes and 65,536 nodes from
  macros; depth and includes as `ParseLimits`. Breaking: a host that pushes larger text
  raises them. Every test in the suite reads within them.
- **`session().limits` is live for file layers.** A file layer reads with the limits
  `session()` holds when it is read, and `read_session()` carries them as of the last merge
  (`refresh_read` sets them even when it keeps the same session).
- **An exact cap.** The symbol table counted a new name after interning it, so a refused read
  kept the cap and one more. `Table::add` now checks the read's counter first: at the cap it
  counts the name, trips the node limit and returns the empty symbol, interning nothing, so
  the read fails at its next node as before, having added at most the cap. A name another
  thread interned since the probe is refused too; the read fails all the same. The check is
  on `add`, which is already out of line and takes the lock; the lock-free probe for a known
  name is unchanged. The file's own name counts, as before.
- **Declarations in a layer's effect** (the same host's other requirement) need no change:
  since D261 each `LayerEffectEntry` marks a declaration with `declares` (`#pack`, `#origin`,
  `#shape`), and the console's reply and the kit's listing carry it. `LayerReport::effect`'s
  comment and the cookbook now say how a host that counts values skips them.

Results. Tests: each of the three limits refuses text past it in `check_layer_text` (with and
without a policy), `LayerChecker::check_text`, `push_layer_text` (with and without) and
`set_layer_text`, after a base layer was pushed, changing nothing; a refused read adds at most
the cap; the defaults are tighter than the game's and refuse 1M nodes; a file layer honours
`session()` limits lowered after the layers below it were read; and a checker on another
thread refuses past its Config's limits.

Instructions per operation (`tools/count_instructions.py`, Release, against 011cd38):

| case | 011cd38 | D337 | change |
|---|---:|---:|---:|
| parse | 1,916,066.6 | 1,917,086.0 | +0.05% |
| check | 3,918,251.5 | 3,919,210.0 | +0.02% |
| lookup | 209.0 | 209.0 | +0.00% |
| set | 690.0 | 689.0 | -0.14% |
| merge_stack | 560,744.7 | 560,689.2 | -0.01% |

Wall clock (`tools/bench_compare.py`, 5 runs a side): no row's range moved apart. Parse
22.0 ms both; `check_layer_text` 341.1 → 344.2 us, `push_layer_text` with a policy 414.7 →
400.9 us, `LayerChecker::check_text` 316.6 → 317.9 us, each within the other's range.
