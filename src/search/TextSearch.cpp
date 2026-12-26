#include "search/TextSearch.h"

#include <wx/stc/stc.h>

namespace zen {
namespace {

// Searches from `from` towards `to` (backwards when to < from).
int searchRange(wxStyledTextCtrl& editor, const SearchOptions& o, int from, int to)
{
    int flags = 0;
    if (o.matchCase) flags |= wxSTC_FIND_MATCHCASE;
    if (o.wholeWord) flags |= wxSTC_FIND_WHOLEWORD;
    if (o.regex) flags |= wxSTC_FIND_REGEXP | wxSTC_FIND_CXX11REGEX;
    editor.SetSearchFlags(flags);
    editor.SetStatus(wxSTC_STATUS_OK);
    editor.SetTargetStart(from);
    editor.SetTargetEnd(to);
    return editor.SearchInTarget(wxString::FromUTF8(o.text));
}

bool badPattern(wxStyledTextCtrl& editor) { return editor.GetStatus() == wxSTC_STATUS_WARN_REGEX; }

void show(wxStyledTextCtrl& editor, int start, int end)
{
    editor.EnsureVisibleEnforcePolicy(editor.LineFromPosition(start));
    editor.SetSelection(start, end);
    editor.EnsureCaretVisible();
}

} // namespace

Found findNext(wxStyledTextCtrl& editor, const SearchOptions& o, bool forward)
{
    if (o.text.empty()) return Found::No;
    const int length = editor.GetLength();
    const int from = forward ? editor.GetSelectionEnd() : editor.GetSelectionStart();
    int found = searchRange(editor, o, from, forward ? length : 0);
    // An empty match right at the caret would never move on.
    if (found >= 0 && editor.GetTargetStart() == editor.GetTargetEnd() &&
        editor.GetSelectionStart() == editor.GetSelectionEnd() && found == from) {
        const int next = forward ? editor.PositionAfter(from) : editor.PositionBefore(from);
        found = next == from ? -1 : searchRange(editor, o, next, forward ? length : 0);
    }
    Found result = Found::Yes;
    if (found < 0 && !badPattern(editor)) {
        found = searchRange(editor, o, forward ? 0 : length, forward ? length : 0);
        result = Found::Wrapped;
    }
    if (badPattern(editor)) return Found::BadPattern;
    if (found < 0) return Found::No;
    show(editor, editor.GetTargetStart(), editor.GetTargetEnd());
    return result;
}

Found replaceNext(wxStyledTextCtrl& editor, const SearchOptions& o, const wxString& with)
{
    const int start = editor.GetSelectionStart(), end = editor.GetSelectionEnd();
    if (!o.text.empty() && !editor.GetReadOnly() && searchRange(editor, o, start, end) == start &&
        editor.GetTargetEnd() == end) {
        if (o.regex) editor.ReplaceTargetRE(with);
        else editor.ReplaceTarget(with);
        editor.SetSelection(editor.GetTargetEnd(), editor.GetTargetEnd());
    }
    return findNext(editor, o, true);
}

int replaceAll(wxStyledTextCtrl& editor, const SearchOptions& o, const wxString& with)
{
    if (o.text.empty() || editor.GetReadOnly()) return 0;
    int count = 0, pos = 0;
    editor.BeginUndoAction();
    while (pos <= editor.GetLength()) {
        if (searchRange(editor, o, pos, editor.GetLength()) < 0) break;
        const bool empty = editor.GetTargetStart() == editor.GetTargetEnd();
        if (o.regex) editor.ReplaceTargetRE(with);
        else editor.ReplaceTarget(with);
        ++count;
        pos = editor.GetTargetEnd();
        if (empty) {
            if (pos >= editor.GetLength()) break;
            pos = editor.PositionAfter(pos);
        }
    }
    editor.EndUndoAction();
    return badPattern(editor) ? -1 : count;
}

} // namespace zen
