// Plain text data files (content, maps, replays). One statement per line,
// tokens separated by blanks, "double quotes" around text with spaces, and
// '#' starts a comment. No iostream, no locale, no exceptions.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "wb/types.h"

namespace wb {

struct TextLine {
    std::vector<std::string_view> tok; // views into the scanned buffer
    int line_no = 0;

    std::size_t size() const { return tok.size(); }
    std::string_view operator[](std::size_t i) const { return i < tok.size() ? tok[i] : std::string_view(); }
    bool is(std::string_view keyword) const { return !tok.empty() && tok[0] == keyword; }
};

class TextScanner {
public:
    TextScanner(const char* data, std::size_t n) : p_(data), end_(data + n) {}
    explicit TextScanner(std::string_view s) : p_(s.data()), end_(s.data() + s.size()) {}

    // Next non-empty line. Returns false at the end of the text.
    bool next(TextLine& out);
    int line_no() const { return line_; }

private:
    const char* p_;
    const char* end_;
    int line_ = 0;
};

bool parse_i64(std::string_view s, i64& out);
bool parse_i32(std::string_view s, i32& out);
bool parse_u32(std::string_view s, u32& out);
bool parse_hex_u64(std::string_view s, u64& out);

void append_int(std::string& s, i64 v);
void append_hex_u64(std::string& s, u64 v); // 16 lowercase hex digits
void append_quoted(std::string& s, std::string_view text);

// "line 12: message" style error helper. Returns false so callers can `return text_error(...)`.
bool text_error(std::string* err, int line_no, std::string_view message);

// Whole-file helpers for tools and tests (the library itself only takes buffers).
bool read_file(const char* path, std::string& out);
bool write_file(const char* path, const void* data, std::size_t n);

} // namespace wb
