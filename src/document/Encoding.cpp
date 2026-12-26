#include "document/Encoding.h"

#include <algorithm>
#include <unordered_map>

#include "document/CodePages.h"

namespace zen {
namespace {

// Decodes one code point at `i`. Surrogates are accepted (WTF-8) so that broken
// UTF-16 files survive a round trip. Returns false on malformed input.
bool nextCodePoint(std::string_view s, std::size_t& i, char32_t& out)
{
    const auto b0 = static_cast<unsigned char>(s[i]);
    int extra;
    char32_t cp, min;
    if (b0 < 0x80) { out = b0; ++i; return true; }
    if ((b0 & 0xE0) == 0xC0) { extra = 1; cp = b0 & 0x1F; min = 0x80; }
    else if ((b0 & 0xF0) == 0xE0) { extra = 2; cp = b0 & 0x0F; min = 0x800; }
    else if ((b0 & 0xF8) == 0xF0) { extra = 3; cp = b0 & 0x07; min = 0x10000; }
    else return false;
    if (i + extra >= s.size()) return false;
    for (int k = 1; k <= extra; ++k) {
        const auto b = static_cast<unsigned char>(s[i + k]);
        if ((b & 0xC0) != 0x80) return false;
        cp = (cp << 6) | (b & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF) return false;
    i += extra + 1;
    out = cp;
    return true;
}

void appendUtf8(std::string& out, char32_t cp)
{
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

const char16_t* codePage(Encoding e) { return e == Encoding::Cp1258 ? kCp1258 : kCp1252; }

} // namespace

std::u32string codePoints(std::string_view s)
{
    std::u32string out;
    out.reserve(s.size());
    std::size_t i = 0;
    char32_t cp;
    while (i < s.size()) {
        if (nextCodePoint(s, i, cp)) out += cp;
        else out += static_cast<unsigned char>(s[i++]);
    }
    return out;
}

bool isValidUtf8(std::string_view s)
{
    std::size_t i = 0;
    char32_t cp;
    while (i < s.size()) {
        if (static_cast<unsigned char>(s[i]) < 0x80) { ++i; continue; }
        if (!nextCodePoint(s, i, cp) || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    }
    return true;
}

std::size_t bomLength(std::string_view bytes, Encoding encoding)
{
    switch (encoding) {
    case Encoding::Utf8: return bytes.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    case Encoding::Utf16Le: return bytes.starts_with("\xFF\xFE") ? 2 : 0;
    case Encoding::Utf16Be: return bytes.starts_with("\xFE\xFF") ? 2 : 0;
    default: return 0;
    }
}

Detection detect(std::string_view bytes)
{
    for (auto e : {Encoding::Utf8, Encoding::Utf16Le, Encoding::Utf16Be})
        if (bomLength(bytes, e)) return {{e, true}, false};

    if (bytes.find('\0') != std::string_view::npos) {
        // UTF-16 without BOM: mostly-ASCII text has NULs on one side only.
        const std::size_t n = std::min<std::size_t>(bytes.size(), 4096) & ~std::size_t{1};
        std::size_t even = 0, odd = 0;
        for (std::size_t i = 0; i < n; i += 2) {
            even += bytes[i] == '\0';
            odd += bytes[i + 1] == '\0';
        }
        if (bytes.size() % 2 == 0) {
            if (odd > n / 8 && even == 0) return {{Encoding::Utf16Le, false}, false};
            if (even > n / 8 && odd == 0) return {{Encoding::Utf16Be, false}, false};
        }
        return {{isValidUtf8(bytes) ? Encoding::Utf8 : Encoding::Cp1252, false}, true};
    }
    return {{isValidUtf8(bytes) ? Encoding::Utf8 : Encoding::Cp1252, false}, false};
}

std::string decode(std::string_view bytes, Encoding encoding, bool* lossy)
{
    if (lossy) *lossy = false;
    bytes.remove_prefix(bomLength(bytes, encoding));
    if (encoding == Encoding::Utf8) return std::string(bytes);

    std::string out;
    out.reserve(bytes.size() + bytes.size() / 4);
    if (encoding == Encoding::Cp1252 || encoding == Encoding::Cp1258) {
        const char16_t* table = codePage(encoding);
        for (unsigned char b : bytes) appendUtf8(out, b < 0x80 ? b : table[b - 0x80]);
        return out;
    }

    const bool le = encoding == Encoding::Utf16Le;
    auto unit = [&](std::size_t i) -> char16_t {
        const auto a = static_cast<unsigned char>(bytes[i]);
        const auto b = static_cast<unsigned char>(bytes[i + 1]);
        return static_cast<char16_t>(le ? a | (b << 8) : (a << 8) | b);
    };
    std::size_t i = 0;
    for (; i + 1 < bytes.size(); i += 2) {
        char32_t cp = unit(i);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 3 < bytes.size()) {
            const char16_t low = unit(i + 2);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                i += 2;
            }
        }
        appendUtf8(out, cp);
    }
    if (i < bytes.size() && lossy) *lossy = true; // odd trailing byte
    return out;
}

std::optional<std::string> encode(std::string_view utf8, TextFormat format, std::size_t* badLine)
{
    std::string out;
    if (format.encoding == Encoding::Utf8) {
        out.reserve(utf8.size() + 3);
        if (format.bom) out = "\xEF\xBB\xBF";
        out += utf8;
        return out;
    }

    std::size_t line = 1;
    auto fail = [&]() -> std::optional<std::string> {
        if (badLine) *badLine = line;
        return std::nullopt;
    };
    const bool utf16 = format.encoding == Encoding::Utf16Le || format.encoding == Encoding::Utf16Be;
    const bool le = format.encoding == Encoding::Utf16Le;
    auto put = [&](char16_t u) {
        const char lo = static_cast<char>(u & 0xFF), hi = static_cast<char>(u >> 8);
        out += le ? lo : hi;
        out += le ? hi : lo;
    };

    std::unordered_map<char32_t, char> reverse;
    if (utf16) {
        out.reserve(utf8.size() * 2 + 2);
        if (format.bom) put(0xFEFF);
    } else {
        const char16_t* table = codePage(format.encoding);
        for (int i = 0; i < 128; ++i) reverse.emplace(static_cast<char32_t>(table[i]), static_cast<char>(0x80 + i));
    }

    std::size_t i = 0;
    while (i < utf8.size()) {
        char32_t cp;
        if (!nextCodePoint(utf8, i, cp)) return fail();
        if (cp == '\n') ++line;
        if (utf16) {
            if (cp < 0x10000) {
                put(static_cast<char16_t>(cp));
            } else {
                put(static_cast<char16_t>(0xD800 + ((cp - 0x10000) >> 10)));
                put(static_cast<char16_t>(0xDC00 + ((cp - 0x10000) & 0x3FF)));
            }
            continue;
        }
        if (cp < 0x80) { out += static_cast<char>(cp); continue; }
        if (auto it = reverse.find(cp); it != reverse.end()) { out += it->second; continue; }
        if (format.encoding != Encoding::Cp1258) return fail();
        const auto* split = std::find_if(std::begin(kCp1258Split), std::end(kCp1258Split),
                                         [cp](const ToneSplit& s) { return static_cast<char32_t>(s.composed) == cp; });
        if (split == std::end(kCp1258Split)) return fail();
        out += split->base < 0x80 ? static_cast<char>(split->base) : reverse.at(split->base);
        out += reverse.at(split->tone);
    }
    return out;
}

Eol detectEol(std::string_view text, Eol fallback)
{
    std::size_t crlf = 0, cr = 0, lf = 0;
    const std::size_t n = std::min<std::size_t>(text.size(), 1 << 20);
    for (std::size_t i = 0; i < n; ++i) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') { ++crlf; ++i; }
            else ++cr;
        } else if (text[i] == '\n') {
            ++lf;
        }
    }
    if (!crlf && !cr && !lf) return fallback;
    if (crlf >= lf && crlf >= cr) return Eol::CrLf;
    return lf >= cr ? Eol::Lf : Eol::Cr;
}

const char* displayName(TextFormat f)
{
    switch (f.encoding) {
    case Encoding::Utf8: return f.bom ? "UTF-8 BOM" : "UTF-8";
    case Encoding::Utf16Le: return "UTF-16 LE";
    case Encoding::Utf16Be: return "UTF-16 BE";
    case Encoding::Cp1252: return "Windows-1252";
    case Encoding::Cp1258: return "Windows-1258";
    }
    return "?";
}

const char* displayName(Eol eol)
{
    switch (eol) {
    case Eol::CrLf: return "CRLF";
    case Eol::Cr: return "CR";
    case Eol::Lf: return "LF";
    }
    return "?";
}

} // namespace zen
