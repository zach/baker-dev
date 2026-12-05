// Whole fields in the merge (D331): a field a #shape marks (@whole) is replaced by the layer
// that restates it, under the rules declared below that layer, at every merge site.
#include <doctest.h>
#include <baker/config.hpp>
#include <baker/image.hpp>
#include <baker/parse.hpp>
#include <baker/project.hpp>
#include <baker/std_interop.hpp>
#include <baker/write.hpp>

#include "dev_only.hpp"
#include "ok.hpp"
#include "temp_dir.hpp"

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

using namespace baker;
using baker::test::ok;

namespace {

const char* const kRules = "#shape (rule (cond any (@whole)) (other any))\n";

// The array at a '/'-separated path of tags, or null.
const Array* find(const Array& root, std::string_view path) {
    const Array* a = &root;
    while (a && !path.empty()) {
        const size_t slash = path.find('/');
        a = a->try_find(Symbol(path.substr(0, slash)));
        path = slash == std::string_view::npos ? std::string_view() : path.substr(slash + 1);
    }
    return a;
}

// A Config of text layers, bottom to top.
struct Stack {
    Config cfg{{.tweaks = nullptr}};
    explicit Stack(std::initializer_list<std::pair<const char*, std::string>> layers) {
        for (const auto& [name, text] : layers) REQUIRE(cfg.push_layer_text(name, text));
    }
    [[nodiscard]] std::string at(std::string_view path) const {
        const Array* a = find(*cfg.root(), path);
        return a ? to_string(*a) : std::string("<none>");
    }
};

}  // namespace

TEST_CASE("a restated expression replaces the one below, not merges into it") {
    Stack s{{"rules", kRules},
            {"base", "(rule (cond (all a (not b))))"},
            {"mod", "(rule (cond (any c d)))"}};
    CHECK(s.at("rule/cond") == "(cond (any c d))");
    // Without the rule, the expression merges as a record would.
    Stack plain{{"base", "(rule (cond (all a (not b))))"}, {"mod", "(rule (cond (any c d)))"}};
    CHECK(plain.at("rule/cond") == "(cond (all a (not b)) (any c d))");
}

TEST_CASE("an undeclared field merges by tag as before, beside a whole one") {
    Stack s{{"rules", kRules},
            {"base", "(rule (other (all a)) (cond (all a)))"},
            {"mod", "(rule (other (any b)) (cond (any b)))"}};
    CHECK(s.at("rule/other") == "(other (all a) (any b))");
    CHECK(s.at("rule/cond") == "(cond (any b))");
    // A field of that name under another tag is not the shape's.
    Stack elsewhere{
        {"rules", kRules}, {"base", "(gate (cond (all a)))"}, {"mod", "(gate (cond (any b)))"}};
    CHECK(elsewhere.at("gate/cond") == "(cond (all a) (any b))");
}

BAKER_DEV_TEST_CASE("a rule declared by layer k governs the layers above k, not k or below") {
    Stack s{{"one", "(rule (cond (all a)))"},
            {"two", std::string(kRules) + "(rule (cond (any b)))"},
            {"three", "(rule (cond (not c)))"}};
    CHECK(s.at("rule/cond") == "(cond (not c))");
    REQUIRE(s.cfg.set_layer_enabled("three", false));
    // Layer two declared the rule and wrote the field: its own merge is not governed.
    CHECK(s.at("rule/cond") == "(cond (all a) (any b))");
}

BAKER_DEV_TEST_CASE("scratch obeys the rules of every layer") {
    Stack s{{"rules", kRules}, {"base", "(rule (cond (all a (not b))))"}};
    Ref<Array> any = ok(read_string("(any c d)", "v.dta"));
    REQUIRE(s.cfg.set(Path("rule.cond"), std::span<const Node>(any->nodes())));
    s.cfg.apply_edits();
    CHECK(s.at("rule/cond") == "(cond (any c d))");
}

TEST_CASE("metadata of a whole field merges key by key") {
    Stack s{{"rules", kRules},
            {"base", "(rule (cond (all a) (@desc \"kept\") (@kind expr)))"},
            {"mod", "(rule (cond (any b) (@kind other)))"}};
    CHECK(s.at("rule/cond") == "(cond (any b) (@desc \"kept\") (@kind other))");
}

TEST_CASE("#remove, #append and #drop on a whole field") {
    const auto with = [](const char* layer) {
        Stack s{{"rules", kRules}, {"base", "(rule (cond (all a) (not b)))"}, {"mod", layer}};
        return s.at("rule/cond");
    };
    CHECK(with("(rule (cond #remove))") == "<none>");
    CHECK(with("(rule (cond #append (any z)))") == "(cond (all a) (not b) (any z))");
    CHECK(with("(rule (cond #drop (all a)))") == "(cond (not b))");
    // A verb deeper inside a whole field resolves against nothing, as in a new key.
    CHECK(with("(rule (cond (all #append x)))") == "(cond (all x))");
}

