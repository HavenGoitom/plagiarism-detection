#include "tokenizer.hpp"

#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace scpde {
namespace {

const std::unordered_set<std::string>& keywords() {
  static const std::unordered_set<std::string> words = {
      "alignas",     "alignof",      "and",           "and_eq",
      "asm",         "auto",          "bitand",        "bitor",
      "bool",        "break",         "case",          "catch",
      "char",        "char8_t",       "char16_t",      "char32_t",
      "class",       "compl",         "concept",       "const",
      "consteval",   "constexpr",     "constinit",     "const_cast",
      "continue",    "co_await",      "co_return",     "co_yield",
      "decltype",    "default",       "delete",        "do",
      "double",      "dynamic_cast",  "else",          "enum",
      "explicit",    "export",        "extern",        "false",
      "float",       "for",           "friend",        "goto",
      "if",          "inline",        "int",           "long",
      "mutable",     "namespace",     "new",           "noexcept",
      "not",         "not_eq",        "nullptr",       "operator",
      "or",          "or_eq",         "private",       "protected",
      "public",      "register",      "reinterpret_cast", "requires",
      "return",      "short",         "signed",        "sizeof",
      "static",      "static_assert", "static_cast",   "struct",
      "switch",      "template",      "this",          "thread_local",
      "throw",       "true",          "try",           "typedef",
      "typeid",      "typename",      "union",         "unsigned",
      "using",       "virtual",       "void",          "volatile",
      "wchar_t",     "while",         "xor",           "xor_eq"};
  return words;
}

bool isIdentStart(unsigned char c) {
  return std::isalpha(c) || c == '_' || c >= 128;
}

bool isIdentCont(unsigned char c) {
  return std::isalnum(c) || c == '_' || c >= 128;
}

}  // namespace

