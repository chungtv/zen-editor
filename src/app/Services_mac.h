// The "Mở bằng ZenEditor" item in Finder's right-click menu. Finder offers no
// "Open With" for folders, so a macOS service is needed.
#pragma once

#include <functional>

#include <wx/arrstr.h>

namespace zen {

void registerFinderService(std::function<void(const wxArrayString&)> open);

} // namespace zen
