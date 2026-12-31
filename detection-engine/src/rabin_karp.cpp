#include "rabin_karp.hpp"

#include <stdexcept>

namespace scpde {

std::uint64_t tokenSymbol(const std::string& text) {
  std::uint64_t hash = 14695981039346656037ull;
  for (unsigned char c : text) {
    hash ^= c;
    hash *= 1099511628211ull;
  }
  if (hash == 0) hash = 1;
  return hash;
}

std::vector<KGram> rabinKarpKGrams(const std::vector<Token>& tokens, int k) {
  if (k < 1) {
    throw std::invalid_argument("k must be at least 1");
  }
  std::vector<KGram> grams;
  if (static_cast<int>(tokens.size()) < k) return grams;

  std::vector<std::uint64_t> symbols;
  symbols.reserve(tokens.size());
  for (const Token& token : tokens) symbols.push_back(tokenSymbol(token.text));

  constexpr std::uint64_t base = 911382323ull;
  std::uint64_t baseToKMinus1 = 1;
  for (int i = 1; i < k; ++i) baseToKMinus1 *= base;

  std::uint64_t hash = 0;
  for (int i = 0; i < k; ++i) hash = hash * base + symbols[static_cast<std::size_t>(i)];

  auto emit = [&](int start) {
    const int end = start + k - 1;
    grams.push_back(KGram{
        hash,
        start,
        end,
        tokens[static_cast<std::size_t>(start)].line,
        tokens[static_cast<std::size_t>(end)].line,
    });
  };
  emit(0);

  for (int i = k; i < static_cast<int>(tokens.size()); ++i) {
    const std::uint64_t leaving = symbols[static_cast<std::size_t>(i - k)];
    const std::uint64_t entering = symbols[static_cast<std::size_t>(i)];
    hash = (hash - leaving * baseToKMinus1) * base + entering;
    emit(i - k + 1);
  }
  return grams;
}

}  // namespace scpde
