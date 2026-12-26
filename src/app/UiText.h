// UI strings are written in Vietnamese as UTF-8 literals.
#pragma once

#include <wx/string.h>

inline wxString U(const char* utf8) { return wxString::FromUTF8(utf8); }
