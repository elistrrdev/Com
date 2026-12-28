#pragma once

#include "shared/result.h"

namespace json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Value>;
    using Field = std::pair<std::string, Value>;
    using Object = std::vector<Field>;

    Value() = default;
    Value(bool v) : type_(Type::Bool), bool_(v) {}
    Value(int v) : type_(Type::Number), text_(std::to_string(v)) {}
    Value(uint32_t v) : type_(Type::Number), text_(std::to_string(v)) {}
    Value(uint64_t v) : type_(Type::Number), text_(std::to_string(v)) {}
    Value(const char* v) : type_(Type::String), text_(v) {}
    Value(std::string v) : type_(Type::String), text_(std::move(v)) {}

    static Value array(Array items = {});
    static Value object(Object fields = {});
    static Value number(std::string raw);

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }
    bool is_string() const { return type_ == Type::String; }

    const Value& operator[](std::string_view key) const;
    const Value* find(std::string_view key) const;
    void set(std::string key, Value v);
    void push(Value v) { items_.push_back(std::move(v)); }

    const Array& items() const { return items_; }
    const Object& fields() const { return fields_; }
    std::string str(std::string_view fallback = {}) const;
    bool boolean(bool fallback = false) const;
    std::optional<bool> as_bool() const;
    std::optional<uint64_t> as_u64() const;
    const std::string& raw() const { return text_; }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    std::string text_;
    Array items_;
    Object fields_;
};

Result<Value> parse(std::string_view text);
std::string dump(const Value& v);
std::string dump_pretty(const Value& v);

}