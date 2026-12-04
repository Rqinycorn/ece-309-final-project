#include "skills/dep_graph.h"

#include <algorithm>
#include <queue>
#include <utility>

bool DepGraph::add_node(const std::string& name) {
    if (requires_.count(name) > 0) {
        return false;
    }
    requires_[name] = std::vector<std::string>();
    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    if (requires_.count(from) == 0) {
        return false;
    }
    std::vector<std::string>& list = requires_[from];
    for (std::size_t i = 0; i < list.size(); i++) {
        if (list[i] == to) {
            return false;
        }
    }
    list.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.count(name) > 0;
}

std::size_t DepGraph::node_count() const noexcept {
    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    static const std::vector<std::string> kNone;
    auto it = requires_.find(name);
    if (it == requires_.end()) {
        return kNone;
    }
    return it->second;
}

bool DepGraph::dfs(const std::string& node, std::unordered_map<std::string, int>& color,
                   std::vector<std::string>& path, std::vector<std::string>* out,
                   std::string* error) const {
    color[node] = 1;
    path.push_back(node);

    const std::vector<std::string>& reqs = requirements(node);
    for (std::size_t i = 0; i < reqs.size(); i++) {
        std::string next = reqs[i];
        if (!has_node(next)) {
            *error = "missing: " + next + " (required by " + node + ")";
            return false;
        }
        if (color[next] == 1) {
            std::size_t start = 0;
            for (std::size_t j = 0; j < path.size(); j++) {
                if (path[j] == next) {
                    start = j;
                    break;
                }
            }
            std::string msg = "cycle: ";
            for (std::size_t j = start; j < path.size(); j++) {
                msg += path[j] + " -> ";
            }
            msg += next;
            *error = msg;
            return false;
        }
        if (color[next] == 0) {
            if (!dfs(next, color, path, out, error)) {
                return false;
            }
        }
    }

    color[node] = 2;
    path.pop_back();
    out->push_back(node);
    return true;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }
    out->clear();
    std::unordered_map<std::string, int> color;
    std::vector<std::string> path;
    return dfs(root, color, path, out, error);
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    std::unordered_map<std::string, int> dist;
    std::queue<std::string> q;
    std::vector<std::pair<int, std::string>> found;

    dist[name] = 0;
    q.push(name);
    while (!q.empty()) {
        std::string cur = q.front();
        q.pop();
        auto it = required_by_.find(cur);
        if (it == required_by_.end()) {
            continue;
        }
        const std::vector<std::string>& users = it->second;
        for (std::size_t i = 0; i < users.size(); i++) {
            if (dist.count(users[i]) == 0) {
                dist[users[i]] = dist[cur] + 1;
                found.push_back(std::make_pair(dist[users[i]], users[i]));
                q.push(users[i]);
            }
        }
    }

    std::sort(found.begin(), found.end());
    std::vector<std::string> result;
    for (std::size_t i = 0; i < found.size(); i++) {
        result.push_back(found[i].second);
    }
    return result;
}
