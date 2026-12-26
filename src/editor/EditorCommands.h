// Text commands of the Edit menu, working on the selection of an editor.
#pragma once

#include <wx/stc/stc.h>

#include "editor/LanguageRegistry.h"

namespace zen {

// These work on the selected lines, or on the whole document without a selection.
enum class LineCommand {
    SortAscending, SortDescending, Reverse, RemoveDuplicates, RemoveEmpty,
    TrimTrailing, TrimLeading, TabsToSpaces, SpacesToTabs
};
void transformLines(wxStyledTextCtrl& editor, LineCommand command);

// Comments or uncomments the selected lines (or the current one).
// False when the language has no comment syntax.
bool toggleComment(wxStyledTextCtrl& editor, const Language& language);

enum class CaseCommand { Upper, Lower, Title, Invert };
void changeCase(wxStyledTextCtrl& editor, CaseCommand command);

void joinLines(wxStyledTextCtrl& editor);

constexpr int kBookmarkMarker = 1;
void toggleBookmark(wxStyledTextCtrl& editor, int line);
void gotoBookmark(wxStyledTextCtrl& editor, bool forward); // wraps around

struct TextSummary {
    std::size_t lines = 0, words = 0, characters = 0, bytes = 0, selected = 0;
};
TextSummary summarize(wxStyledTextCtrl& editor);

} // namespace zen
