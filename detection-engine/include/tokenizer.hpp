#pragma once

#include <string>
#include <vector>

namespace scpde {

enum class TokenKind {
  Keyword,
  Identifier,
  Number,
  String,
  Char,
  Operator,
  Punctuation
};

struct Token {
  TokenKind kind;
  std::string text;
  int line;
  int column;
};

// Removes comments, preserves string literals, and normalizes code identifiers
// to the single token "id". Preprocessor lines keep their original spelling so
// different headers do not collapse into the same fingerprint. Excerpts shown
// to reviewers always come from the original source, not from these tokens.
std::vector<Token> tokenize(const std::string& source);

}  // namespace scpde
