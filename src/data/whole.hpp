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
    explicit WholeRules(const Allocator& a) : rules(a), names(a) {}
    Vec<WholeRule> rules;
    // A bit per symbol index for each field name a rule mentions: the merge's first test.
    Vec<uint64_t> names;

    // Whether the child `field` of the array whose ancestors' tags, from the root's child
    // down to the array's own, are `chain` is a whole field: a bit test on the field's name,
    // then a match of each rule naming it against the chain (D331).
    [[nodiscard]] bool here(std::span<const Symbol> chain, Symbol field) const noexcept {
        return mentions(field) && governs(chain, field);
    }
    [[nodiscard]] bool mentions(Symbol field) const noexcept {
        const uint32_t i = field.index();
        return (i >> 6) < names.size() && ((names[i >> 6] >> (i & 63)) & 1) != 0;
    }
    [[nodiscard]] bool governs(std::span<const Symbol> chain, Symbol field) const noexcept;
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

class MergeScratch;

// A layer merged onto the stack below it, under the merge rules in force below the layer
// (D331): a whole field the layer restates replaces the stack's. `rules` null: the plain
// Overwrite merge, as a stack with no (@whole) always has. Every merge of a Config's layers
// and of scratch goes through it; baker::merge stays shape-free.
[[nodiscard]] Ref<Array> merge_layer(const Array& stack, const Array& layer,
                                     const WholeRules* rules, MergeScratch& scratch);

}  // namespace baker::detail
