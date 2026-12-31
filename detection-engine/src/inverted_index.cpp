#include "inverted_index.hpp"

#include <set>
#include <utility>

namespace scpde {

InvertedIndex buildInvertedIndex(
    const std::vector<std::unordered_set<std::uint64_t>>& documentHashes) {
  InvertedIndex index;
  const int documentCount = static_cast<int>(documentHashes.size());
  for (int doc = 0; doc < documentCount; ++doc) {
    for (const std::uint64_t hash : documentHashes[static_cast<std::size_t>(doc)]) {
      index.docsByHash[hash].push_back(doc);
      index.documentFrequency[hash] += 1;
    }
  }

  std::set<std::pair<int, int>> uniquePairs;
  for (const auto& entry : index.docsByHash) {
    const std::vector<int>& docs = entry.second;
    for (std::size_t i = 0; i < docs.size(); ++i) {
      for (std::size_t j = i + 1; j < docs.size(); ++j) {
        int left = docs[i];
        int right = docs[j];
        if (left == right) continue;
        if (left > right) std::swap(left, right);
        uniquePairs.insert({left, right});
      }
    }
  }
  index.candidates.assign(uniquePairs.begin(), uniquePairs.end());
  return index;
}

}  // namespace scpde
