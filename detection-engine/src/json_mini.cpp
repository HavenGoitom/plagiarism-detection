#include "json_mini.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <utility>

namespace scpde {
namespace {

class Parser {
 public:
  explicit Parser(const std::string& text) : text_(text) {}

  Json parse() {
    Json value = parseValue();
    skip();
    if (index_ != text_.size()) {
      throw std::runtime_error("trailing data at " + std::to_string(index_));
    }
    return value;
  }

 private:
  const std::string& text_;
  std::size_t index_ = 0;

  [[noreturn]] void fail(const std::string& message) const {
    throw std::runtime_error(message + " at " + std::to_string(index_));
  }

  void skip() {
    while (index_ < text_.size() &&
           std::isspace(static_cast<unsigned char>(text_[index_]))) {
      ++index_;
    }
  }

  char peek() const {
    if (index_ >= text_.size()) {
      fail("unexpected end of json");
    }
    return text_[index_];
  }

  Json parseValue() {
    skip();
    const char c = peek();
    if (c == 'n') return parseLiteral("null", Json::null());
    if (c == 't') return parseLiteral("true", Json::boolean(true));
    if (c == 'f') return parseLiteral("false", Json::boolean(false));
    if (c == '"') return Json::string(parseString());
    if (c == '{') return parseObject();
    if (c == '[') return parseArray();
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      return Json::number(parseNumber());
    }
    fail("invalid value");
  }

  Json parseLiteral(const char* literal, Json value) {
    for (std::size_t i = 0; literal[i] != '\0'; ++i) {
      if (index_ >= text_.size() || text_[index_] != literal[i]) {
        fail("invalid literal");
      }
      ++index_;
    }
    return value;
  }

