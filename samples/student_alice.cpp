// Original reference implementation: computes sum of positive elements
#include <iostream>
#include <vector>

int computePositiveSum(const std::vector<int>& values) {
  int total = 0;
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (values[index] > 0) {
      total = total + values[index];
    }
  }
  return total;
}

double computeAverage(const std::vector<int>& values) {
  if (values.empty()) {
    return 0.0;
  }
  int sum = 0;
  for (std::size_t i = 0; i < values.size(); ++i) {
    sum += values[i];
  }
  return static_cast<double>(sum) / static_cast<double>(values.size());
}

int main() {
  std::vector<int> readings = {-3, 5, 12, -1, 8, 4};
  std::cout << "Positive sum: " << computePositiveSum(readings) << "\n";
  std::cout << "Average: " << computeAverage(readings) << "\n";
  return 0;
}
