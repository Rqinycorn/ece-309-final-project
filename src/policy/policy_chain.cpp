#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {
    if (child == nullptr) {
        return false;
    }
    children_.push_back(std::move(child));
    return true;
}

std::size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req) {
    if (children_.empty()) {
        return Decision::deny("the chain has no policies", name());
    }
    bool foundAsk = false;
    Decision firstAsk;
    for (std::size_t i = 0; i < children_.size(); i++) {
        Decision d = children_[i]->evaluate(req);
        if (d.kind == Decision::Kind::Deny) {
            return d;
        }
        if (d.kind == Decision::Kind::Ask && !foundAsk) {
            firstAsk = d;
            foundAsk = true;
        }
    }
    if (foundAsk) {
        return firstAsk;
    }
    return Decision::allow("every policy allowed it", name());
}
