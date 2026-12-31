// Partial overlap: shares a similar positive-sum helper, different main & extra stats
#include <algorithm>
#include <iostream>
#include <vector>

int sumGreaterThanZero(const std::vector<int>& input) {
  int result = 0;
  for (std::size_t i = 0; i < input.size(); ++i) {
    if (input[i] > 0) {
      result = result + input[i];
    }
  }
  return result;
}

int findMedian(std::vector<int> copy) {
  if (copy.empty()) return 0;
  std::sort(copy.begin(), copy.end());
  return copy[copy.size() / 2];
}

int main() {
  std::vector<int> scores = {42, -5, 19, 88, 3, 27};
  std::cout << "Positives: " << sumGreaterThanZero(scores) << "\n";
  std::cout << "Median: " << findMedian(scores) << "\n";
  return 0;
}
