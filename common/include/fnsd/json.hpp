// FNS Doctor - minimal JSON reader/writer (no exceptions, no RTTI)
#pragma once

#include <string>
#include <vector>

namespace fnsd::json {

enum class Type { Null, Bool, Number, String, Array, Object };

struct Value {
    Type type = Type::Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<Value> arr;           // Array items
    std::vector<std::string> keys;    // Object keys (insertion order)
    std::vector<Value> vals;          // Object values

    static Value makeObject();
    static Value makeArray();
    static Value makeString(const std::string& str);
    static Value makeNumber(double d);
    static Value makeBool(bool v);

    bool isNull() const { return type == Type::Null; }
    bool isObject() const { return type == Type::Object; }
    bool isArray() const { return type == Type::Array; }
    bool isString() const { return type == Type::String; }
    bool isNumber() const { return type == Type::Number; }
    bool isBool() const { return type == Type::Bool; }

    const Value* get(const std::string& key) const;
    Value* get(const std::string& key);
    Value& set(const std::string& key, const Value& v);
    bool erase(const std::string& key);
    void push(const Value& v) { arr.push_back(v); }

    std::string str(const std::string& key, const std::string& def = "") const;
    double num(const std::string& key, double def = 0.0) const;
    bool boolean(const std::string& key, bool def = false) const;
    std::vector<std::string> strList(const std::string& key) const;
};

bool parse(const std::string& text, Value& out, std::string* err = nullptr);
std::string serialize(const Value& v, bool pretty = true);

} // namespace fnsd::json
