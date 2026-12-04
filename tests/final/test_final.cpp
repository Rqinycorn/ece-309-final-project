// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

TEST(heap_empty_throws) {
    MinHeap<int> h;
    CHECK(h.empty());
    CHECK_THROWS(h.top(), std::out_of_range);
    CHECK_THROWS(h.pop(), std::out_of_range);
    h.push(7);
    CHECK_EQ(h.top(), 7);
    CHECK_EQ(h.pop(), 7);
    CHECK(h.empty());
    CHECK_THROWS(h.pop(), std::out_of_range);
}

TEST(heap_greater_makes_max_heap) {
    MinHeap<int, std::greater<int>> h;
    for (int x : {2, 8, 5, 8, 1, 5}) {
        h.push(x);
    }
    std::vector<int> got;
    while (!h.empty()) {
        got.push_back(h.pop());
    }
    CHECK_EQ(got, (std::vector<int>{8, 8, 5, 5, 2, 1}));
}

TEST(heap_top_k_edge_cases) {
    std::vector<int> v{5, 1, 9, 3, 7};
    CHECK_EQ(top_k(v, 2), (std::vector<int>{9, 7}));
    CHECK(top_k(v, 0).empty());
    CHECK_EQ(top_k(v, 5), (std::vector<int>{9, 7, 5, 3, 1}));
    CHECK_EQ(top_k(v, 100), (std::vector<int>{9, 7, 5, 3, 1}));
    std::vector<int> none;
    CHECK(top_k(none, 3).empty());
    std::vector<int> dups{4, 4, 4, 2};
    CHECK_EQ(top_k(dups, 2), (std::vector<int>{4, 4}));
}

TEST(heap_top_k_matches_full_sort) {
    std::mt19937 rng(309);
    for (int round = 0; round < 50; round++) {
        std::vector<int> nums;
        int n = static_cast<int>(rng() % 200);
        for (int i = 0; i < n; i++) {
            nums.push_back(static_cast<int>(rng() % 100));
        }
        std::size_t k = rng() % 30;
        std::vector<int> sorted = nums;
        std::sort(sorted.begin(), sorted.end(), std::greater<int>());
        if (sorted.size() > k) {
            sorted.resize(k);
        }
        CHECK_EQ(top_k(nums, k), sorted);
    }
}

TEST(heap_top_k_timing_vs_sort) {
    std::mt19937 rng(42);
    std::vector<int> nums;
    for (int i = 0; i < 100000; i++) {
        nums.push_back(static_cast<int>(rng() % 1000000));
    }

    auto t1 = std::chrono::steady_clock::now();
    std::vector<int> best = top_k(nums, 10);
    auto t2 = std::chrono::steady_clock::now();
    std::vector<int> sorted = nums;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    auto t3 = std::chrono::steady_clock::now();

    std::vector<int> firstTen(sorted.begin(), sorted.begin() + 10);
    CHECK_EQ(best, firstTen);

    double heapMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    double sortMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
    std::cout << "    top_k (k = 10) on 100000 numbers: " << heapMs << " ms" << std::endl;
    std::cout << "    std::sort on 100000 numbers:      " << sortMs << " ms" << std::endl;
}

TEST(lru_get_refreshes_and_put_updates) {
    LruCache<std::string, int> c(3);
    c.put("a", 1);
    c.put("b", 2);
    c.put("c", 3);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "b", "a"}));

    REQUIRE(c.get("a") != nullptr);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"a", "c", "b"}));

    c.put("b", 20);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"b", "a", "c"}));
    CHECK_EQ(c.size(), std::size_t{3});
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    REQUIRE(c.get("b") != nullptr);
    CHECK_EQ(*c.get("b"), 20);

    c.put("d", 4);
    CHECK(!c.contains("c"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "b", "a"}));
}

