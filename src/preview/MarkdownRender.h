// Markdown to the HTML body shown in the preview. UI independent.
#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace zen {

// Given the path written in the document, returns a data: URI, or "" if the
// image cannot be embedded.
using ImageLoader = std::function<std::string(const std::string& path)>;

// GitHub dialect with $math$. Raw HTML in the source is shown as text.
std::string renderMarkdown(std::string_view markdown, const ImageLoader& images = {});

std::string base64(std::string_view bytes);

// Replaces the src of local <img> tags produced by a renderer with data: URIs.
void embedImages(std::string& html, const ImageLoader& images);

} // namespace zen
