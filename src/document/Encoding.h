// Text encoding detection and conversion. UI independent.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace zen {

enum class Encoding { Utf8, Utf16Le, Utf16Be, Cp1252, Cp1258 };
enum class Eol { CrLf, Cr, Lf };

struct TextFormat {
    Encoding encoding = Encoding::Utf8;
    bool bom = false;
    bool operator==(const TextFormat&) const = default;
};

struct Detection {
    TextFormat format;
    bool binary = false;
};

Detection detect(std::string_view bytes);

// Number of BOM bytes at the start of `bytes` for this format (0 if none).
std::size_t bomLength(std::string_view bytes, Encoding encoding);

// File bytes -> UTF-8 (BOM removed). `lossy` is set when saving the result
// could not reproduce the original bytes.
std::string decode(std::string_view bytes, Encoding encoding, bool* lossy = nullptr);

// UTF-8 -> file bytes. Empty when some character does not exist in the target
// encoding; `badLine` then receives the 1-based line of the first one.
std::optional<std::string> encode(std::string_view utf8, TextFormat format,
                                  std::size_t* badLine = nullptr);

bool isValidUtf8(std::string_view bytes);
// Invalid bytes come through as their own value, so nothing is skipped.
std::u32string codePoints(std::string_view utf8);
Eol detectEol(std::string_view utf8, Eol fallback);

const char* displayName(TextFormat format);
const char* displayName(Eol eol);

} // namespace zen
