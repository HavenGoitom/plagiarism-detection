#pragma once

#include "json_mini.hpp"

namespace scpde {

inline constexpr const char* kDisclaimer =
    "Similarity scores are evidence for human review. A high score flags a "
    "submission pair for inspection and does not by itself establish plagiarism.";

inline constexpr const char* kEngineVersion = "1.0.0";

// Runs tokenization, Rabin-Karp k-grams, winnowing, inverted-index retrieval,
// IDF-weighted Jaccard scoring, heap ranking, and BFS/DFS clustering.
Json analyze(const Json& request);

}  // namespace scpde
