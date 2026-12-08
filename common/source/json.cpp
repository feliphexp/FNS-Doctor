#include "fnsd/json.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fnsd::json {

Value Value::makeObject() { Value v; v.type = Type::Object; return v; }
Value Value::makeArray() { Value v; v.type = Type::Array; return v; }
Value Value::makeString(const std::string& str) { Value v; v.type = Type::String; v.s = str; return v; }
Value Value::makeNumber(double d) { Value v; v.type = Type::Number; v.n = d; return v; }
Value Value::makeBool(bool b) { Value v; v.type = Type::Bool; v.b = b; return v; }

const Value* Value::get(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i] == key) return &vals[i];
    return nullptr;
}

Value* Value::get(const std::string& key) {
    if (type != Type::Object) return nullptr;
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i] == key) return &vals[i];
    return nullptr;
}

Value& Value::set(const std::string& key, const Value& v) {
    if (type != Type::Object) { *this = makeObject(); }
    for (size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] == key) { vals[i] = v; return vals[i]; }
    }
    keys.push_back(key);
    vals.push_back(v);
    return vals.back();
}

bool Value::erase(const std::string& key) {
    for (size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] == key) {
            keys.erase(keys.begin() + i);
            vals.erase(vals.begin() + i);
            return true;
        }
    }
    return false;
}

std::string Value::str(const std::string& key, const std::string& def) const {
    const Value* v = get(key);
    if (!v) return def;
    if (v->type == Type::String) return v->s;
    if (v->type == Type::Number) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.0f", v->n);
        return buf;
    }
    return def;
}

double Value::num(const std::string& key, double def) const {
    const Value* v = get(key);
    if (!v) return def;
    if (v->type == Type::Number) return v->n;
    if (v->type == Type::String) return strtod(v->s.c_str(), nullptr);
    return def;
}

bool Value::boolean(const std::string& key, bool def) const {
    const Value* v = get(key);
    if (!v) return def;
    if (v->type == Type::Bool) return v->b;
    if (v->type == Type::Number) return v->n != 0.0;
    return def;
}

std::vector<std::string> Value::strList(const std::string& key) const {
    std::vector<std::string> out;
    const Value* v = get(key);
    if (!v) return out;
    if (v->type == Type::String) { out.push_back(v->s); return out; }
    if (v->type != Type::Array) return out;
    for (const auto& it : v->arr)
        if (it.type == Type::String) out.push_back(it.s);
    return out;
}

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------
namespace {

struct Parser {
    const char* p;
    const char* end;
    std::string err;
    int depth = 0;

    void skipWs() {
        while (p < end) {
            char c = *p;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { ++p; continue; }
            // Allow // line comments for user friendliness
            if (c == '/' && p + 1 < end && p[1] == '/') {
                while (p < end && *p != '\n') ++p;
                continue;
            }
            break;
        }
    }

    bool fail(const char* msg) {
        if (err.empty()) err = msg;
        return false;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool parseHex4(unsigned& out) {
        if (end - p < 4) return fail("escape \\u incompleto");
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++;
            out <<= 4;
            if (c >= '0' && c <= '9') out |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') out |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= (unsigned)(c - 'A' + 10);
            else return fail("hex invalido em \\u");
        }
        return true;
    }

