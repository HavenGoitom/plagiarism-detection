#include "graph.hpp"

#include <algorithm>
#include <queue>
#include <stdexcept>

namespace scpde {

Graph::Graph(int vertexCount) {
  if (vertexCount < 0) throw std::invalid_argument("vertex count must be non-negative");
  adjacency_.assign(static_cast<std::size_t>(vertexCount), {});
}

int Graph::vertexCount() const { return static_cast<int>(adjacency_.size()); }

void Graph::addUndirectedEdge(int left, int right) {
  if (left == right) return;
  if (left < 0 || right < 0 || left >= vertexCount() || right >= vertexCount()) {
    throw std::out_of_range("edge vertex out of range");
  }
  adjacency_[static_cast<std::size_t>(left)].push_back(right);
  adjacency_[static_cast<std::size_t>(right)].push_back(left);
}

const std::vector<std::vector<int>>& Graph::adjacency() const { return adjacency_; }

std::vector<std::vector<int>> Graph::bfsComponents() const {
  const int n = vertexCount();
  std::vector<char> seen(static_cast<std::size_t>(n), 0);
  std::vector<std::vector<int>> components;
  for (int start = 0; start < n; ++start) {
    if (seen[static_cast<std::size_t>(start)]) continue;
    std::queue<int> pending;
    pending.push(start);
    seen[static_cast<std::size_t>(start)] = 1;
    std::vector<int> component;
    while (!pending.empty()) {
      const int current = pending.front();
      pending.pop();
      component.push_back(current);
      for (const int next : adjacency_[static_cast<std::size_t>(current)]) {
        if (seen[static_cast<std::size_t>(next)]) continue;
        seen[static_cast<std::size_t>(next)] = 1;
        pending.push(next);
      }
    }
    components.push_back(std::move(component));
  }
  return components;
}

std::vector<std::vector<int>> Graph::dfsComponents() const {
  const int n = vertexCount();
  std::vector<char> seen(static_cast<std::size_t>(n), 0);
  std::vector<std::vector<int>> components;

  for (int start = 0; start < n; ++start) {
    if (seen[static_cast<std::size_t>(start)]) continue;
    std::vector<int> component;
    std::vector<int> stack;
    stack.push_back(start);
    seen[static_cast<std::size_t>(start)] = 1;
    while (!stack.empty()) {
      const int current = stack.back();
      stack.pop_back();
      component.push_back(current);
      const auto& neighbors = adjacency_[static_cast<std::size_t>(current)];
      for (auto it = neighbors.rbegin(); it != neighbors.rend(); ++it) {
        if (seen[static_cast<std::size_t>(*it)]) continue;
        seen[static_cast<std::size_t>(*it)] = 1;
        stack.push_back(*it);
      }
    }
    components.push_back(std::move(component));
  }
  return components;
}

bool samePartition(std::vector<std::vector<int>> left, std::vector<std::vector<int>> right) {
  auto normalize = [](std::vector<std::vector<int>>& components) {
    for (auto& component : components) std::sort(component.begin(), component.end());
    std::sort(components.begin(), components.end());
  };
  normalize(left);
  normalize(right);
  return left == right;
}

}  // namespace scpde
