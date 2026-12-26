#include "preview/MarkdownRender.h"

#include <cctype>

#include <md4c-html.h>

namespace zen {
namespace {

std::string percentDecode(std::string_view s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::stoi(std::string(s.substr(i + 1, 2)), nullptr, 16));
            i += 2;
        } else if (s.substr(i).starts_with("&amp;")) {
            out += '&';
            i += 4;
        } else {
            out += s[i];
        }
    }
    return out;
}

// "http:", "data:" ... A single letter is a Windows drive, not a scheme.
bool hasScheme(std::string_view url)
{
    const auto colon = url.find(':');
    if (colon == std::string_view::npos || colon < 2) return false;
    for (char c : url.substr(0, colon))
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '+' && c != '-' && c != '.') return false;
    return true;
}

} // namespace

std::string base64(std::string_view in)
{
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < in.size(); i += 3) {
        unsigned v = 0;
        for (std::size_t k = 0; k < 3; ++k)
            v = (v << 8) | (i + k < in.size() ? static_cast<unsigned char>(in[i + k]) : 0);
        const std::size_t left = in.size() - i;
        out += table[(v >> 18) & 63];
        out += table[(v >> 12) & 63];
        out += left > 1 ? table[(v >> 6) & 63] : '=';
        out += left > 2 ? table[v & 63] : '=';
    }
    return out;
}

std::string renderMarkdown(std::string_view markdown, const ImageLoader& images)
{
    std::string html;
    md_html(markdown.data(), static_cast<MD_SIZE>(markdown.size()),
            [](const MD_CHAR* text, MD_SIZE size, void* out) {
                static_cast<std::string*>(out)->append(text, size);
            },
            &html, MD_DIALECT_GITHUB | MD_FLAG_NOHTML | MD_FLAG_LATEXMATHSPANS, 0);
    embedImages(html, images);
    return html;
}

void embedImages(std::string& html, const ImageLoader& images)
{
    if (!images) return;

    // Raw HTML is disabled, so every <img was produced by the renderer.
    const std::string_view tag = "<img src=\"";
    for (auto pos = html.find(tag); pos != std::string::npos; pos = html.find(tag, pos + 1)) {
        const auto start = pos + tag.size();
        const auto end = html.find('"', start);
        if (end == std::string::npos) break;
        const std::string url = html.substr(start, end - start);
        if (hasScheme(url)) continue; // remote images are blocked by the page policy
        const std::string data = images(percentDecode(url));
        if (!data.empty()) html.replace(start, end - start, data);
    }
}

} // namespace zen
