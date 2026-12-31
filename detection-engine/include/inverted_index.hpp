#pragma once

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace scpde {

struct InvertedIndex {
  std::unordered_map<std::uint64_t, std::vector<int>> docsByHash;
  std::unordered_map<std::uint64_t, int> documentFrequency;
  std::vector<std::pair<int, int>> candidates;
};

// Builds a hash -> document postings list and the unique document pairs that
// share at least one fingerprint. Pairs are ordered (smaller index, larger index).
InvertedIndex buildInvertedIndex(
    const std::vector<std::unordered_set<std::uint64_t>>& documentHashes);

}  // namespace scpde
