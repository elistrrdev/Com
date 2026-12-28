#include "launcher/json.h"

#include "shared/text.h"

namespace json {

namespace {

constexpr int MAX_DEPTH = 128;

class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {}

    Result<Value> run() {
        Value v;
        if (!value(v, 0)) {
            return failure();
        }
        skip_space();
        if (pos_ != s_.size()) {
            error("trailing characters");
            return failure();
        }
        return v;
    }

private:
    Result<Value> failure() {
        size_t line = 1;
        size_t column = 0;
        for (size_t i = 0; i < std::min(pos_ + 1, s_.size()); ++i) {
            ++column;
            if (s_[i] == '\n') {
                ++line;
                column = 0;
            }
        }
        return Result<Value>::fail(error_ + " at line " + std::to_string(line) + " column " + std::to_string(column));
    }

    bool error(const char* message) {
        error_ = message;
        return false;
    }

    void skip_space() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\n' || s_[pos_] == '\t' || s_[pos_] == '\r')) {
            ++pos_;
        }
    }

    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }

    bool literal(std::string_view word, Value v, Value& out) {
        if (!s_.substr(pos_).starts_with(word)) {
            return error("expected ident");
        }
        pos_ += word.size();
        out = std::move(v);
        return true;
    }

    bool value(Value& out, int depth) {
        skip_space();
        if (pos_ >= s_.size()) {
            return error("EOF while parsing a value");
        }
        if (depth >= MAX_DEPTH) {
            return error("recursion limit exceeded");
        }
        switch (s_[pos_]) {
        case '{':
            return object(out, depth);
        case '[':
            return array(out, depth);
        case '"': {
            std::string text;
            if (!string(text)) {
                return false;
            }
            out = Value(std::move(text));
            return true;
        }
        case 't':
            return literal("true", Value(true), out);
        case 'f':
            return literal("false", Value(false), out);
        case 'n':
            return literal("null", Value(), out);
        default:
            return number(out);
        }
    }

    bool object(Value& out, int depth) {
        ++pos_;
        Value::Object fields;
        skip_space();
        if (peek() == '}') {
            ++pos_;
            out = Value::object();
            return true;
        }
        while (true) {
            skip_space();
            if (peek() != '"') {
                return error("key must be a string");
            }
            std::string key;
            if (!string(key)) {
                return false;
            }
            skip_space();
            if (peek() != ':') {
                return error("expected `:`");
            }
            ++pos_;
            Value v;
            if (!value(v, depth + 1)) {
                return false;
            }
            fields.emplace_back(std::move(key), std::move(v));
            skip_space();
            char c = peek();
            if (c != ',' && c != '}') {
                return error("expected `,` or `}`");
            }
            ++pos_;
            if (c == '}') {
                out = Value::object(std::move(fields));
                return true;
            }
        }
    }

    bool array(Value& out, int depth) {
        ++pos_;
        Value::Array items;
        skip_space();
        if (peek() == ']') {
            ++pos_;
            out = Value::array();
            return true;
        }
        while (true) {
            Value v;
            if (!value(v, depth + 1)) {
                return false;
            }
            items.push_back(std::move(v));
            skip_space();
            char c = peek();
            if (c != ',' && c != ']') {
                return error("expected `,` or `]`");
            }
            ++pos_;
            if (c == ']') {
                out = Value::array(std::move(items));
                return true;
            }
        }
    }

    bool digits() {
        size_t start = pos_;
        while (peek() >= '0' && peek() <= '9') {
            ++pos_;
        }
        return pos_ > start;
    }

    bool number(Value& out) {
        size_t start = pos_;
        if (peek() == '-') {
            ++pos_;
        }
        size_t first = pos_;
        if (!digits()) {
            return error("expected value");
        }
        if (s_[first] == '0' && pos_ - first > 1) {
            return error("invalid number");
        }
        if (peek() == '.') {
            ++pos_;
            if (!digits()) {
                return error("invalid number");
            }
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') {
                ++pos_;
            }
            if (!digits()) {
                return error("invalid number");
            }
        }
        out = Value::number(std::string(s_.substr(start, pos_ - start)));
        return true;
    }

    bool hex4(uint32_t& out) {
        if (s_.size() - pos_ < 4) {
            return error("EOF while parsing a string");
        }
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            uint32_t d;
            if (c >= '0' && c <= '9') {
                d = static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                d = static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                d = static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return error("invalid escape");
            }
            out = out * 16 + d;
        }
        return true;
    }

    bool unicode_escape(std::string& out) {
        uint32_t cp;
        if (!hex4(cp)) {
            return false;
        }
        if (cp >= 0xdc00 && cp <= 0xdfff) {
            return error("lone leading surrogate in hex escape");
        }
        if (cp >= 0xd800 && cp <= 0xdbff) {
            uint32_t low;
            if (!s_.substr(pos_).starts_with("\\u")) {
                return error("unexpected end of hex escape");
            }
            pos_ += 2;
            if (!hex4(low)) {
                return false;
            }
            if (low < 0xdc00 || low > 0xdfff) {
                return error("lone leading surrogate in hex escape");
            }
            cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
        }
        text::append_code_point(out, cp);
        return true;
    }

    bool string(std::string& out) {
        ++pos_;
        while (pos_ < s_.size()) {
            size_t run = pos_;
            while (run < s_.size() && s_[run] != '"' && s_[run] != '\\' && static_cast<uint8_t>(s_[run]) >= 0x20) {
                ++run;
            }
            out.append(s_.substr(pos_, run - pos_));
            pos_ = run;
            if (pos_ >= s_.size()) {
                break;
            }
            char c = s_[pos_++];
            if (c == '"') {
                return true;
            }
            if (c != '\\') {
                return error("control character (\\u0000-\\u001F) found while parsing a string");
            }
            if (pos_ >= s_.size()) {
                break;
            }
            switch (s_[pos_++]) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u':
                if (!unicode_escape(out)) {
                    return false;
                }
                break;
            default:
                return error("invalid escape");
            }
        }
        return error("EOF while parsing a string");
    }

    std::string_view s_;
    size_t pos_ = 0;
    std::string error_;
};

