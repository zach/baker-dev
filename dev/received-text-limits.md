# Limits for received text (D337)

A design note for two requirements from a host that delivers layers during a session:
bound what reading received text may cost, apart from the game's own data; and tell a
layer's declarations from the values it changes. Status: answered by the owner on
2026-12-08, being built.

## What happens at 0.10.0

Measured on main at 011cd38, with each limit set on `cfg.session().limits` before anything
is pushed, and text past it:

| Limit, text past it | `check_layer_text` | `LayerChecker::check_text` | `push_layer_text` |
|---|---|---|---|
| `max_new_symbols` 100, 300 names | passes | passes | refused |
| `max_nodes` 1,000, 5,000 nodes | passes | passes | refused |
| `max_macro_nodes` 1,000, 10,000 | passes | passes | refused |

Three causes:

1. The checks read with a copy of `read_session()`. Before the first merge that is a default
   session, so a check uses the default limits whatever the host set.
2. Each layer reads with a copy of the session after the layer below it, limits included,
   so limits set on `session()` after a layer was read never reach the layers above it.
3. There is one set of limits. Text a host receives needs a few thousand names and nodes;
   the game's own data needs the defaults. Lowering them for one breaks or exposes the
   other.

And a refused read keeps one name past `max_new_symbols`: the symbol table counts a new
name after interning it, and the parser fails at its next node.

## The design

- **`ConfigOptions::received`**, a `ParseLimits`: the limits of every read of text a host
  hands the Config. That is `push_layer_text`, `set_layer_text`, the re-read of a text
  layer when a layer below it changes, `check_layer_text`, and `LayerChecker::check_text`,
  which copies them with the rest of its state, so a check on another thread honours them.
  Under a policy or without one. Set once, with the Config.
- **Tight defaults** (owner's answer): 16,384 new names, 1,048,576 nodes, 65,536 nodes from
  macros; depth and includes as `ParseLimits` (a received text includes nothing). Breaking:
  a host that pushes larger text raises them.
- **`session().limits` is live for file layers**: each file layer reads with the limits
  `session()` holds when it is read, not the copy the layer below it took. `read_session()`
  shows them as of the last merge.
- **An exact cap**: past `max_new_symbols` the symbol table interns nothing more for that
  read; the name reads as the empty symbol, and the read fails at its next node, as now.
  The names a refused read added are at most the cap. The check is on the path that adds a
  name, which is already out of line and takes a lock; the probe for a known name is
  unchanged, so a read within its limits costs nothing extra.

Rejected: limits on `LayerPolicy` (a push without a policy would stay unbounded), or a
setter on Config (more mutable state for a stamped report to depend on).

## Declarations in a layer's effect

Already met. Since D261 each `LayerEffectEntry` has `declares`: `#pack`, `#origin` or
`#shape` for a declaration, empty for a value. The console's reply and the kit's layer
listing carry it. A host that counts or lists the values a layer changes skips the entries
whose `declares` is set. The documentation of `LayerReport::effect` will say so.