  void appendUtf8(std::string& out, unsigned codePoint) {
    if (codePoint <= 0x7F) {
      out.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7FF) {
      out.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
      out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else if (codePoint <= 0xFFFF) {
      out.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
      out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
      out.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }
  }

  unsigned parseHex4() {
    unsigned value = 0;
    for (int i = 0; i < 4; ++i) {
      if (index_ >= text_.size()) {
        fail("short unicode escape");
      }
      const char c = text_[index_++];
      value <<= 4;
      if (c >= '0' && c <= '9') value += static_cast<unsigned>(c - '0');
      else if (c >= 'a' && c <= 'f') value += static_cast<unsigned>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') value += static_cast<unsigned>(c - 'A' + 10);
      else fail("invalid unicode escape");
    }
    return value;
  }

  std::string parseString() {
    if (peek() != '"') fail("expected string");
    ++index_;
    std::string out;
    while (index_ < text_.size()) {
      const char c = text_[index_++];
      if (c == '"') return out;
      if (c == '\\') {
        if (index_ >= text_.size()) fail("short escape");
        const char esc = text_[index_++];
        switch (esc) {
          case '"':
          case '\\':
          case '/':
            out.push_back(esc);
            break;
          case 'b':
            out.push_back('\b');
            break;
          case 'f':
            out.push_back('\f');
            break;
          case 'n':
            out.push_back('\n');
            break;
          case 'r':
            out.push_back('\r');
            break;
          case 't':
            out.push_back('\t');
            break;
          case 'u': {
            unsigned code = parseHex4();
            if (code >= 0xD800 && code <= 0xDBFF) {
              if (index_ + 1 < text_.size() && text_[index_] == '\\' &&
                  text_[index_ + 1] == 'u') {
                index_ += 2;
                const unsigned low = parseHex4();
                if (low < 0xDC00 || low > 0xDFFF) fail("invalid surrogate pair");
                code = 0x10000 + (((code - 0xD800) << 10) | (low - 0xDC00));
              } else {
                fail("lonely surrogate");
              }
            } else if (code >= 0xDC00 && code <= 0xDFFF) {
              fail("lonely surrogate");
            }
            appendUtf8(out, code);
            break;
          }
          default:
            fail("invalid escape");
        }
      } else if (static_cast<unsigned char>(c) < 0x20) {
        fail("raw control character in string");
      } else {
        out.push_back(c);
      }
    }
    fail("unterminated string");
  }

  double parseNumber() {
    const std::size_t start = index_;
    if (peek() == '-') ++index_;
    if (index_ >= text_.size() ||
        !std::isdigit(static_cast<unsigned char>(text_[index_]))) {
      fail("invalid number");
    }
    if (text_[index_] == '0') {
      ++index_;
    } else {
      while (index_ < text_.size() &&
             std::isdigit(static_cast<unsigned char>(text_[index_]))) {
        ++index_;
      }
    }
    if (index_ < text_.size() && text_[index_] == '.') {
      ++index_;
      if (index_ >= text_.size() ||
          !std::isdigit(static_cast<unsigned char>(text_[index_]))) {
        fail("invalid fraction");
      }
      while (index_ < text_.size() &&
             std::isdigit(static_cast<unsigned char>(text_[index_]))) {
        ++index_;
      }
    }
    if (index_ < text_.size() && (text_[index_] == 'e' || text_[index_] == 'E')) {
      ++index_;
      if (index_ < text_.size() && (text_[index_] == '+' || text_[index_] == '-')) {
        ++index_;
      }
      if (index_ >= text_.size() ||
          !std::isdigit(static_cast<unsigned char>(text_[index_]))) {
        fail("invalid exponent");
      }
      while (index_ < text_.size() &&
             std::isdigit(static_cast<unsigned char>(text_[index_]))) {
        ++index_;
      }
    }
    try {
      return std::stod(text_.substr(start, index_ - start));
    } catch (const std::exception&) {
      fail("number out of range");
    }
  }

  Json parseArray() {
    if (peek() != '[') fail("expected array");
    ++index_;
    Json array = Json::array();
    skip();
    if (index_ < text_.size() && text_[index_] == ']') {
      ++index_;
      return array;
    }
    while (true) {
      array.push(parseValue());
      skip();
      if (index_ >= text_.size()) fail("unterminated array");
      if (text_[index_] == ',') {
        ++index_;
        continue;
      }
      if (text_[index_] == ']') {
        ++index_;
        return array;
      }
      fail("expected comma or end of array");
    }
  }

  Json parseObject() {
    if (peek() != '{') fail("expected object");
    ++index_;
    Json object = Json::object();
    skip();
    if (index_ < text_.size() && text_[index_] == '}') {
      ++index_;
      return object;
    }
    while (true) {
      skip();
      const std::string key = parseString();
      skip();
      if (index_ >= text_.size() || text_[index_] != ':') fail("expected colon");
      ++index_;
      object[key] = parseValue();
      skip();
      if (index_ >= text_.size()) fail("unterminated object");
      if (text_[index_] == ',') {
        ++index_;
        continue;
      }
      if (text_[index_] == '}') {
        ++index_;
        return object;
      }
      fail("expected comma or end of object");
    }
  }
};

void dumpString(const std::string& value, std::string& out) {
  out.push_back('"');
  for (unsigned char c : value) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  out.push_back('"');
}

void dumpNumber(double value, std::string& out) {
  if (!std::isfinite(value)) {
    throw std::runtime_error("json number must be finite");
  }
  const double rounded = std::round(value);
  if (std::fabs(value - rounded) < 1e-9 && std::fabs(value) < 1e15) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f", rounded);
    out += buf;
    return;
  }
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.6f", value);
  std::string text(buf);
  while (!text.empty() && text.back() == '0') text.pop_back();
  if (!text.empty() && text.back() == '.') text.push_back('0');
  out += text;
}

}  // namespace

Json Json::null() { return Json(); }

Json Json::boolean(bool value) {
  Json json;
  json.type_ = Type::Bool;
  json.bool_ = value;
  return json;
}

Json Json::number(double value) {
  if (!std::isfinite(value)) {
    throw std::runtime_error("json number must be finite");
  }
  Json json;
  json.type_ = Type::Number;
  json.number_ = value;
  return json;
}

Json Json::string(std::string value) {
  Json json;
  json.type_ = Type::String;
  json.string_ = std::move(value);
  return json;
}

Json Json::array() {
  Json json;
  json.type_ = Type::Array;
  return json;
}

