#pragma once

#include "rabin_karp.hpp"

#include <cstdint>
#include <vector>

namespace scpde {

struct Fingerprint {
  std::uint64_t hash = 0;
  int startLine = 1;
  int endLine = 1;
  int kgramIndex = 0;
};

// Selects the rightmost minimum hash in every window of k-grams.
// The window minimum is maintained with a monotonic deque.
std::vector<Fingerprint> winnow(const std::vector<KGram>& grams, int window);

}  // namespace scpde
