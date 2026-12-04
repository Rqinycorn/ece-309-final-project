#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap {
public:
    explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

    void push(T value) {
        data_.push_back(std::move(value));
        sift_up(data_.size() - 1);
    }

    const T& top() const {
        if (data_.empty()) {
            throw std::out_of_range("heap is empty");
        }
        return data_[0];
    }

    T pop() {
        if (data_.empty()) {
            throw std::out_of_range("heap is empty");
        }
        T result = std::move(data_[0]);
        if (data_.size() == 1) {
            data_.pop_back();
            return result;
        }
        data_[0] = std::move(data_[data_.size() - 1]);
        data_.pop_back();
        sift_down(0);
        return result;
    }

    std::size_t size() const noexcept { return data_.size(); }
    bool        empty() const noexcept { return data_.empty(); }
    void        clear() noexcept { data_.clear(); }

private:
    void sift_up(std::size_t i) {
        while (i > 0) {
            std::size_t parent = (i - 1) / 2;
            if (less_(data_[i], data_[parent])) {
                std::swap(data_[i], data_[parent]);
                i = parent;
            } else {
                break;
            }
        }
    }

    void sift_down(std::size_t i) {
        while (true) {
            std::size_t left = 2 * i + 1;
            std::size_t right = 2 * i + 2;
            std::size_t smallest = i;
            if (left < data_.size() && less_(data_[left], data_[smallest])) {
                smallest = left;
            }
            if (right < data_.size() && less_(data_[right], data_[smallest])) {
                smallest = right;
            }
            if (smallest == i) {
                break;
            }
            std::swap(data_[i], data_[smallest]);
            i = smallest;
        }
    }

    std::vector<T> data_;
    Less           less_;
};

template <typename T, typename Less = std::less<T>>
std::vector<T> top_k(const std::vector<T>& items, std::size_t k, Less less = Less()) {
    std::vector<T> result;
    if (k == 0 || items.empty()) {
        return result;
    }
    MinHeap<T, Less> heap(less);
    for (std::size_t i = 0; i < items.size(); i++) {
        if (heap.size() < k) {
            heap.push(items[i]);
        } else if (less(heap.top(), items[i])) {
            heap.pop();
            heap.push(items[i]);
        }
    }
    while (!heap.empty()) {
        result.push_back(heap.pop());
    }
    std::reverse(result.begin(), result.end());
    return result;
}
