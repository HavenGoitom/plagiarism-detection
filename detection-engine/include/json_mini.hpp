#pragma once

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace scpde {

// Minimal JSON type for the engine's stdin/stdout contract.
// Algorithm code does not depend on a third-party JSON library.
class Json {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };

  Json() = default;

  static Json null();
  static Json boolean(bool value);
  static Json number(double value);
  static Json string(std::string value);
  static Json array();
  static Json object();

  static Json parse(const std::string& text);

  Type type() const;
  bool isNull() const;
  bool asBool() const;
  double asNumber() const;
  int asInt() const;
  const std::string& asString() const;
  const std::vector<Json>& asArray() const;

  bool contains(const std::string& key) const;
  const Json* find(const std::string& key) const;
  const Json& at(const std::string& key) const;
  Json& operator[](const std::string& key);

  void push(Json value);
  std::string dump(int indent = 2) const;

 private:
  Type type_ = Type::Null;
  bool bool_ = false;
  double number_ = 0;
  std::string string_;
  std::vector<Json> array_;
  std::map<std::string, Json> object_;
};

}  // namespace scpde