TEST(lru_capacity_zero_and_one) {
    LruCache<int, int> zero(0);
    zero.put(1, 10);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get(1) == nullptr);
    CHECK(zero.keys_mru_to_lru().empty());
    CHECK_EQ(zero.stats().misses, std::size_t{1});
    CHECK_EQ(zero.stats().evictions, std::size_t{0});

    LruCache<int, int> one(1);
    one.put(1, 10);
    one.put(2, 20);
    CHECK(!one.contains(1));
    CHECK(one.contains(2));
    CHECK_EQ(one.size(), std::size_t{1});
    CHECK_EQ(one.stats().evictions, std::size_t{1});
    one.put(2, 25);
    REQUIRE(one.get(2) != nullptr);
    CHECK_EQ(*one.get(2), 25);
    CHECK_EQ(one.stats().evictions, std::size_t{1});
    CHECK(one.erase(2));
    CHECK(one.keys_mru_to_lru().empty());
}

TEST(lru_erase_head_middle_tail) {
    LruCache<int, std::string> c(5);
    for (int i = 1; i <= 5; i++) {
        c.put(i, "v" + std::to_string(i));
    }
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{5, 4, 3, 2, 1}));

    CHECK(c.erase(5));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 3, 2, 1}));
    CHECK(c.erase(3));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2, 1}));
    CHECK(c.erase(1));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2}));
    CHECK(!c.erase(3));
    CHECK_EQ(c.size(), std::size_t{2});
    CHECK_EQ(c.stats().evictions, std::size_t{0});

    c.put(6, "v6");
    c.put(7, "v7");
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{7, 6, 4, 2}));
    CHECK(c.erase(2));
    CHECK(c.erase(7));
    CHECK(c.erase(4));
    CHECK(c.erase(6));
    CHECK(c.keys_mru_to_lru().empty());
    CHECK_EQ(c.size(), std::size_t{0});

    c.put(8, "v8");
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{8}));
}

TEST(lru_stats_and_clear) {
    LruCache<std::string, int> c(2);
    CHECK(c.get("x") == nullptr);
    c.put("x", 1);
    c.put("y", 2);
    CHECK(c.get("x") != nullptr);
    CHECK(c.get("x") != nullptr);
    CHECK(c.get("z") == nullptr);
    c.put("z", 3);
    c.put("w", 4);
    CHECK(c.contains("w"));
    CHECK(c.contains("z"));
    CHECK(!c.contains("x"));

    CHECK_EQ(c.stats().hits, std::size_t{2});
    CHECK_EQ(c.stats().misses, std::size_t{2});
    CHECK_EQ(c.stats().evictions, std::size_t{2});

    c.clear();
    CHECK_EQ(c.size(), std::size_t{0});
    CHECK(c.keys_mru_to_lru().empty());
    CHECK_EQ(c.stats().hits, std::size_t{2});
    c.put("a", 1);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"a"}));
}

TEST(bst_remove_leaf_and_one_child) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80}) {
        REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    }
    REQUIRE(t.remove(20));
    CHECK(t.find(20) == nullptr);
    CHECK_EQ(t.size(), std::size_t{6});

    REQUIRE(t.remove(30));
    CHECK(t.find(30) == nullptr);
    REQUIRE(t.find(40) != nullptr);
    CHECK_EQ(t.find(40)->text, std::string("m40"));

    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{40, 50, 60, 70, 80}));
    CHECK_EQ(t.height(), std::size_t{3});
    CHECK(!t.remove(30));
    CHECK_EQ(t.size(), std::size_t{5});
}

TEST(bst_remove_root_until_empty) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) {
        REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    }
    REQUIRE(t.remove(50));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 60, 70, 80}));

    REQUIRE(t.remove(60));
    REQUIRE(t.remove(70));
    REQUIRE(t.remove(80));
    CHECK_EQ(t.height(), std::size_t{1});
    REQUIRE(t.remove(30));
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK_EQ(t.height(), std::size_t{0});
    CHECK(!t.remove(30));

    CHECK(t.insert(MemoryRecord{5, "again"}));
    CHECK_EQ(t.size(), std::size_t{1});
}

