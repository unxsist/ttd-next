#include "wb/text.h"

#include <cstdio>

namespace wb {

bool TextScanner::next(TextLine& out) {
    while (p_ < end_) {
        out.tok.clear();
        ++line_;
        out.line_no = line_;
        const char* p = p_;
        while (p < end_ && *p != '\n') {
            const char c = *p;
            if (c == ' ' || c == '\t' || c == '\r') {
                ++p;
            } else if (c == '#') {
                while (p < end_ && *p != '\n') ++p;
            } else if (c == '"') {
                const char* start = ++p;
                while (p < end_ && *p != '"' && *p != '\n') ++p;
                out.tok.emplace_back(start, static_cast<std::size_t>(p - start));
                if (p < end_ && *p == '"') ++p;
            } else {
                const char* start = p;
                while (p < end_ && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') ++p;
                out.tok.emplace_back(start, static_cast<std::size_t>(p - start));
            }
        }
        p_ = (p < end_) ? p + 1 : p;
        if (!out.tok.empty()) return true;
    }
    return false;
}

bool parse_i64(std::string_view s, i64& out) {
    if (s.empty()) return false;
    std::size_t i = 0;
    bool neg = false;
    if (s[0] == '-' || s[0] == '+') {
        neg = s[0] == '-';
        i = 1;
    }
    if (i == s.size() || s.size() - i > 18) return false;
    i64 v = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    out = neg ? -v : v;
    return true;
}

bool parse_i32(std::string_view s, i32& out) {
    i64 v = 0;
    if (!parse_i64(s, v) || v < -2147483647 - 1 || v > 2147483647) return false;
    out = static_cast<i32>(v);
    return true;
}

bool parse_u32(std::string_view s, u32& out) {
    i64 v = 0;
    if (!parse_i64(s, v) || v < 0 || v > 4294967295ll) return false;
    out = static_cast<u32>(v);
    return true;
}

bool parse_hex_u64(std::string_view s, u64& out) {
    if (s.empty() || s.size() > 16) return false;
    u64 v = 0;
    for (const char c : s) {
        u64 d = 0;
        if (c >= '0' && c <= '9') d = static_cast<u64>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<u64>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = static_cast<u64>(c - 'A' + 10);
        else return false;
        v = (v << 4) | d;
    }
    out = v;
    return true;
}

void append_int(std::string& s, i64 v) {
    char buf[24];
    int n = 0;
    u64 u = v < 0 ? (~static_cast<u64>(v) + 1u) : static_cast<u64>(v);
    do {
        buf[n++] = static_cast<char>('0' + static_cast<int>(u % 10));
        u /= 10;
    } while (u != 0);
    if (v < 0) s.push_back('-');
    while (n > 0) s.push_back(buf[--n]);
}

void append_hex_u64(std::string& s, u64 v) {
    static const char digits[] = "0123456789abcdef";
    for (int shift = 60; shift >= 0; shift -= 4) s.push_back(digits[(v >> shift) & 15u]);
}

void append_quoted(std::string& s, std::string_view text) {
    s.push_back('"');
    for (const char c : text) s.push_back((c == '"' || c == '\n') ? '\'' : c);
    s.push_back('"');
}

bool text_error(std::string* err, int line_no, std::string_view message) {
    if (err != nullptr) {
        err->clear();
        if (line_no > 0) {
            err->append("line ");
            append_int(*err, line_no);
            err->append(": ");
        }
        err->append(message);
    }
    return false;
}

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996) // fopen: the "secure" CRT variants are not portable
#endif

bool read_file(const char* path, std::string& out) {
    out.clear();
    std::FILE* f = std::fopen(path, "rb");
    if (f == nullptr) return false;
    char buf[65536];
    for (;;) {
        const std::size_t n = std::fread(buf, 1, sizeof(buf), f);
        if (n == 0) break;
        out.append(buf, n);
    }
    const bool good = std::ferror(f) == 0;
    std::fclose(f);
    return good;
}

bool write_file(const char* path, const void* data, std::size_t n) {
    std::FILE* f = std::fopen(path, "wb");
    if (f == nullptr) return false;
    const std::size_t written = n == 0 ? 0 : std::fwrite(data, 1, n, f);
    const bool closed = std::fclose(f) == 0;
    return written == n && closed;
}

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace wb
