/* Renamed identifiers and reformatted layout */
#include <iostream>
#include <vector>

int addPositives(const std::vector<int>& data) {
  int acc = 0;
  for (std::size_t pos = 0; pos < data.size(); ++pos) {
    if (data[pos] > 0) { acc = acc + data[pos]; }
  }
  return acc;
}

double meanValue(const std::vector<int>& items) {
  if (items.empty()) { return 0.0; }
  int running = 0;
  for (std::size_t k = 0; k < items.size(); ++k) {
    running += items[k];
  }
  return static_cast<double>(running) / static_cast<double>(items.size());
}

int main() {
  std::vector<int> nums = {10, -2, 7, 3, -9, 15};
  std::cout << "Sum: " << addPositives(nums) << "\n";
  std::cout << "Mean: " << meanValue(nums) << "\n";
  return 0;
}
