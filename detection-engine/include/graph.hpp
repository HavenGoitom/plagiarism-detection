#pragma once

#include <string>
#include <vector>

namespace scpde {

// Undirected graph stored as an adjacency list.
class Graph {
 public:
  explicit Graph(int vertexCount);

  int vertexCount() const;
  void addUndirectedEdge(int left, int right);
  const std::vector<std::vector<int>>& adjacency() const;

  std::vector<std::vector<int>> bfsComponents() const;
  std::vector<std::vector<int>> dfsComponents() const;

 private:
  std::vector<std::vector<int>> adjacency_;
};

bool samePartition(std::vector<std::vector<int>> left,
                   std::vector<std::vector<int>> right);

}  // namespace scpde