TEST(bst_duplicate_rejected_and_in_order_sorted) {
    MemoryIndex t;
    for (std::uint64_t id : {42, 7, 99, 15, 63, 1, 88}) {
        REQUIRE(t.insert(MemoryRecord{id, "first"}));
    }
    CHECK(!t.insert(MemoryRecord{15, "second"}));
    CHECK_EQ(t.size(), std::size_t{7});
    REQUIRE(t.find(15) != nullptr);
    CHECK_EQ(t.find(15)->text, std::string("first"));
    CHECK(t.find(1000) == nullptr);

    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{1, 7, 15, 42, 63, 88, 99}));

    t.clear();
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK(t.find(42) == nullptr);
}

TEST(bst_height_hand_drawn) {
    MemoryIndex t;
    CHECK_EQ(t.height(), std::size_t{0});
    t.insert(MemoryRecord{50, ""});
    CHECK_EQ(t.height(), std::size_t{1});
    for (std::uint64_t id : {30, 70, 20, 10}) {
        t.insert(MemoryRecord{id, ""});
    }
    CHECK_EQ(t.height(), std::size_t{4});
    t.insert(MemoryRecord{25, ""});
    CHECK_EQ(t.height(), std::size_t{4});
    t.remove(10);
    CHECK_EQ(t.height(), std::size_t{4});
    t.remove(20);
    CHECK_EQ(t.height(), std::size_t{3});
}

TEST(bst_height_sequential_vs_shuffled) {
    MemoryIndex sequential;
    for (std::uint64_t i = 1; i <= 1000; i++) {
        sequential.insert(MemoryRecord{i, "m"});
    }

    std::vector<std::uint64_t> ids;
    for (std::uint64_t i = 1; i <= 1000; i++) {
        ids.push_back(i);
    }
    std::mt19937 rng(309);
    std::shuffle(ids.begin(), ids.end(), rng);
    MemoryIndex shuffled;
    for (std::size_t i = 0; i < ids.size(); i++) {
        shuffled.insert(MemoryRecord{ids[i], "m"});
    }

    CHECK_EQ(sequential.size(), std::size_t{1000});
    CHECK_EQ(shuffled.size(), std::size_t{1000});
    CHECK_EQ(sequential.height(), std::size_t{1000});
    CHECK(shuffled.height() < 50);
    std::cout << "    height after ids 1..1000 in order: " << sequential.height() << std::endl;
    std::cout << "    height after ids 1..1000 shuffled: " << shuffled.height() << std::endl;
}

TEST(bst_memory_store_recall_newer_wins_ties) {
    MemoryStore store;
    std::uint64_t a = store.remember("Project demo is on Friday");
    std::uint64_t b = store.remember("Buy milk");
    std::uint64_t c = store.remember("The demo needs a laptop");
    CHECK_EQ(store.size(), std::size_t{3});

    std::vector<MemoryRecord> got = store.recall("demo", 2);
    REQUIRE(got.size() == 2);
    CHECK_EQ(got[0].id, c);
    CHECK_EQ(got[1].id, a);

    CHECK(store.forget(b));
    CHECK(!store.forget(b));
    std::vector<MemoryRecord> all = store.list();
    REQUIRE(all.size() == 2);
    CHECK_EQ(all[0].id, a);
    CHECK_EQ(all[1].id, c);
}

TEST(ctx_protected_items_survive_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 30, false},
        {Role::User, 10, true},
        {Role::Tool, 10, false},
        {Role::Assistant, 10, false},
        {Role::User, 10, false},
        {Role::Tool, 10, false},
        {Role::Assistant, 10, false}};
    ContextPlan p = select_context(items, 20, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 5, 6}));
    CHECK_EQ(p.total_tokens, std::size_t{60});
    CHECK(p.over_budget);
}

TEST(ctx_tools_first_then_oldest) {
    std::vector<ContextItem> items{
        {Role::User, 10, false},
        {Role::Assistant, 10, false},
        {Role::Tool, 10, false},
        {Role::User, 10, false},
        {Role::Assistant, 10, false},
        {Role::Tool, 10, false},
        {Role::User, 10, false}};

    ContextPlan p = select_context(items, 50, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 3, 4, 6}));
    CHECK(!p.over_budget);

    p = select_context(items, 40, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 3, 4, 6}));

    p = select_context(items, 20, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{3, 6}));
    CHECK_EQ(p.total_tokens, std::size_t{20});
    CHECK(!p.over_budget);
}

