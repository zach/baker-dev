#include "whole.hpp"
#include "merge.hpp"

#include <algorithm>
#include <optional>

namespace baker::detail {

namespace {

struct Words {
    Symbol whole{"@whole"}, at{"@at"}, keyed{"@keyed"};
};
const Words& words() {
    static const Words w;
    return w;
}

// The (@at ...) path as shape::Set reads it: symbols, each perhaps dotted.
void path_of(Values v, Vec<Symbol>& out) {
    out.clear();
    for (const Node& p : v) {
        const auto seg = p.try_sym();
        if (!seg) continue;
        std::string_view text = seg->str();
        for (size_t dot; (dot = text.find('.')) != std::string_view::npos;) {
            out.emplace_back(text.substr(0, dot));
            text.remove_prefix(dot + 1);
        }
        out.emplace_back(text);
    }
}

// A field's declaration in a #shape form: a non-metadata tag and a type after it.
const Array* field_in(const Node& n) noexcept {
    const Array* f = n.try_array();
    if (!f || f->size() < 2) return nullptr;
    const Symbol tag = f->tag();
    return tag.empty() || tag.is_meta() ? nullptr : f;
}

std::optional<uint32_t> rank_of(const LoadSession& packs, Symbol file) noexcept {
    const Pack* p = packs.pack_of(file);
    return p ? std::optional<uint32_t>(p->rank) : std::nullopt;
}

}  // namespace

bool touches_rules(const Array& form, const WholeRules* rules) noexcept {
    if (rules)
        for (const WholeRule& r : rules->rules)
            if (r.shape == form.tag()) return true;
    const Words& w = words();
    for (const Node& n : form.nodes().subspan(1))
        if (const Array* f = field_in(n); f && f->meta_first() && f->meta(w.whole)) return true;
    return false;
}

Rc<WholeRules> build_whole_rules(std::span<const ShapeDecl> shapes, const LoadSession& packs,
                                 const Allocator& alloc) {
    // Each shape as the forms so far declare it: its place, and every field it declares with
    // the file that declared it last and whether it is whole (a pack's rank is the file's).
    struct Held {
        Symbol field, file;
        bool whole = false;
    };
    struct Declared {
        explicit Declared(const Allocator& a) : at(a), fields(a) {}
        Symbol name;
        Vec<Symbol> at;
        bool keyed = false;
        Vec<Held> fields;
    };
    const Words& w = words();
    Vec<Declared> declared(alloc);
    bool any = false;
    for (const ShapeDecl& d : shapes) {
        const Array& form = *d.form;
        // A form holding a verb is refused whole by shape::Set; so here.
        if (form.has_marker()) continue;
        const Symbol name = form.tag();
        auto s = std::find_if(declared.begin(), declared.end(),
                              [&](const Declared& x) { return x.name == name; });
        if (s == declared.end()) {
            declared.emplace_back(alloc);
            s = declared.end() - 1;
            s->name = name;
        }
        for (const Node& n : form.nodes().subspan(1)) {
            const Array* c = n.try_array();
            if (!c || c->empty()) continue;
            const Symbol tag = c->tag();
            if (tag == w.keyed) {
                s->keyed = true;
            } else if (tag == w.at) {
                path_of(c->values(), s->at);
            } else if (const Array* f = field_in(n)) {
                const bool marked = f->meta_first() && f->meta(w.whole);
                auto h = std::find_if(s->fields.begin(), s->fields.end(),
                                      [&](const Held& x) { return x.field == tag; });
                if (h == s->fields.end()) {
                    s->fields.push_back({tag, f->file(), marked});
                    any = any || marked;
                    continue;
                }
                const bool whole = h->whole || marked;
                const auto held = rank_of(packs, h->file);
                const auto next = rank_of(packs, f->file());
                // A softer pack may not add (@whole) to a harder pack's field (D145).
                if (held && next && *next > *held && whole != h->whole) continue;
                h->file = f->file();
                h->whole = whole;
                any = any || whole;
            }
        }
    }
    if (!any) return nullptr;
    auto rules = Rc<WholeRules>::make(alloc, alloc);
    const auto mention = [&](Symbol name) {
        const uint32_t i = name.index();
        if ((i >> 6) >= rules->names.size()) rules->names.resize((i >> 6) + 1, 0);
        rules->names[i >> 6] |= uint64_t{1} << (i & 63);
    };
    for (const Declared& s : declared)
        for (const Held& h : s.fields) {
            if (!h.whole) continue;
            WholeRule r(alloc);
            r.shape = s.name;
            r.at = s.at;
            r.keyed = s.keyed;
            r.field = h.field;
            mention(h.field);
            rules->rules.push_back(std::move(r));
        }
    return rules;
}

bool WholeRules::governs(std::span<const Symbol> chain, Symbol field) const noexcept {
    if (chain.empty()) return false;  // a child of the root: no record holds it
    static const Symbol any("*");
    const Symbol parent = chain.back();
    const std::span<const Symbol> above = chain.first(chain.size() - 1);
    for (const WholeRule& r : rules) {
        if (r.field != field || (!r.keyed && r.shape != parent)) continue;
        if (!r.keyed && r.at.empty()) return true;  // by its tag, anywhere
        if (r.at.size() != above.size()) continue;
        bool at = true;
        for (size_t i = 0; i < above.size() && at; ++i) at = r.at[i] == any || r.at[i] == above[i];
        if (at) return true;
    }
    return false;
}

Ref<Array> merge_layer(const Array& stack, const Array& layer, const WholeRules* rules,
                       MergeScratch& scratch) {
    scratch.whole = rules;
    Ref<Array> merged = merge(stack, layer, MergePolicy::Overwrite, scratch);
    scratch.whole = nullptr;
    return merged;
}

}  // namespace baker::detail
