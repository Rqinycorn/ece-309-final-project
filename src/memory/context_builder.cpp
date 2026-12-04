#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    ContextPlan plan;
    std::size_t n = items.size();
    std::size_t total = 0;
    for (std::size_t i = 0; i < n; i++) {
        total += items[i].tokens;
    }

    std::vector<bool> keep(n, true);

    if (total > budget) {
        std::size_t firstRecent = 0;
        if (keep_recent < n) {
            firstRecent = n - keep_recent;
        }

        MinHeap<std::pair<int, std::size_t>> heap;
        for (std::size_t i = 0; i < firstRecent; i++) {
            if (items[i].role == Role::System || items[i].pinned) {
                continue;
            }
            heap.push(std::make_pair(drop_rank(items[i].role), i));
        }

        while (total > budget && !heap.empty()) {
            std::pair<int, std::size_t> next = heap.pop();
            keep[next.second] = false;
            total -= items[next.second].tokens;
        }
    }

    for (std::size_t i = 0; i < n; i++) {
        if (keep[i]) {
            plan.keep.push_back(i);
        }
    }
    plan.total_tokens = total;
    plan.over_budget = total > budget;
    return plan;
}