TEST(ctx_fits_and_edge_cases) {
    std::vector<ContextItem> items{
        {Role::User, 10, false},
        {Role::Tool, 10, false},
        {Role::Assistant, 10, false}};

    ContextPlan p = select_context(items, 30, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 2}));
    CHECK_EQ(p.total_tokens, std::size_t{30});
    CHECK(!p.over_budget);

    p = select_context(items, 0, 10);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 2}));
    CHECK(p.over_budget);

    p = select_context(items, 15, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0}));
    CHECK_EQ(p.total_tokens, std::size_t{10});
    CHECK(!p.over_budget);

    std::vector<ContextItem> none;
    p = select_context(none, 5, 4);
    CHECK(p.keep.empty());
    CHECK_EQ(p.total_tokens, std::size_t{0});
    CHECK(!p.over_budget);
}

TEST(pol_allowlist_and_confirm) {
    AllowlistPolicy allow({"ls", "git"});
    CommandRequest req;
    req.program = "ls";
    Decision d = allow.evaluate(req);
    CHECK(d.kind == Decision::Kind::Allow);
    CHECK_EQ(d.policy, std::string("allowlist"));
    CHECK(!d.reason.empty());

    req.program = "rm";
    d = allow.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK(!d.reason.empty());
    req.program = "lsx";
    CHECK(allow.evaluate(req).kind == Decision::Kind::Deny);

    ConfirmPolicy confirm({"git", "make"});
    req.program = "git";
    d = confirm.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("confirm"));
    req.program = "ls";
    CHECK(confirm.evaluate(req).kind == Decision::Kind::Allow);
}

TEST(pol_argument_patterns) {
    ArgumentPatternPolicy p({";", "rm -rf", ""});
    CommandRequest req;
    req.program = "cat";
    req.args = {"notes.txt;", "rm", "x"};
    Decision d = p.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("patterns"));

    req.program = "rm";
    req.args = {"-rf", "/"};
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);

    req.program = "ls";
    req.args = {"-l"};
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "rm";
    req.args = {"-r", "build"};
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);
}

TEST(pol_rate_limit_zero_and_bounded_memory) {
    ManualClock clock(0);
    CommandRequest req;
    req.program = "ls";

    RateLimitPolicy none(0, 10.0, clock);
    CHECK(none.evaluate(req).kind == Decision::Kind::Deny);
    CHECK_EQ(none.tracked(), std::size_t{0});

    RateLimitPolicy p(3, 5.0, clock);
    std::string pattern;
    for (int i = 0; i < 20; i++) {
        Decision d = p.evaluate(req);
        if (d.kind == Decision::Kind::Allow) {
            pattern += "A";
        } else {
            pattern += "D";
            CHECK_EQ(d.policy, std::string("ratelimit"));
        }
        CHECK(p.tracked() <= 3u);
        clock.advance(1);
    }
    CHECK_EQ(pattern, std::string("AAADDAAADDAAADDAAADD"));
}

TEST(pol_chain_empty_and_precedence) {
    CommandRequest req;
    req.program = "ls";

    PolicyChain empty;
    Decision d = empty.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("chain"));
    CHECK(!empty.add(nullptr));
    CHECK_EQ(empty.size(), std::size_t{0});

    PolicyChain chain;
    chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "a"));
    chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "b"));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Allow);
    CHECK_EQ(d.policy, std::string("chain"));
    CHECK(!d.reason.empty());

    chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Ask, "q"));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("q"));

    chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Deny, "d"));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("d"));
    CHECK_EQ(chain.size(), std::size_t{4});
}

TEST(pol_nested_chain_keeps_leaf_name) {
    auto inner = std::make_unique<PolicyChain>();
    inner->add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls"}));
    inner->add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"ls"}));

    auto last = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "last");
    FixedPolicy* lastPtr = last.get();

    PolicyChain outer;
    outer.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "first"));
    outer.add(std::move(inner));
    outer.add(std::move(last));

    CommandRequest req;
    req.program = "rm";
    Decision d = outer.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("allowlist"));
    CHECK_EQ(lastPtr->calls, 0);

    req.program = "ls";
    d = outer.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("confirm"));
    CHECK_EQ(lastPtr->calls, 1);
}