    bool parseString(std::string& out) {
        if (p >= end || *p != '"') return fail("string esperada");
        ++p;
        out.clear();
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= end) break;
                char e = *p++;
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        unsigned cp = 0;
                        if (!parseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                            p += 2;
                            unsigned lo = 0;
                            if (!parseHex4(lo)) return false;
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return fail("escape invalido");
                }
            } else {
                out += c;
            }
        }
        return fail("string nao terminada");
    }

    bool parseValue(Value& v) {
        if (++depth > 64) return fail("profundidade excessiva");
        skipWs();
        if (p >= end) return fail("fim inesperado");
        char c = *p;
        bool ok = false;
        if (c == '{') {
            v = Value::makeObject();
            ++p;
            skipWs();
            if (p < end && *p == '}') { ++p; ok = true; }
            else {
                while (true) {
                    skipWs();
                    std::string key;
                    if (!parseString(key)) return false;
                    skipWs();
                    if (p >= end || *p != ':') return fail("':' esperado");
                    ++p;
                    Value child;
                    if (!parseValue(child)) return false;
                    v.keys.push_back(key);
                    v.vals.push_back(child);
                    skipWs();
                    if (p < end && *p == ',') {
                        ++p;
                        skipWs();
                        if (p < end && *p == '}') { ++p; ok = true; break; } // trailing comma
                        continue;
                    }
                    if (p < end && *p == '}') { ++p; ok = true; break; }
                    return fail("',' ou '}' esperado");
                }
            }
        } else if (c == '[') {
            v = Value::makeArray();
            ++p;
            skipWs();
            if (p < end && *p == ']') { ++p; ok = true; }
            else {
                while (true) {
                    Value child;
                    if (!parseValue(child)) return false;
                    v.arr.push_back(child);
                    skipWs();
                    if (p < end && *p == ',') {
                        ++p;
                        skipWs();
                        if (p < end && *p == ']') { ++p; ok = true; break; }
                        continue;
                    }
                    if (p < end && *p == ']') { ++p; ok = true; break; }
                    return fail("',' ou ']' esperado");
                }
            }
        } else if (c == '"') {
            v.type = Type::String;
            ok = parseString(v.s);
        } else if (c == 't' && end - p >= 4 && strncmp(p, "true", 4) == 0) {
            v = Value::makeBool(true); p += 4; ok = true;
        } else if (c == 'f' && end - p >= 5 && strncmp(p, "false", 5) == 0) {
            v = Value::makeBool(false); p += 5; ok = true;
        } else if (c == 'n' && end - p >= 4 && strncmp(p, "null", 4) == 0) {
            v = Value(); p += 4; ok = true;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            const char* start = p;
            while (p < end && (strchr("+-0123456789.eE", *p) != nullptr)) ++p;
            std::string num(start, p);
            v = Value::makeNumber(strtod(num.c_str(), nullptr));
            ok = true;
        } else {
            return fail("token invalido");
        }
        --depth;
        return ok;
    }
};

void escapeTo(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += (char)c;
                }
        }
    }
    out += '"';
}

void serializeTo(std::string& out, const Value& v, bool pretty, int indent) {
    auto nl = [&](int ind) {
        if (!pretty) return;
        out += '\n';
        out.append((size_t)ind * 2, ' ');
    };
    switch (v.type) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += v.b ? "true" : "false"; break;
        case Type::Number: {
            char buf[64];
            double iv = (double)(long long)v.n;
            if (iv == v.n) snprintf(buf, sizeof(buf), "%lld", (long long)v.n);
            else snprintf(buf, sizeof(buf), "%.6g", v.n);
            out += buf;
            break;
        }
        case Type::String: escapeTo(out, v.s); break;
        case Type::Array:
            out += '[';
            for (size_t i = 0; i < v.arr.size(); ++i) {
                if (i) out += ',';
                nl(indent + 1);
                serializeTo(out, v.arr[i], pretty, indent + 1);
            }
            if (!v.arr.empty()) nl(indent);
            out += ']';
            break;
        case Type::Object:
            out += '{';
            for (size_t i = 0; i < v.keys.size(); ++i) {
                if (i) out += ',';
                nl(indent + 1);
                escapeTo(out, v.keys[i]);
                out += pretty ? ": " : ":";
                serializeTo(out, v.vals[i], pretty, indent + 1);
            }
            if (!v.keys.empty()) nl(indent);
            out += '}';
            break;
    }
}

} // namespace

bool parse(const std::string& text, Value& out, std::string* err) {
    Parser ps;
    ps.p = text.data();
    ps.end = text.data() + text.size();
    // Skip UTF-8 BOM
    if (ps.end - ps.p >= 3 && (unsigned char)ps.p[0] == 0xEF && (unsigned char)ps.p[1] == 0xBB && (unsigned char)ps.p[2] == 0xBF)
        ps.p += 3;
    out = Value();
    bool ok = ps.parseValue(out);
    if (ok) {
        ps.skipWs();
        if (ps.p != ps.end) { ok = false; ps.err = "conteudo extra apos o JSON"; }
    }
    if (!ok && err) {
        size_t off = (size_t)(ps.p - text.data());
        size_t line = 1;
        for (size_t i = 0; i < off && i < text.size(); ++i) if (text[i] == '\n') ++line;
        char buf[160];
        snprintf(buf, sizeof(buf), "%s (linha %zu)", ps.err.c_str(), line);
        *err = buf;
    }
    return ok;
}

std::string serialize(const Value& v, bool pretty) {
    std::string out;
    serializeTo(out, v, pretty, 0);
    if (pretty) out += '\n';
    return out;
}

} // namespace fnsd::json
