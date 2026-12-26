// Find and replace inside one editor.
#pragma once

#include <wx/string.h>

#include "search/FolderSearch.h"

class wxStyledTextCtrl;

namespace zen {

enum class Found { Yes, Wrapped, No, BadPattern };

Found findNext(wxStyledTextCtrl& editor, const SearchOptions& options, bool forward);

// Replaces the current match if the selection is one, then moves to the next.
Found replaceNext(wxStyledTextCtrl& editor, const SearchOptions& options, const wxString& with);

// One undo step. Returns the number of replacements, -1 for a broken pattern.
int replaceAll(wxStyledTextCtrl& editor, const SearchOptions& options, const wxString& with);

} // namespace zen