TEST_CASE("a typed list of records marked whole is restated in its new order") {
    const char* shapes =
        "#shape (reward_item (item symbol))\n#shape (quest (reward (list reward_item) (@whole)))\n";
    Stack s{{"rules", shapes},
            {"base", "(quest (reward (reward_item (item gold)) (reward_item (item gem))))"},
            {"mod", "(quest (reward (reward_item (item gem)) (reward_item (item gold))))"}};
    CHECK(s.at("quest/reward") == "(reward (reward_item (item gem)) (reward_item (item gold)))");
    Stack more{{"rules", shapes},
               {"base", "(quest (reward (reward_item (item gold))))"},
               {"mod", "(quest (reward #append (reward_item (item gem))))"}};
    CHECK(more.at("quest/reward") == "(reward (reward_item (item gold)) (reward_item (item gem)))");
}

TEST_CASE("a keyed shape at a path governs its records' whole fields there only") {
    const char* shapes = "#shape (trigger (@at quests * triggers) (@keyed) (when any (@whole)))\n";
    Stack s{{"rules", shapes},
            {"base", "(quests (q1 (triggers (t1 (when (all a))))))\n(notes (t1 (when (all a))))"},
            {"mod", "(quests (q1 (triggers (t1 (when (any b))))))\n(notes (t1 (when (any b))))"}};
    CHECK(s.at("quests/q1/triggers/t1/when") == "(when (any b))");
    CHECK(s.at("notes/t1/when") == "(when (all a) (any b))");
}

TEST_CASE("a cached layer and the stack image give the tree the text gives") {
    test::TempDir dir;
    const std::string rules =
        dir.write("rules.dta", std::string(kRules) + "(rule (cond (all a (not b))))\n");
    const std::string mod = dir.write("mod.dta", "(rule (cond (any c d)))\n");
    std::string text_tree, image;
    {
        Config text({.tweaks = nullptr});
        REQUIRE(text.push_layer("rules", rules));
        REQUIRE(text.push_layer("mod", mod));
        text_tree = to_string(*text.root());
        CHECK(find(*text.root(), "rule/cond")->size() == 2);  // (cond (any c d))
        const Symbol contract[] = {Symbol("rules"), Symbol("mod")};
        REQUIRE(write_stack_image(text, contract, string_out(image)));
    }
    // Through caches: the second Config replays each layer's.
    const std::string caches = dir.path("cache");
    (void)dir.write("cache/.keep", "");
    for (int pass = 0; pass < (kShipping ? 0 : 2); ++pass) {  // shipping writes no cache
        Config cached({.edit_mode = false, .tweaks = nullptr, .cache_dir = caches});
        REQUIRE(cached.push_layer("rules", rules));
        REQUIRE(cached.push_layer("mod", mod));
        CHECK(to_string(*cached.root()) == text_tree);
    }
    const std::string path = dir.write("game.datb", image);
    Config shipped({.tweaks = nullptr, .stack_image = path});
    std::vector<ProjectLayer> layers;
    for (const auto& [name, file] : {std::pair<const char*, std::string>{"rules", rules},
                                     std::pair<const char*, std::string>{"mod", mod}}) {
        ProjectLayer l;
        l.name = Symbol(name);
        l.path = Symbol(std::string_view(file));
        layers.push_back(l);
    }
    REQUIRE(ok(shipped.push_image_layers({layers.data(), layers.size()})) == 2);
    CHECK(to_string(*shipped.root()) == text_tree);
    // A layer above the image's obeys the rules the image's layer declared.
    REQUIRE(shipped.push_layer_text("over", "(rule (cond (not e)))"));
    CHECK(to_string(*find(*shipped.root(), "rule/cond")) == "(cond (not e))");
}

TEST_CASE("a candidate's check merges it under the rules below its place") {
    Stack s{{"rules", kRules}, {"base", "(rule (cond (all a (not b))))"}};
    std::string seen;
    s.cfg.add_validator(
        [&](const ValidatorStack& stack, const Callback<void(const Error&)>&) {
            if (const Array* a = find(stack.root, "rule/cond")) seen = to_string(*a);
        },
        {.any_thread = true});
    REQUIRE(ok(s.cfg.check_layer_text("mod", "(rule (cond (any c d)))")).ok());
    CHECK(seen == "(cond (any c d))");
    // A checker, which keeps the rules above the stack it was made from.
    const LayerChecker checker = s.cfg.checker();
    REQUIRE(ok(checker.check_text("mod", "(rule (cond (not x)))")).ok());
    CHECK(seen == "(cond (not x))");
}

BAKER_DEV_TEST_CASE("promote merges the stack under the source under the rules") {
    test::TempDir dir;
    Config cfg({.edit_mode = true, .tweaks = nullptr});
    REQUIRE(cfg.push_layer(
        "rules", dir.write("rules.dta", std::string(kRules) + "(rule (cond (all a)) (n 1))\n")));
    REQUIRE(cfg.push_layer("mid", dir.write("mid.dta", "(rule (cond (any b)))\n")));
    REQUIRE(cfg.push_layer("top", dir.write("top.dta", "(rule (n 2))\n")));
    CHECK(to_string(*find(*cfg.root(), "rule/cond")) == "(cond (any b))");
    // promote merges the stack under the source with the source on top, under the rules.
    auto report = cfg.promote("mid", "top");
    REQUIRE(report);
    CHECK(to_string(*find(*cfg.root(), "rule/cond")) == "(cond (any b))");
}
