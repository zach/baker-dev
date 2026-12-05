#pragma once

// Merge rules (D330): the fields #shape forms declare (@whole), which a Config's merge
// replaces whole instead of merging key by key. baker::data does not depend on baker::shape,
// so the rules are read straight from the forms a session records, combined as
// shape::Set::add combines declarations; a test holds the two equal.

#include <baker/parse.hpp>

#include "common/containers.hpp"

#include <span>

namespace baker::detail {

// One field marked (@whole), and where the merge finds it: under an array the shape governs,
// by its tag anywhere (no `at`, not keyed), by its tag at the `at` path, or, keyed, any child
// at the `at` path, as the shape walk's `governs` reads a shape.
struct WholeRule {
    explicit WholeRule(const Allocator& a) : at(a) {}
    Symbol shape;    // the governing shape's name
    Vec<Symbol> at;  // its (@at ...) path, segments split at dots; `*` matches any tag
    bool keyed = false;
    Symbol field;  // the whole field's name
};

// The rules a session's #shape forms make, in the order their shapes were first declared.
// Built when a form changes them, then read-only: sessions copied from one another (a
// Config's layers) share it.
struct WholeRules {
    explicit WholeRules(const Allocator& a) : rules(a) {}
    Vec<WholeRule> rules;
};

// Whether `form`, a #shape's, might change a session's rules: it marks a field (@whole), or
// it names a shape that `rules` already holds (a new (@at ...) or (@keyed) moves its rules).
// One pass over the form's children; the parser asks it of each #shape it records.
[[nodiscard]] bool touches_rules(const Array& form, const WholeRules* rules) noexcept;

// The rules `shapes` make, combined in order as shape::Set::add combines them: a shape's
// last (@at ...) holds, (@keyed) once is keyed, and a field marked (@whole) stays whole. A
// softer pack's (@whole) on a field a harder pack declared is refused, as Set refuses it
// (D145). Null when no field is whole. `packs` ranks the files.
[[nodiscard]] Rc<WholeRules> build_whole_rules(std::span<const ShapeDecl> shapes,
                                               const LoadSession& packs, const Allocator& alloc);

}  // namespace baker::detail