Json Json::object() {
  Json json;
  json.type_ = Type::Object;
  return json;
}

Json Json::parse(const std::string& text) {
  std::string normalized = text;
  if (normalized.size() >= 3 &&
      static_cast<unsigned char>(normalized[0]) == 0xEF &&
      static_cast<unsigned char>(normalized[1]) == 0xBB &&
      static_cast<unsigned char>(normalized[2]) == 0xBF) {
    normalized.erase(0, 3);
  }
  return Parser(normalized).parse();
}

Json::Type Json::type() const { return type_; }
bool Json::isNull() const { return type_ == Type::Null; }

bool Json::asBool() const {
  if (type_ != Type::Bool) throw std::runtime_error("expected boolean");
  return bool_;
}

double Json::asNumber() const {
  if (type_ != Type::Number) throw std::runtime_error("expected number");
  return number_;
}

int Json::asInt() const {
  const double value = asNumber();
  const double rounded = std::round(value);
  if (std::fabs(value - rounded) > 1e-9) {
    throw std::runtime_error("expected integer");
  }
  return static_cast<int>(rounded);
}

const std::string& Json::asString() const {
  if (type_ != Type::String) throw std::runtime_error("expected string");
  return string_;
}

const std::vector<Json>& Json::asArray() const {
  if (type_ != Type::Array) throw std::runtime_error("expected array");
  return array_;
}

bool Json::contains(const std::string& key) const {
  return type_ == Type::Object && object_.find(key) != object_.end();
}

const Json* Json::find(const std::string& key) const {
  if (type_ != Type::Object) return nullptr;
  const auto it = object_.find(key);
  if (it == object_.end()) return nullptr;
  return &it->second;
}

const Json& Json::at(const std::string& key) const {
  const Json* value = find(key);
  if (!value) throw std::runtime_error("missing key: " + key);
  return *value;
}

Json& Json::operator[](const std::string& key) {
  if (type_ == Type::Null) type_ = Type::Object;
  if (type_ != Type::Object) throw std::runtime_error("not an object");
  return object_[key];
}

void Json::push(Json value) {
  if (type_ == Type::Null) type_ = Type::Array;
  if (type_ != Type::Array) throw std::runtime_error("not an array");
  array_.push_back(std::move(value));
}

std::string Json::dump(int indent) const {
  std::string out;
  struct Dumper {
    static void writeIndent(std::string& buffer, int step, int level) {
      if (step > 0) {
        buffer.push_back('\n');
        buffer.append(static_cast<std::size_t>(step * level), ' ');
      }
    }

    static void string(const std::string& value, std::string& buffer) {
      dumpString(value, buffer);
    }

    static void number(double value, std::string& buffer) { dumpNumber(value, buffer); }

    static void value(const Json& json, std::string& buffer, int step, int level) {
      switch (json.type_) {
        case Type::Null:
          buffer += "null";
          break;
        case Type::Bool:
          buffer += json.bool_ ? "true" : "false";
          break;
        case Type::Number:
          number(json.number_, buffer);
          break;
        case Type::String:
          string(json.string_, buffer);
          break;
        case Type::Array:
          buffer.push_back('[');
          for (std::size_t i = 0; i < json.array_.size(); ++i) {
            if (i) buffer.push_back(',');
            writeIndent(buffer, step, level + 1);
            value(json.array_[i], buffer, step, level + 1);
          }
          if (!json.array_.empty()) writeIndent(buffer, step, level);
          buffer.push_back(']');
          break;
        case Type::Object:
          buffer.push_back('{');
          {
            bool first = true;
            for (const auto& entry : json.object_) {
              if (!first) buffer.push_back(',');
              first = false;
              writeIndent(buffer, step, level + 1);
              string(entry.first, buffer);
              buffer += step > 0 ? ": " : ":";
              value(entry.second, buffer, step, level + 1);
            }
            if (!json.object_.empty()) writeIndent(buffer, step, level);
          }
          buffer.push_back('}');
          break;
      }
    }
  };
  Dumper::value(*this, out, indent, 0);
  if (indent > 0) out.push_back('\n');
  return out;
}

}  // namespace scpde
