#include "winnowing.hpp"

#include <deque>
#include <stdexcept>

namespace scpde {

std::vector<Fingerprint> winnow(const std::vector<KGram>& grams, int window) {
  if (window < 1) {
    throw std::invalid_argument("window must be at least 1");
  }
  std::vector<Fingerprint> fingerprints;
  const int n = static_cast<int>(grams.size());
  if (n == 0) return fingerprints;
  if (window > n) window = n;

  // deque stores k-gram indexes. Their hashes increase from front to back,
  // so the front is the minimum in the active window. Ties keep the rightmost
  // index because an equal hash replaces the older one.
  std::deque<int> minima;
  int lastSelected = -1;
  for (int i = 0; i < n; ++i) {
    while (!minima.empty() && minima.front() <= i - window) minima.pop_front();
    while (!minima.empty() && grams[static_cast<std::size_t>(minima.back())].hash >=
                                  grams[static_cast<std::size_t>(i)].hash) {
      minima.pop_back();
    }
    minima.push_back(i);
    if (i >= window - 1) {
      const int selected = minima.front();
      if (selected != lastSelected) {
        lastSelected = selected;
        const KGram& gram = grams[static_cast<std::size_t>(selected)];
        fingerprints.push_back(Fingerprint{gram.hash, gram.startLine, gram.endLine, selected});
      }
    }
  }
  return fingerprints;
}

}  // namespace scpde