TEST(pol_default_chain_from_main) {
    ManualClock clock(0);
    PolicyChain chain;
    chain.add(std::make_unique<ArgumentPatternPolicy>(
        std::vector<std::string>{";", "|", "&", "`", "$(", ">", "<", "rm -rf", "sudo"}));
    chain.add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{
        "ls", "cat", "echo", "grep", "wc", "head", "tail", "git", "make", "g++", "python3"}));
    chain.add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"git", "make", "g++", "python3"}));
    chain.add(std::make_unique<RateLimitPolicy>(5, 60.0, clock));

    CommandRequest req;
    req.program = "ls";
    req.args = {"-l"};
    CHECK(chain.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "rm";
    req.args = {"-r", "build"};
    CHECK_EQ(chain.evaluate(req).policy, std::string("allowlist"));

    req.program = "cat";
    req.args = {"a.txt", "|", "sh"};
    CHECK_EQ(chain.evaluate(req).policy, std::string("patterns"));

    req.program = "git";
    req.args = {"status"};
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("confirm"));

    req.program = "echo";
    req.args = {"hi"};
    CHECK(chain.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(chain.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(chain.evaluate(req).kind == Decision::Kind::Allow);
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("ratelimit"));
}

TEST(graph_chain_and_basic_operations) {
    DepGraph g;
    CHECK(g.add_node("a"));
    CHECK(g.add_node("b"));
    CHECK(g.add_node("c"));
    CHECK(!g.add_node("a"));
    CHECK_EQ(g.node_count(), std::size_t{3});
    CHECK(g.add_edge("a", "b"));
    CHECK(g.add_edge("b", "c"));
    CHECK(!g.add_edge("a", "b"));
    CHECK(!g.add_edge("nope", "a"));
    CHECK(g.has_node("c"));
    CHECK(!g.has_node("nope"));
    CHECK_EQ(g.requirements("a"), (std::vector<std::string>{"b"}));
    CHECK(g.requirements("nope").empty());

    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"c", "b", "a"}));
    REQUIRE(g.order_from("c", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"c"}));

    CHECK(!g.order_from("zzz", &order, &error));
    CHECK_EQ(error, std::string("unknown: zzz"));
}

TEST(graph_diamond_each_skill_once) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d", "e"}) {
        g.add_node(n);
    }
    g.add_edge("a", "b");
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");
    g.add_edge("d", "e");
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"e", "d", "b", "c", "a"}));
}

TEST(graph_self_loop_and_cycles) {
    std::vector<std::string> order;
    std::string error;

    DepGraph self;
    self.add_node("a");
    self.add_edge("a", "a");
    CHECK(!self.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> a"));

    DepGraph three;
    for (const char* n : {"x", "y", "z"}) {
        three.add_node(n);
    }
    three.add_edge("x", "y");
    three.add_edge("y", "z");
    three.add_edge("z", "x");
    CHECK(!three.order_from("x", &order, &error));
    CHECK_EQ(error, std::string("cycle: x -> y -> z -> x"));

    DepGraph notRoot;
    for (const char* n : {"p", "q", "r"}) {
        notRoot.add_node(n);
    }
    notRoot.add_edge("p", "q");
    notRoot.add_edge("q", "r");
    notRoot.add_edge("r", "q");
    CHECK(!notRoot.order_from("p", &order, &error));
    CHECK_EQ(error, std::string("cycle: q -> r -> q"));
}

TEST(graph_missing_requirement) {
    DepGraph g;
    g.add_node("a");
    g.add_node("b");
    CHECK(g.add_edge("a", "b"));
    CHECK(g.add_edge("b", "gone"));
    std::vector<std::string> order;
    std::string error;
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("missing: gone (required by b)"));
}

