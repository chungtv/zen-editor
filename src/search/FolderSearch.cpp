#include "search/FolderSearch.h"

#include <cctype>
#include <regex>

#include "document/Encoding.h"
#include "document/FileIO.h"

namespace fs = std::filesystem;

namespace zen {
namespace {

constexpr std::uintmax_t kMaxFile = 5 * 1024 * 1024;
constexpr std::size_t kMaxRegexLine = 10000; // std::regex recurses on long input

// Lower case for the Latin ranges, which covers Vietnamese.
char32_t fold(char32_t c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
    if (((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177) || (c >= 0x1E00 && c <= 0x1EFF)) && c % 2 == 0)
        return c + 1;
    if (c == 0x1A0 || c == 0x1AF) return c + 1;
    return c;
}

bool isWord(char32_t c) { return c == '_' || (c < 128 ? std::isalnum(static_cast<int>(c)) != 0 : c >= 0xC0); }

std::wstring widen(const std::u32string& s)
{
    std::wstring out;
    for (char32_t c : s) out += static_cast<wchar_t>(sizeof(wchar_t) == 2 && c > 0xFFFF ? 0xFFFD : c);
    return out;
}

} // namespace

struct Matcher::Impl {
    SearchOptions options;
    std::u32string needle;
    std::wregex regex;
};

Matcher::Matcher(const SearchOptions& options) : m_impl(std::make_unique<Impl>())
{
    m_impl->options = options;
    m_impl->needle = codePoints(options.text);
    if (!options.matchCase)
        for (auto& c : m_impl->needle) c = fold(c);
    m_valid = !m_impl->needle.empty();
    if (m_valid && options.regex) {
        try {
            std::wstring pattern = widen(codePoints(options.text));
            if (options.wholeWord) pattern = L"\\b(?:" + pattern + L")\\b";
            auto flags = std::regex_constants::ECMAScript;
            if (!options.matchCase) flags |= std::regex_constants::icase;
            m_impl->regex.assign(pattern, flags);
        } catch (const std::regex_error&) {
            m_valid = false;
        }
    }
}

Matcher::~Matcher() = default;

bool Matcher::matches(std::string_view line) const
{
    if (!m_valid) return false;
    std::u32string text = codePoints(line);
    const auto& o = m_impl->options;
    if (o.regex) {
        if (text.size() > kMaxRegexLine) return false;
        try {
            return std::regex_search(widen(text), m_impl->regex);
        } catch (const std::regex_error&) {
            return false;
        }
    }
    if (!o.matchCase)
        for (auto& c : text) c = fold(c);
    const auto& needle = m_impl->needle;
    for (auto pos = text.find(needle); pos != std::u32string::npos; pos = text.find(needle, pos + 1)) {
        const auto end = pos + needle.size();
        if (!o.wholeWord || ((pos == 0 || !isWord(text[pos - 1])) && (end == text.size() || !isWord(text[end]))))
            return true;
    }
    return false;
}

bool isSkippedFolder(std::string_view name)
{
    for (std::string_view skip : {"node_modules", "bin", "obj", "build", "dist", "target", "__pycache__"})
        if (name == skip) return true;
    return name.starts_with(".");
}

SearchResult searchFolder(const fs::path& root, const SearchOptions& options,
                          const std::atomic<bool>& cancel, std::size_t limit)
{
    SearchResult result;
    const Matcher matcher(options);
    if (!matcher.valid()) return result;

    std::error_code ec;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    const fs::recursive_directory_iterator end;
    for (; !ec && it != end && !cancel; it.increment(ec)) {
        const fs::path& path = it->path();
        const auto u8name = path.filename().u8string();
        const std::string name(u8name.begin(), u8name.end());
        std::error_code entry;
        if (it->is_directory(entry)) {
            if (isSkippedFolder(name)) it.disable_recursion_pending();
            continue;
        }
        if (name.starts_with(".") || !it->is_regular_file(entry) || it->file_size(entry) > kMaxFile)
            continue;

        std::string bytes;
        if (!readFile(path, bytes).empty()) continue;
        const Detection found = detect(bytes);
        if (found.binary) continue;
        const std::string text = decode(bytes, found.format.encoding);
        ++result.filesSearched;

        int number = 0;
        for (std::size_t pos = 0; pos < text.size() && !cancel;) {
            auto next = text.find_first_of("\r\n", pos);
            if (next == std::string::npos) next = text.size();
            std::string_view line(text.data() + pos, next - pos);
            ++number;
            if (matcher.matches(line)) {
                if (result.matches.size() >= limit) {
                    result.truncated = true;
                    return result;
                }
                const auto first = line.find_first_not_of(" \t");
                if (first != std::string_view::npos) line.remove_prefix(first);
                std::size_t cut = std::min<std::size_t>(line.size(), 200);
                while (cut < line.size() && (line[cut] & 0xC0) == 0x80) --cut;
                result.matches.push_back({path, number, std::string(line.substr(0, cut))});
            }
            pos = next + 1;
            if (next + 1 < text.size() && text[next] == '\r' && text[next + 1] == '\n') ++pos;
        }
    }
    return result;
}

} // namespace zen
