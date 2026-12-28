#pragma once

using Bytes = std::vector<uint8_t>;

namespace text {

std::wstring wide(std::string_view s);
std::string narrow(std::wstring_view s);
std::string_view trim(std::string_view s);
bool iequals(std::string_view a, std::string_view b);
std::string lower(std::string_view s);
std::string replace_all(std::string s, std::string_view from, std::string_view to);
std::vector<std::string> split_whitespace(std::string_view s);
std::optional<uint32_t> parse_u32(std::string_view s);
std::string fixed(double v, int decimals);
std::string pad2(uint32_t v);
void pop_char(std::string& s);
void append_code_point(std::string& s, uint32_t cp);

}

using text::narrow;
using text::wide;