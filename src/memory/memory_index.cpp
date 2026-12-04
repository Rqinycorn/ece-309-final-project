#include "memory/memory_index.h"

MemoryIndex::~MemoryIndex() {
    destroy(root_);
}

void MemoryIndex::destroy(Node* n) {
    if (n == nullptr) {
        return;
    }
    destroy(n->left);
    destroy(n->right);
    delete n;
}

bool MemoryIndex::insert(MemoryRecord rec) {
    if (root_ == nullptr) {
        root_ = new Node;
        root_->rec = rec;
        count_++;
        return true;
    }
    Node* cur = root_;
    while (true) {
        if (rec.id == cur->rec.id) {
            return false;
        }
        if (rec.id < cur->rec.id) {
            if (cur->left == nullptr) {
                cur->left = new Node;
                cur->left->rec = rec;
                count_++;
                return true;
            }
            cur = cur->left;
        } else {
            if (cur->right == nullptr) {
                cur->right = new Node;
                cur->right->rec = rec;
                count_++;
                return true;
            }
            cur = cur->right;
        }
    }
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    Node* cur = root_;
    while (cur != nullptr) {
        if (id == cur->rec.id) {
            return &cur->rec;
        }
        if (id < cur->rec.id) {
            cur = cur->left;
        } else {
            cur = cur->right;
        }
    }
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    Node* parent = nullptr;
    Node* cur = root_;
    while (cur != nullptr && cur->rec.id != id) {
        parent = cur;
        if (id < cur->rec.id) {
            cur = cur->left;
        } else {
            cur = cur->right;
        }
    }
    if (cur == nullptr) {
        return false;
    }

    if (cur->left == nullptr && cur->right == nullptr) {
        if (parent == nullptr) {
            root_ = nullptr;
        } else if (parent->left == cur) {
            parent->left = nullptr;
        } else {
            parent->right = nullptr;
        }
        delete cur;
    } else if (cur->left == nullptr || cur->right == nullptr) {
        Node* child = cur->left;
        if (child == nullptr) {
            child = cur->right;
        }
        if (parent == nullptr) {
            root_ = child;
        } else if (parent->left == cur) {
            parent->left = child;
        } else {
            parent->right = child;
        }
        delete cur;
    } else {
        Node* succParent = cur;
        Node* succ = cur->right;
        while (succ->left != nullptr) {
            succParent = succ;
            succ = succ->left;
        }
        cur->rec = succ->rec;
        if (succParent == cur) {
            succParent->right = succ->right;
        } else {
            succParent->left = succ->right;
        }
        delete succ;
    }
    count_--;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height_of(const Node* n) {
    if (n == nullptr) {
        return 0;
    }
    std::size_t left = height_of(n->left);
    std::size_t right = height_of(n->right);
    if (left > right) {
        return left + 1;
    }
    return right + 1;
}

std::size_t MemoryIndex::height() const {
    return height_of(root_);
}

void MemoryIndex::in_order(const Node* n, const std::function<void(const MemoryRecord&)>& fn) {
    if (n == nullptr) {
        return;
    }
    in_order(n->left, fn);
    fn(n->rec);
    in_order(n->right, fn);
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    in_order(root_, fn);
}

void MemoryIndex::clear() {
    destroy(root_);
    root_ = nullptr;
    count_ = 0;
}
