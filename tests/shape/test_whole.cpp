// (@whole) fields (D330): the shape metadata, and the merge rules the session reads straight
// from the #shape forms, which must agree with shape::Set's flags. White-box: the rules are
// internal to baker::data (src/data/whole.hpp).
#include <doctest.h>
#include <baker/cache.hpp>
#include <baker/parse.hpp>
#include <baker/shape.hpp>
#include <baker/std_interop.hpp>

#include "data/session.hpp"
#include "data/whole.hpp"
#include "ok.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace baker;
using baker::test::ok;

namespace {

// A rule spelled for comparison: shape, place, keyed, field.
std::string spelled(Symbol shape, std::span<const Symbol> at, bool keyed, Symbol field) {
    std::string s(shape.str());
    s += " at";
    for (const Symbol a : at) s += " " + std::string(a.str());
    s += keyed ? " keyed " : " ";
    s += field.str();
    return s;
}

std::vector<std::string> session_rules(const LoadSession& session) {
    std::vector<std::string> out;
    if (const detail::WholeRules* rules = detail::SessionAccess::whole_rules(session))
        for (const detail::WholeRule& r : rules->rules)
            out.push_back(spelled(r.shape, {r.at.data(), r.at.size()}, r.keyed, r.field));
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> set_rules(const shape::Set& set) {
    std::vector<std::string> out;
    for (const shape::Shape& s : set.shapes())
        for (const shape::Field& f : s.fields)
            if (f.whole)
                out.push_back(spelled(s.name, {s.at.begin(), s.at.end()}, s.keyed, f.name));
    std::sort(out.begin(), out.end());
    return out;
}

// The session's rules and the Set's flags, for the shapes `session` read.
void agree(const LoadSession& session, const std::string& what) {
    shape::Set set;
    shape::Report report;
    set.add(session, report);
    INFO(what);
    CHECK(session_rules(session) == set_rules(set));
}

bool has(const List<Error>& list, std::string_view part) {
    return std::any_of(list.begin(), list.end(), [&](const Error& e) {
        return to_string(e).find(part) != std::string::npos;
    });
}

const char* const kTrigger =
    "#shape (reward_item (item symbol) (count int))\n"
    "#shape (trigger (@at quests * triggers) (@keyed)\n"
    "   (when any (@whole))\n"
    "   (reward (list reward_item) (@whole))\n"
    "   (cooldown float))\n";

}  // namespace

TEST_CASE("(@whole) is metadata on any field type, read and stored") {
    LoadSession session;
    (void)ok(read_string(std::string(kTrigger) + "#shape (counter (n int (@whole)) (m int))\n",
                         "t.dta", session));
    shape::Set set;
    shape::Report report;
    set.add(session, report);
    CHECK(report.errors.empty());
    const shape::Shape* t = set.find("trigger");
    REQUIRE(t);
    CHECK(t->field("when")->whole);
    CHECK(t->field("when")->type == shape::Type::Any);
    CHECK(t->field("reward")->whole);
    CHECK(t->field("reward")->type == shape::Type::List);
    CHECK_FALSE(t->field("cooldown")->whole);
    CHECK(set.find("counter")->field("n")->whole);
    CHECK_FALSE(set.find("counter")->field("m")->whole);
    CHECK_FALSE(set.find("reward_item")->field("item")->whole);
}

TEST_CASE("(@whole) takes nothing") {
    LoadSession session;
    (void)ok(read_string("#shape (s (x any (@whole yes)))", "t.dta", session));
    shape::Set set;
    shape::Report report;
    set.add(session, report);
    CHECK(has(report.errors, "field 'x' is (@whole), which takes nothing"));
}

TEST_CASE("a whole field in a view is (@view no)") {
    const auto view_errors = [](std::string_view text) {
        LoadSession session;
        (void)ok(read_string(text, "t.dta", session));
        shape::Set set;
        shape::Report report;
        set.add(session, report);
        REQUIRE(report.errors.empty());
        (void)shape::view_shapes(set, {}, report);
        return report.errors;
    };
    CHECK(has(view_errors("#shape (s (@view) (when int (@whole)))"),
              "field 'when' of shape 's' is (@whole)"));
    CHECK(view_errors("#shape (s (@view) (when int (@whole) (@view no)) (n int))").empty());
}

TEST_CASE("a softer pack may not add (@whole) to a harder pack's field (D145)") {
    LoadSession session;
    session.set_pack_levels({"game", "mod"});
    (void)ok(read_string("#pack (core (level game))\n#shape (rule (when any) (then any (@whole)))",
                         "core.dta", session));
    (void)ok(
        read_string("#pack (mod (level mod) (requires core))\n"
                    "#shape (rule (when any (@whole)) (then any) (extra any (@whole)))",
                    "mod.dta", session));
    shape::Set set;
    shape::Report report;
    set.add(session, report);
    CHECK(has(report.warnings, "'when' is declared by a harder pack"));
    CHECK_FALSE(set.find("rule")->field("when")->whole);
    // Restated without (@whole), a whole field stays whole: there is nothing to drop.
    CHECK(set.find("rule")->field("then")->whole);
    // A field the softer pack declares first is its own.
    CHECK(set.find("rule")->field("extra")->whole);
    CHECK(session_rules(session) == set_rules(set));
    CHECK(session_rules(session) == std::vector<std::string>{"rule at extra", "rule at then"});

    // A harder pack's (@whole) on a softer pack's field is the harder pack's to add.
    LoadSession up;
    up.set_pack_levels({"game", "mod"});
    (void)ok(read_string("#pack (mod (level mod))\n#shape (r (when any))", "mod.dta", up));
    (void)ok(
        read_string("#pack (core (level game))\n#shape (r (when any (@whole)))", "core.dta", up));
    agree(up, "harder after softer");
    CHECK(session_rules(up) == std::vector<std::string>{"r at when"});
}

TEST_CASE("the rules follow the shape's place as declarations combine") {
    LoadSession session;
    (void)ok(read_string("#shape (trigger (when any))\n", "a.dta", session));
    CHECK(detail::SessionAccess::whole_rules(session) == nullptr);
    (void)ok(read_string("#shape (trigger (when any (@whole)))\n", "b.dta", session));
    CHECK(session_rules(session) == std::vector<std::string>{"trigger at when"});
    // A later (@at ...) and (@keyed), with no (@whole) in the form, move the rule.
    (void)ok(read_string("#shape (trigger (@at quests * triggers) (@keyed))\n", "c.dta", session));
    CHECK(session_rules(session) ==
          std::vector<std::string>{"trigger at quests * triggers keyed when"});
    agree(session, "combined");
    // Dotted paths split as the shape library splits them.
    LoadSession dotted;
    (void)ok(read_string("#shape (t (@at quests.*.triggers) (@keyed) (when any (@whole)))\n",
                         "d.dta", dotted));
    CHECK(session_rules(dotted) == std::vector<std::string>{"t at quests * triggers keyed when"});
    agree(dotted, "dotted");
}

TEST_CASE("a session without (@whole) holds no rules; sessions copied share them") {
    LoadSession plain;
    (void)ok(read_string("#shape (unit (hp int) (tags (list symbol)))\n", "u.dta", plain));
    CHECK(detail::SessionAccess::whole_rules(plain) == nullptr);
    LoadSession ruled;
    (void)ok(read_string(kTrigger, "t.dta", ruled));
    const LoadSession copy = ruled;
    REQUIRE(detail::SessionAccess::whole_rules(ruled));
    CHECK(detail::SessionAccess::whole_rules(copy) == detail::SessionAccess::whole_rules(ruled));
    // A form that touches no rule keeps the same rules.
    LoadSession more = ruled;
    (void)ok(read_string("#shape (other (x int))\n", "o.dta", more));
    CHECK(detail::SessionAccess::whole_rules(more) == detail::SessionAccess::whole_rules(ruled));
}

TEST_CASE("a cache keeps the rules: its replay records the forms again") {
    for (const bool drop : {false, true}) {
        LoadSession s;
        s.record_for_cache = true;
        const Ref<Array> root = ok(read_string(
            std::string(kTrigger) + "(quests (q1 (triggers (t1 (when (all a (not b)))))))\n",
            "q.dta", s));
        s.drop_metadata = drop;
        std::string bytes;
        REQUIRE(write_cache(*root, string_out(bytes), &s));
        LoadSession back;
        (void)ok(read_cache_bytes(bytes, "q.datb", back));
        INFO("drop_metadata " << drop);
        CHECK(session_rules(back) == session_rules(s));
        CHECK(session_rules(back).size() == 2);
    }
}

TEST_CASE("the session's rules agree with shape::Set for every shape in the tests and stacks") {
    // Each file that declares a #shape, read alone; a file that needs its project (packs,
    // includes) and does not read alone is skipped, and enough must read.
    namespace fs = std::filesystem;
    size_t read = 0, ruled = 0;
    for (const char* dir : {"tests", "stacks", "examples"}) {
        const fs::path root = fs::path(BAKER_SOURCE_DIR) / dir;
        for (const auto& e : fs::recursive_directory_iterator(root)) {
            if (!e.is_regular_file() || e.path().extension() != ".dta") continue;
            std::ifstream in(e.path());
            std::stringstream text;
            text << in.rdbuf();
            if (text.str().find("#shape") == std::string::npos) continue;
            LoadSession session;
            session.set_pack_levels({"engine", "game", "dlc", "mod", "user"});
            if (!read_file(e.path().string(), session)) continue;
            ++read;
            ruled += detail::SessionAccess::whole_rules(session) ? 1 : 0;
            agree(session, e.path().string());
        }
    }
    CHECK(read >= 10);
    // And the fixtures here, which mark fields whole.
    for (const char* text :
         {kTrigger, "#shape (a (x any (@whole)))\n#shape (a (@at p q) (y int (@whole)))\n",
          "#shape (k (@at m *) (@keyed) (e any (@whole)) (f (list int) (@whole)))\n"}) {
        LoadSession session;
        (void)ok(read_string(text, "f.dta", session));
        agree(session, text);
    }
    MESSAGE(read << " files with shapes read; " << ruled << " with (@whole)");
}
