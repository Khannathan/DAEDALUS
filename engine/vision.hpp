#pragma once
#include "director.hpp"
namespace view::director {
inline string b64(const string &src) {
    constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string out;
    out.reserve((src.size() + 2) / 3 * 4);
    unsigned bits = 0, n = 0;
    for (unsigned char ch : src) {
        bits = (bits << 8) | ch;
        n += 8;
        while (n >= 6) {
            n -= 6;
            out += digits[(bits >> n) & 63];
        }
    }
    if (n)
        out += digits[(bits << (6 - n)) & 63];
    while (out.size() % 4)
        out += '=';
    return out;
}
inline string jsonText(const string &raw) {
    string result = "\"";
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned char c : raw) {
        if (c < 32) {
            result += "\\u00";
            result += hex[c / 16];
            result += hex[c % 16];
        } else {
            if (c == '\\' || c == '"')
                result += '\\';
            result += char(c);
        }
    }
    return result + '"';
}
inline string claudeInput(const string &prompt, const vector<string> &images) {
    string request =
        R"({"type":"user","session_id":"","parent_tool_use_id":null,"message":{"role":"user","content":[)";
    for (auto &image : images) {
        check(image.size() > 8 && image.size() <= 5000000, "Invalid image size");
        request += R"({"type":"image","source":{"type":"base64","media_type":"image/png","data":")" +
                   b64(image) + "\"}},";
    }
    return request + R"({"type":"text","text":)" + jsonText(prompt) + "}]}}\n";
}
// Decode one JSON event. Only the final result event may supply a verdict.
struct EventReader {
    const string &s;
    size_t pos = 0;
    char peek() {
        while (pos < s.size() && std::isspace((unsigned char)s[pos]))
            ++pos;
        return pos == s.size() ? 0 : s[pos];
    }
    void take(char c) {
        check(peek() == c, "Invalid stream JSON");
        ++pos;
    }
    unsigned hex4() {
        unsigned n = 0;
        for (int i = 0; i < 4; i++) {
            auto d = string("0123456789abcdef").find(char(std::tolower((unsigned char)s.at(pos++))));
            check(d < 16, "Bad Unicode escape");
            n = n * 16 + unsigned(d);
        }
        return n;
    }
    string str() {
        take('"');
        string r;
        while (s.at(pos) != '"') {
            auto c = s.at(pos++);
            check((unsigned char)c >= 32, "Control character in stream");
            if (c != '\\') {
                r += c;
                continue;
            }
            c = s.at(pos++);
            if (c != 'u') {
                auto k = string("\"\\/bfnrt").find(c);
                check(k < 8, "Invalid JSON escape");
                r += "\"\\/\b\f\n\r\t"[k];
                continue;
            }
            unsigned n = hex4();
            if (n >= 0xd800 && n <= 0xdbff) {
                check(s.substr(pos, 2) == "\\u", "Missing surrogate");
                pos += 2;
                auto lo = hex4();
                check(lo >= 0xdc00 && lo <= 0xdfff, "Invalid surrogate");
                n = 65536 + ((n - 0xd800) << 10) + lo - 0xdc00;
            }
            check(n < 0xd800 || n > 0xdfff, "Invalid codepoint");
            if (n < 128)
                r += char(n);
            else {
                if (n < 2048)
                    r += char(192 | (n >> 6));
                else {
                    if (n < 65536)
                        r += char(224 | (n >> 12));
                    else {
                        r += char(240 | (n >> 18));
                        r += char(128 | ((n >> 12) & 63));
                    }
                    r += char(128 | ((n >> 6) & 63));
                }
                r += char(128 | (n & 63));
            }
        }
        ++pos;
        return r;
    }
    std::map<string, string> fields;
    void value(int depth = 0, const string &key = "") {
        check(depth < 80, "Deep event");
        auto c = peek();
        if (c == '{' || c == '[') {
            ++pos;
            char end = c == '{' ? '}' : ']';
            if (peek() != end)
                for (;;) {
                    string name;
                    if (c == '{') {
                        name = str();
                        take(':');
                    }
                    value(depth + 1, name);
                    if (peek() != ',')
                        break;
                    ++pos;
                }
            take(end);
            return;
        }
        string token;
        if (c == '"')
            token = str();
        else {
            auto i = pos;
            check(c != 0, "Truncated event");
            while (pos < s.size() && string(",}] \r\n\t").find(s[pos]) == string::npos)
                ++pos;
            check(pos > i, "Invalid value");
            token = s.substr(i, pos - i);
        }
        if (depth == 1 && (key == "type" || key == "subtype" || key == "result" || key == "is_error")) {
            check((key == "is_error" ? c != '"' : c == '"') && fields.emplace(key, token).second,
                  "Invalid event field");
        }
    }
};
inline string claudeReply(const string &data) {
    std::istringstream stream(data);
    string line, out;
    bool seen = false;
    while (std::getline(stream, line)) {
        EventReader reader{line, 0, {}};
        if (!reader.peek())
            continue;
        reader.value();
        check(!reader.peek(), "Trailing event data");
        auto &f = reader.fields;
        if (f["type"] == "result") {
            check(!seen && f["subtype"] == "success" && f["is_error"] == "false",
                  "Client reported failure or duplicate result");
            seen = true;
            out = f["result"];
        }
    }
    check(seen && !out.empty(), "Missing Claude Code result. See Files for diagnostics.");
    return out;
}
inline bool receipt(const string &reply, const string &codes) {
    std::istringstream lines(reply);
    string line;
    while (std::getline(lines, line))
        if (trim(line) == "# SEEN " + codes)
            return true;
    return false;
}
} // namespace view::director
