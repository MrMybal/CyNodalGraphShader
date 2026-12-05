#pragma once
#include <charconv>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace CyNodalGraphShader::detail {
struct Json {
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> value = nullptr;
    Json() = default;
    Json(bool b) : value(b) {}
    Json(double x) : value(x) {}
    Json(int x) : value(double(x)) {}
    Json(const char *s) : value(std::string(s)) {}
    Json(std::string s) : value(std::move(s)) {}
    Json(Array a) : value(std::move(a)) {}
    Json(Object o) : value(std::move(o)) {}
    const Json &at(const std::string &key) const {
        return std::get<Object>(value).at(key);
    }
    const Array &array() const {
        return std::get<Array>(value);
    }
    const Object &object() const {
        return std::get<Object>(value);
    }
    const std::string &string() const {
        return std::get<std::string>(value);
    }
    double number() const {
        return std::get<double>(value);
    }
    int integer() const {
        auto x = number();
        if (x != std::trunc(x) || x < -2147483648.0 || x > 2147483647.0)
            throw std::runtime_error("Invalid integer");
        return static_cast<int>(x);
    }
    bool boolean() const {
        return std::get<bool>(value);
    }
};
inline std::string dump(const Json &j) {
    if (std::holds_alternative<std::nullptr_t>(j.value))
        return "null";
    if (auto b = std::get_if<bool>(&j.value))
        return *b ? "true" : "false";
    if (auto x = std::get_if<double>(&j.value)) {
        if (!std::isfinite(*x))
            throw std::runtime_error("Nonfinite JSON number");
        char b[64];
        auto r = std::to_chars(b, b + sizeof(b), *x, std::chars_format::general, 17);
        return {b, r.ptr};
    }
    if (auto s = std::get_if<std::string>(&j.value)) {
        std::string out = "\"";
        constexpr char hex[] = "0123456789abcdef";
        for (unsigned char c : *s) {
            if (c == '"' || c == '\\') {
                out += '\\';
                out += char(c);
            } else if (c < 32) {
                out += "\\u00";
                out += hex[c >> 4];
                out += hex[c & 15];
            } else
                out += char(c);
        }
        return out + '"';
    }
    std::string out;
    bool first = true;
    if (auto a = std::get_if<Json::Array>(&j.value)) {
        out = "[";
        for (const auto &v : *a) {
            if (!first)
                out += ',';
            first = false;
            out += dump(v);
        }
        return out + ']';
    }
    out = "{";
    for (const auto &[k, v] : j.object()) {
        if (!first)
            out += ',';
        first = false;
        out += dump(Json(k)) + ':' + dump(v);
    }
    return out + '}';
}
class JsonParser {
    std::string_view text;
    std::size_t pos = 0;
    char peek() {
        while (pos < text.size() &&
               (text[pos] == ' ' || text[pos] == '\n' || text[pos] == '\r' || text[pos] == '\t'))
            ++pos;
        return pos < text.size() ? text[pos] : '\0';
    }
    void expect(char c) {
        if (peek() != c)
            throw std::runtime_error("Invalid JSON at byte " + std::to_string(pos));
        ++pos;
    }
    unsigned hex4() {
        unsigned n = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos == text.size())
                throw std::runtime_error("Truncated unicode");
            char c = text[pos++];
            unsigned v = c >= '0' && c <= '9'   ? unsigned(c - '0')
                         : c >= 'a' && c <= 'f' ? unsigned(c - 'a' + 10)
                         : c >= 'A' && c <= 'F' ? unsigned(c - 'A' + 10)
                                                : 16;
            if (v == 16)
                throw std::runtime_error("Invalid unicode");
            n = n * 16 + v;
        }
        return n;
    }
    std::string string() {
        expect('"');
        std::string s;
        while (pos < text.size()) {
            unsigned char c = static_cast<unsigned char>(text[pos++]);
            if (c == '"')
                return s;
            if (c < 32)
                throw std::runtime_error("Control character in string");
            if (c != '\\') {
                s += char(c);
                continue;
            }
            if (pos == text.size())
                break;
            char e = text[pos++];
            switch (e) {
            case '"':
            case '\\':
            case '/':
                s += e;
                break;
            case 'b':
                s += '\b';
                break;
            case 'f':
                s += '\f';
                break;
            case 'n':
                s += '\n';
                break;
            case 'r':
                s += '\r';
                break;
            case 't':
                s += '\t';
                break;
            case 'u': {
                unsigned u = hex4();
                if (u >= 0xd800 && u <= 0xdbff) {
                    if (pos + 2 > text.size() || text.substr(pos, 2) != "\\u")
                        throw std::runtime_error("Missing surrogate");
                    pos += 2;
                    auto low = hex4();
                    if (low < 0xdc00 || low > 0xdfff)
                        throw std::runtime_error("Invalid surrogate");
                    u = 0x10000 + ((u - 0xd800) << 10) + low - 0xdc00;
                } else if (u >= 0xdc00 && u <= 0xdfff)
                    throw std::runtime_error("Invalid surrogate");
                if (u < 0x80)
                    s += char(u);
                else if (u < 0x800) {
                    s += char(0xc0 | (u >> 6));
                    s += char(0x80 | (u & 63));
                } else if (u < 0x10000) {
                    s += char(0xe0 | (u >> 12));
                    s += char(0x80 | ((u >> 6) & 63));
                    s += char(0x80 | (u & 63));
                } else {
                    s += char(0xf0 | (u >> 18));
                    s += char(0x80 | ((u >> 12) & 63));
                    s += char(0x80 | ((u >> 6) & 63));
                    s += char(0x80 | (u & 63));
                }
                break;
            }
            default:
                throw std::runtime_error("Invalid JSON escape");
            }
        }
        throw std::runtime_error("Unterminated JSON string");
    }
    Json read(unsigned depth) {
        if (depth > 128)
            throw std::runtime_error("JSON nesting limit exceeded");
        auto c = peek();
        if (c == '"')
            return string();
        if (c == '[') {
            ++pos;
            Json::Array a;
            if (peek() != ']')
                for (;;) {
                    a.push_back(read(depth + 1));
                    if (peek() != ',')
                        break;
                    ++pos;
                }
            expect(']');
            return a;
        }
        if (c == '{') {
            ++pos;
            Json::Object o;
            if (peek() != '}')
                for (;;) {
                    auto key = string();
                    expect(':');
                    auto v = read(depth + 1);
                    if (!o.emplace(key, std::move(v)).second)
                        throw std::runtime_error("Duplicate JSON key");
                    if (peek() != ',')
                        break;
                    ++pos;
                }
            expect('}');
            return o;
        }
        for (auto [word, v] : {std::pair{"true", Json(true)}, {"false", Json(false)}, {"null", Json()}})
            if (text.substr(pos, std::char_traits<char>::length(word)) == word) {
                pos += std::char_traits<char>::length(word);
                return v;
            }
        auto start = pos;
        if (c == '-')
            ++pos;
        if (pos == text.size() || text[pos] < '0' || text[pos] > '9')
            throw std::runtime_error("Expected JSON value");
        if (text[pos] == '0')
            ++pos;
        else
            while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
                ++pos;
        if (pos < text.size() && text[pos] == '.') {
            ++pos;
            auto digits = pos;
            while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
                ++pos;
            if (digits == pos)
                throw std::runtime_error("Missing fraction");
        }
        if (pos < text.size() && (text[pos] == 'e' || text[pos] == 'E')) {
            ++pos;
            if (pos < text.size() && (text[pos] == '+' || text[pos] == '-'))
                ++pos;
            auto digits = pos;
            while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
                ++pos;
            if (digits == pos)
                throw std::runtime_error("Missing exponent");
        }
        double x = 0;
        auto r = std::from_chars(text.data() + start, text.data() + pos, x);
        if (r.ec != std::errc{} || !std::isfinite(x))
            throw std::runtime_error("Invalid number");
        return x;
    }

  public:
    explicit JsonParser(std::string_view s) : text(s) {
        if (s.size() > 64 * 1024 * 1024)
            throw std::runtime_error("JSON exceeds 64 MiB limit");
    }
    Json parse() {
        auto result = read(0);
        peek();
        if (pos != text.size()) // a NUL byte is data, not the end of the document
            throw std::runtime_error("Trailing JSON data");
        return result;
    }
};
} // namespace CyNodalGraphShader::detail