std::vector<Token> tokenize(const std::string& source) {
  std::vector<Token> tokens;
  const int n = static_cast<int>(source.size());
  int i = 0;
  int line = 1;
  int column = 1;
  bool preprocessorLine = false;

  auto bump = [&](int count) {
    for (int step = 0; step < count; ++step) {
      if (i >= n) break;
      if (source[i] == '\n') {
        ++line;
        column = 1;
        preprocessorLine = false;
      } else {
        ++column;
      }
      ++i;
    }
  };

  while (i < n) {
    const unsigned char c = static_cast<unsigned char>(source[i]);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f') {
      bump(1);
      continue;
    }
    if (c == '\n') {
      bump(1);
      continue;
    }
    if (c == '/' && i + 1 < n && source[i + 1] == '/') {
      bump(2);
      while (i < n && source[i] != '\n') bump(1);
      continue;
    }
    if (c == '/' && i + 1 < n && source[i + 1] == '*') {
      bump(2);
      while (i + 1 < n && !(source[i] == '*' && source[i + 1] == '/')) bump(1);
      if (i + 1 < n) bump(2);
      else bump(1);
      continue;
    }

    const int tokenLine = line;
    const int tokenColumn = column;

    if (c == 'R' && i + 1 < n && source[i + 1] == '"') {
      bump(2);
      std::string delimiter;
      while (i < n && source[i] != '(') {
        delimiter.push_back(source[i]);
        bump(1);
      }
      if (i < n && source[i] == '(') bump(1);
      const std::string closing = ")" + delimiter + "\"";
      while (i < n) {
        if (static_cast<int>(source.size()) - i >= static_cast<int>(closing.size()) &&
            source.compare(static_cast<std::size_t>(i), closing.size(), closing) == 0) {
          bump(static_cast<int>(closing.size()));
          break;
        }
        bump(1);
      }
      tokens.push_back({TokenKind::String, "str", tokenLine, tokenColumn});
      continue;
    }

    if (c == '"' || ((c == 'L' || c == 'U') && i + 1 < n && source[i + 1] == '"') ||
        (c == 'u' && i + 1 < n &&
         (source[i + 1] == '"' ||
          (i + 2 < n && source[i + 1] == '8' && source[i + 2] == '"')))) {
      if (c != '"') {
        bump(c == 'u' && i + 1 < n && source[i + 1] == '8' ? 2 : 1);
      }
      bump(1);
      while (i < n && source[i] != '"') {
        if (source[i] == '\\' && i + 1 < n) bump(2);
        else bump(1);
      }
      if (i < n && source[i] == '"') bump(1);
      tokens.push_back({TokenKind::String, "str", tokenLine, tokenColumn});
      continue;
    }

    if (c == '\'' || ((c == 'L' || c == 'U' || c == 'u') && i + 1 < n && source[i + 1] == '\'')) {
      if (c != '\'') bump(1);
      bump(1);
      while (i < n && source[i] != '\'') {
        if (source[i] == '\\' && i + 1 < n) bump(2);
        else bump(1);
      }
      if (i < n && source[i] == '\'') bump(1);
      tokens.push_back({TokenKind::Char, "chr", tokenLine, tokenColumn});
      continue;
    }

    if (std::isdigit(c) || (c == '.' && i + 1 < n &&
                            std::isdigit(static_cast<unsigned char>(source[i + 1])))) {
      std::string text;
      auto take = [&]() {
        text.push_back(source[i]);
        bump(1);
      };
      if (c == '0' && i + 1 < n && (source[i + 1] == 'x' || source[i + 1] == 'X')) {
        take();
        take();
        while (i < n && std::isxdigit(static_cast<unsigned char>(source[i]))) take();
      } else {
        while (i < n && std::isdigit(static_cast<unsigned char>(source[i]))) take();
        if (i < n && source[i] == '.') {
          take();
          while (i < n && std::isdigit(static_cast<unsigned char>(source[i]))) take();
        }
        if (i < n && (source[i] == 'e' || source[i] == 'E')) {
          take();
          if (i < n && (source[i] == '+' || source[i] == '-')) take();
          while (i < n && std::isdigit(static_cast<unsigned char>(source[i]))) take();
        }
      }
      while (i < n) {
        const unsigned char suffix = static_cast<unsigned char>(source[i]);
        if (suffix == 'u' || suffix == 'U' || suffix == 'l' || suffix == 'L' ||
            suffix == 'f' || suffix == 'F') {
          take();
        } else {
          break;
        }
      }
      tokens.push_back({TokenKind::Number, text, tokenLine, tokenColumn});
      continue;
    }

    if (isIdentStart(c)) {
      std::string text;
      while (i < n && isIdentCont(static_cast<unsigned char>(source[i]))) {
        text.push_back(source[i]);
        bump(1);
      }
      if (preprocessorLine || keywords().count(text)) {
        tokens.push_back({preprocessorLine ? TokenKind::Identifier : TokenKind::Keyword,
                          text, tokenLine, tokenColumn});
      } else {
        tokens.push_back({TokenKind::Identifier, "id", tokenLine, tokenColumn});
      }
      continue;
    }

    const std::string two = (i + 1 < n) ? source.substr(static_cast<std::size_t>(i), 2) : "";
    static const std::unordered_map<std::string, bool> twoChar = {
        {"==", true}, {"!=", true}, {"<=", true}, {">=", true}, {"&&", true},
        {"||", true}, {"++", true}, {"--", true}, {"+=", true}, {"-=", true},
        {"*=", true}, {"/=", true}, {"%=", true}, {"<<", true}, {">>", true},
        {"->", true}, {"::", true}, {"&=", true}, {"|=", true}, {"^=", true}};
    if (!two.empty() && twoChar.count(two)) {
      bump(2);
      tokens.push_back({TokenKind::Operator, two, tokenLine, tokenColumn});
      continue;
    }

    const std::string one(1, source[i]);
    bump(1);
    const TokenKind kind = (one == "#" || std::ispunct(c)) ? TokenKind::Punctuation
                                                           : TokenKind::Operator;
    if (one == "#") preprocessorLine = true;
    tokens.push_back({kind, one, tokenLine, tokenColumn});
  }

  return tokens;
}

}  // namespace scpde
