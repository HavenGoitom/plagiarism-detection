#pragma once

#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace scpde {

// Binary max-heap. `less` reports which item has lower priority.
template <typename T, typename Less>
class BinaryHeap {
 public:
  explicit BinaryHeap(Less less = Less()) : less_(std::move(less)) {}

  bool empty() const { return data_.empty(); }
  std::size_t size() const { return data_.size(); }

  const T& top() const {
    if (data_.empty()) {
      throw std::runtime_error("heap is empty");
    }
    return data_.front();
  }

  void push(T value) {
    data_.push_back(std::move(value));
    siftUp(data_.size() - 1);
  }

  T pop() {
    if (data_.empty()) {
      throw std::runtime_error("heap is empty");
    }
    T out = std::move(data_.front());
    data_.front() = std::move(data_.back());
    data_.pop_back();
    if (!data_.empty()) {
      siftDown(0);
    }
    return out;
  }

 private:
  std::vector<T> data_;
  Less less_;

  void siftUp(std::size_t index) {
    while (index > 0) {
      const std::size_t parent = (index - 1) / 2;
      if (!less_(data_[parent], data_[index])) {
        break;
      }
      std::swap(data_[parent], data_[index]);
      index = parent;
    }
  }

  void siftDown(std::size_t index) {
    for (;;) {
      const std::size_t left = index * 2 + 1;
      const std::size_t right = left + 1;
      std::size_t best = index;
      if (left < data_.size() && less_(data_[best], data_[left])) {
        best = left;
      }
      if (right < data_.size() && less_(data_[best], data_[right])) {
        best = right;
      }
      if (best == index) {
        break;
      }
      std::swap(data_[index], data_[best]);
      index = best;
    }
  }
};

struct RankKey {
  double score = 0;
  int tieBreaker = 0;
};

// Returns indexes from highest score to lowest. Equal scores use tieBreaker,
// then the smaller index, so the order is stable.
std::vector<std::size_t> rankDescending(const std::vector<RankKey>& keys);

}  // namespace scpde
