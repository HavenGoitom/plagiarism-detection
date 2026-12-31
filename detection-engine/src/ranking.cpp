#include "ranking.hpp"

namespace scpde {

std::vector<std::size_t> rankDescending(const std::vector<RankKey>& keys) {
  struct Item {
    RankKey key;
    std::size_t index;
  };
  auto lowerPriority = [](const Item& left, const Item& right) {
    if (left.key.score != right.key.score) return left.key.score < right.key.score;
    if (left.key.tieBreaker != right.key.tieBreaker) {
      return left.key.tieBreaker < right.key.tieBreaker;
    }
    return left.index > right.index;
  };
  BinaryHeap<Item, decltype(lowerPriority)> heap(lowerPriority);
  for (std::size_t i = 0; i < keys.size(); ++i) heap.push(Item{keys[i], i});

  std::vector<std::size_t> order;
  order.reserve(keys.size());
  while (!heap.empty()) order.push_back(heap.pop().index);
  return order;
}

}  // namespace scpde
