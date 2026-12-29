#include "i18n.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "fs_utils.h"

namespace i18n {
namespace {

using LangMap = std::map<std::string, std::string>;
std::map<std::string, LangMap> g_tables;
std::vector<std::string> g_order;
std::string g_lang = "es";

// ---------------------------------------------------------------------------
// Minimal JSON reader (objects, strings, and skipping of any other value)
// ---------------------------------------------------------------------------
struct JsonParser {
    const std::string& s;
    size_t p = 0;

    explicit JsonParser(const std::string& src) : s(src) {}

    void ws() {
        while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) ++p;
    }
    bool eof() { return p >= s.size(); }
    char peek() { return p < s.size() ? s[p] : '\0'; }
    bool eat(char c) {
        ws();
        if (p < s.size() && s[p] == c) {
            ++p;
            return true;
        }
        return false;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool hex4(unsigned& out) {
        if (p + 4 > s.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[p++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') out |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= static_cast<unsigned>(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parseString(std::string& out) {
        ws();
        if (peek() != '"') return false;
        ++p;
        out.clear();
        while (p < s.size()) {
            char c = s[p++];
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= s.size()) return false;
                char e = s[p++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned cp = 0;
                        if (!hex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u') {
                            p += 2;
                            unsigned lo = 0;
                            if (!hex4(lo)) return false;
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    // Skips any JSON value (object, array, string, number, literal).
    bool skipValue() {
        ws();
        if (eof()) return false;
        char c = peek();
        if (c == '"') {
            std::string tmp;
            return parseString(tmp);
        }
        if (c == '{') {
            ++p;
            if (eat('}')) return true;
            for (;;) {
                std::string k;
                if (!parseString(k)) return false;
                if (!eat(':')) return false;
                if (!skipValue()) return false;
                if (eat('}')) return true;
                if (!eat(',')) return false;
            }
        }
        if (c == '[') {
            ++p;
            if (eat(']')) return true;
            for (;;) {
                if (!skipValue()) return false;
                if (eat(']')) return true;
                if (!eat(',')) return false;
            }
        }
        // number / true / false / null
        size_t start = p;
        while (p < s.size() && (isalnum(static_cast<unsigned char>(s[p])) || s[p] == '-' || s[p] == '+' || s[p] == '.')) ++p;
        return p > start;
    }

    // Parses { "lang": { "key": "value", ... }, ... } and merges into g_tables.
    bool parseRoot() {
        if (!eat('{')) return false;
        if (eat('}')) return true;
        for (;;) {
            std::string lang;
            if (!parseString(lang)) return false;
            if (!eat(':')) return false;
            ws();
            if (peek() == '{') {
                ++p;
                if (g_tables.find(lang) == g_tables.end()) g_order.push_back(lang);
                g_tables[lang];
                if (!eat('}')) {
                    for (;;) {
                        std::string key;
                        if (!parseString(key)) return false;
                        if (!eat(':')) return false;
                        ws();
                        if (peek() == '"') {
                            std::string val;
                            if (!parseString(val)) return false;
                            if (!key.empty()) g_tables[lang][key] = val;
                        } else {
                            if (!skipValue()) return false;
                        }
                        if (eat('}')) break;
                        if (!eat(',')) return false;
                    }
                }
            } else {
                if (!skipValue()) return false;
            }
            if (eat('}')) return true;
            if (!eat(',')) return false;
        }
    }
};

const std::string kEmpty;

const std::string& lookup(const std::string& lang, const char* key) {
    auto lit = g_tables.find(lang);
    if (lit == g_tables.end()) return kEmpty;
    auto kit = lit->second.find(key);
    if (kit == lit->second.end()) return kEmpty;
    return kit->second;
}

}  // namespace

bool load_file(const std::string& path) {
    std::vector<uint8_t> data;
    if (!fsx::read_file(path, data) || data.empty()) return false;
    std::string text(reinterpret_cast<const char*>(data.data()), data.size());
    // Strip an UTF-8 BOM if present.
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);
    JsonParser parser(text);
    std::map<std::string, LangMap> backup = g_tables;
    std::vector<std::string> backupOrder = g_order;
    if (!parser.parseRoot()) {
        g_tables = backup;
        g_order = backupOrder;
        return false;
    }
    return true;
}

void reset() {
    g_tables.clear();
    g_order.clear();
}

void set_language(const std::string& code) {
    g_lang = code.empty() ? "es" : code;
}

const std::string& language() { return g_lang; }

bool has_language(const std::string& code) { return g_tables.find(code) != g_tables.end(); }

std::vector<std::string> languages() { return g_order; }

std::string language_name(const std::string& code) {
    const std::string& name = lookup(code, ("language.name." + code).c_str());
    if (!name.empty()) return name;
    std::string up = code;
    for (char& c : up) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return up;
}

const char* tr(const char* key) {
    if (!key) return "";
    const std::string& cur = lookup(g_lang, key);
    if (!cur.empty()) return cur.c_str();
    const std::string& es = lookup("es", key);
    if (!es.empty()) return es.c_str();
    const std::string& en = lookup("en", key);
    if (!en.empty()) return en.c_str();
    return key;
}

std::string trf(const char* key, ...) {
    const char* fmt = tr(key);
    char buf[1024];
    va_list ap;
    va_start(ap, key);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return std::string(buf);
}

}  // namespace i18n