TEST(graph_dependents_order) {
    DepGraph g;
    for (const char* n : {"csv-report", "number-format", "read-csv", "summary", "table-format"}) {
        g.add_node(n);
    }
    g.add_edge("table-format", "number-format");
    g.add_edge("csv-report", "read-csv");
    g.add_edge("csv-report", "table-format");
    g.add_edge("csv-report", "number-format");
    g.add_edge("summary", "csv-report");
    g.add_edge("summary", "ghost");

    CHECK_EQ(g.dependents("number-format"),
             (std::vector<std::string>{"csv-report", "table-format", "summary"}));
    CHECK_EQ(g.dependents("read-csv"), (std::vector<std::string>{"csv-report", "summary"}));
    CHECK(g.dependents("summary").empty());
    CHECK_EQ(g.dependents("ghost"), (std::vector<std::string>{"summary"}));
    CHECK(g.dependents("nothing").empty());

    DepGraph loop;
    loop.add_node("a");
    loop.add_node("b");
    loop.add_edge("a", "b");
    loop.add_edge("b", "a");
    CHECK_EQ(loop.dependents("a"), (std::vector<std::string>{"b"}));
}

TEST(index_postings_once_per_document) {
    SkillIndex ix;
    ix.add(0, "Read the CSV file, read it twice");
    ix.add(1, "csv csv csv");
    REQUIRE(ix.postings("read") != nullptr);
    CHECK_EQ(*ix.postings("read"), (std::vector<std::size_t>{0}));
    REQUIRE(ix.postings("csv") != nullptr);
    CHECK_EQ(*ix.postings("csv"), (std::vector<std::size_t>{0, 1}));
    CHECK(ix.postings("missing") == nullptr);
    CHECK_EQ(ix.word_count(), std::size_t{6});
}

TEST(index_empty_cases_and_repeated_words) {
    SkillIndex empty;
    CHECK(empty.search("anything", 5).empty());
    CHECK_EQ(empty.word_count(), std::size_t{0});

    SkillIndex ix;
    ix.add(0, "alpha beta");
    ix.add(1, "beta gamma");
    ix.add(2, "gamma");
    CHECK(ix.search("", 5).empty());
    CHECK(ix.search("delta", 5).empty());
    CHECK(ix.search("beta", 0).empty());
    CHECK_EQ(ix.search("beta beta beta gamma", 5), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("GAMMA", 5), (std::vector<std::size_t>{1, 2}));
}

TEST(index_timing_vs_linear_search) {
    std::mt19937 rng(309);
    std::vector<int> sizes{100, 1000, 5000};
    for (std::size_t s = 0; s < sizes.size(); s++) {
        int n = sizes[s];
        std::vector<std::string> docs;
        SkillIndex ix;
        for (int i = 0; i < n; i++) {
            std::string text;
            for (int w = 0; w < 8; w++) {
                text += "word" + std::to_string(rng() % 500) + " ";
            }
            docs.push_back(text);
            ix.add(static_cast<std::size_t>(i), text);
        }

        std::vector<std::string> queries;
        for (int q = 0; q < 20; q++) {
            queries.push_back("word" + std::to_string(rng() % 500) + " word" + std::to_string(rng() % 500));
        }

        std::vector<std::vector<std::size_t>> fromIndex;
        auto t1 = std::chrono::steady_clock::now();
        for (std::size_t q = 0; q < queries.size(); q++) {
            fromIndex.push_back(ix.search(queries[q], 5));
        }
        auto t2 = std::chrono::steady_clock::now();
        std::vector<std::vector<std::size_t>> fromLinear;
        for (std::size_t q = 0; q < queries.size(); q++) {
            fromLinear.push_back(linear_search(docs, queries[q], 5));
        }
        auto t3 = std::chrono::steady_clock::now();

        CHECK(fromIndex == fromLinear);

        double indexMs = std::chrono::duration<double, std::milli>(t2 - t1).count() / queries.size();
        double linearMs = std::chrono::duration<double, std::milli>(t3 - t2).count() / queries.size();
        std::cout << "    " << n << " docs: index " << indexMs << " ms/query, linear "
                  << linearMs << " ms/query" << std::endl;
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
