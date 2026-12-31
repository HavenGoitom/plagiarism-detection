#pragma once

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace scpde {

// idf(h) = ln((N + 1) / (df(h) + 1)) + 1
double idfWeight(int documentFrequency, int documentCount);

struct SimilarityScore {
  double weightedJaccard = 0;
  double unweightedJaccard = 0;
  int sharedFingerprints = 0;
  std::vector<std::uint64_t> sharedHashes;
};

// Weighted Jaccard over fingerprint sets. Rare fingerprints contribute more
// than fingerprints that appear in many submissions.
SimilarityScore weightedJaccard(
    const std::unordered_set<std::uint64_t>& left,
    const std::unordered_set<std::uint64_t>& right,
    const std::unordered_map<std::uint64_t, int>& documentFrequency,
    int documentCount);

}  // namespace scpde
