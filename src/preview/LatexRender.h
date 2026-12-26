// An approximate, fast rendering of LaTeX for reading: headings, paragraphs,
// lists, simple tables and math. No TeX installation is involved.
#pragma once

#include <string>
#include <string_view>

#include "preview/MarkdownRender.h"

namespace zen {

// HTML body in the same form as renderMarkdown: math is left in <x-equation>.
// Everything taken from the source is escaped.
std::string renderLatex(std::string_view source, const ImageLoader& images = {});

} // namespace zen