void write_string(std::string& out, std::string_view s) {
    constexpr char HEX[] = "0123456789abcdef";
    out.push_back('"');
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<uint8_t>(c) < 0x20) {
                out += "\\u00";
                out.push_back(HEX[c >> 4]);
                out.push_back(HEX[c & 15]);
            } else {
                out.push_back(c);
            }
        }
    }
    out.push_back('"');
}

void write_value(std::string& out, const Value& v, int indent);

void write_break(std::string& out, int indent) {
    if (indent >= 0) {
        out.push_back('\n');
        out.append(static_cast<size_t>(indent) * 2, ' ');
    }
}

template <class List, class Write>
void write_list(std::string& out, const List& list, char open, char close, int indent, Write write) {
    out.push_back(open);
    int inner = indent >= 0 ? indent + 1 : -1;
    bool first = true;
    for (const auto& entry : list) {
        if (!first) {
            out.push_back(',');
        }
        first = false;
        write_break(out, inner);
        write(entry, inner);
    }
    if (!first) {
        write_break(out, indent);
    }
    out.push_back(close);
}

void write_value(std::string& out, const Value& v, int indent) {
    switch (v.type()) {
    case Value::Type::Null:
        out += "null";
        break;
    case Value::Type::Bool:
        out += v.boolean() ? "true" : "false";
        break;
    case Value::Type::Number:
        out += v.raw();
        break;
    case Value::Type::String:
        write_string(out, v.raw());
        break;
    case Value::Type::Array:
        write_list(out, v.items(), '[', ']', indent, [&](const Value& item, int inner) { write_value(out, item, inner); });
        break;
    case Value::Type::Object:
        write_list(out, v.fields(), '{', '}', indent, [&](const Value::Field& field, int inner) {
            write_string(out, field.first);
            out += indent >= 0 ? ": " : ":";
            write_value(out, field.second, inner);
        });
        break;
    }
}

}

Value Value::array(Array items) {
    Value v;
    v.type_ = Type::Array;
    v.items_ = std::move(items);
    return v;
}

Value Value::object(Object fields) {
    Value v;
    v.type_ = Type::Object;
    v.fields_ = std::move(fields);
    return v;
}

Value Value::number(std::string raw) {
    Value v;
    v.type_ = Type::Number;
    v.text_ = std::move(raw);
    return v;
}

const Value* Value::find(std::string_view key) const {
    for (auto it = fields_.rbegin(); it != fields_.rend(); ++it) {
        if (it->first == key) {
            return &it->second;
        }
    }
    return nullptr;
}

const Value& Value::operator[](std::string_view key) const {
    static const Value null;
    const Value* v = find(key);
    return v ? *v : null;
}

void Value::set(std::string key, Value v) {
    fields_.emplace_back(std::move(key), std::move(v));
}

std::string Value::str(std::string_view fallback) const {
    return type_ == Type::String ? text_ : std::string(fallback);
}

bool Value::boolean(bool fallback) const {
    return type_ == Type::Bool ? bool_ : fallback;
}

std::optional<bool> Value::as_bool() const {
    return type_ == Type::Bool ? std::optional(bool_) : std::nullopt;
}

std::optional<uint64_t> Value::as_u64() const {
    if (type_ != Type::Number || text_.empty() || text_.size() > 20) {
        return std::nullopt;
    }
    uint64_t v = 0;
    for (char c : text_) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
        uint64_t d = static_cast<uint64_t>(c - '0');
        if (v > (UINT64_MAX - d) / 10) {
            return std::nullopt;
        }
        v = v * 10 + d;
    }
    return v;
}

Result<Value> parse(std::string_view text) {
    return Parser(text).run();
}

std::string dump(const Value& v) {
    std::string out;
    write_value(out, v, -1);
    return out;
}

std::string dump_pretty(const Value& v) {
    std::string out;
    write_value(out, v, 0);
    return out;
}

}