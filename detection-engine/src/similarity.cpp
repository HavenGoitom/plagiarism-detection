#include "similarity.hpp"

#include <algorithm>
#include <cmath>

namespace scpde {

double idfWeight(int documentFrequency, int documentCount) {
  if (documentCount < 1) return 1.0;
  if (documentFrequency < 0) documentFrequency = 0;
  return std::log((documentCount + 1.0) / (documentFrequency + 1.0)) + 1.0;
}

SimilarityScore weightedJaccard(
    const std::unordered_set<std::uint64_t>& left,
    const std::unordered_set<std::uint64_t>& right,
    const std::unordered_map<std::uint64_t, int>& documentFrequency,
    int documentCount) {
  SimilarityScore score;
  if (left.empty() && right.empty()) return score;

  double intersection = 0;
  double uni = 0;
  for (const std::uint64_t hash : left) {
    int frequency = 0;
    const auto it = documentFrequency.find(hash);
    if (it != documentFrequency.end()) frequency = it->second;
    const double weight = idfWeight(frequency, documentCount);
    uni += weight;
    if (right.count(hash)) {
      intersection += weight;
      score.sharedHashes.push_back(hash);
    }
  }
  for (const std::uint64_t hash : right) {
    if (left.count(hash)) continue;
    int frequency = 0;
    const auto it = documentFrequency.find(hash);
    if (it != documentFrequency.end()) frequency = it->second;
    uni += idfWeight(frequency, documentCount);
  }

  std::sort(score.sharedHashes.begin(), score.sharedHashes.end());
  score.sharedFingerprints = static_cast<int>(score.sharedHashes.size());
  const int unionCount = score.sharedFingerprints +
                         static_cast<int>((left.size() - score.sharedHashes.size()) +
                                          (right.size() - score.sharedHashes.size()));
  if (unionCount > 0) {
    score.unweightedJaccard =
        static_cast<double>(score.sharedFingerprints) / static_cast<double>(unionCount);
  }
  if (uni > 0) score.weightedJaccard = intersection / uni;
  return score;
}

}  // namespace scpde
