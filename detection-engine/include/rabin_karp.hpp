#pragma once

#include "tokenizer.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace scpde {

struct KGram {
  std::uint64_t hash = 0;
  int startToken = 0;
  int endToken = 0;
  int startLine = 1;
  int endLine = 1;
};

std::uint64_t tokenSymbol(const std::string& text);

// Rolling hash over the normalized token stream. The hash is modulo 2^64.
// A k-gram records the original line span of the tokens it covers.
std::vector<KGram> rabinKarpKGrams(const std::vector<Token>& tokens, int k);

}  // namespace scpde
