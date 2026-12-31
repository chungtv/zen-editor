#include "editor/EditorCommands.h"

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <wx/wxcrt.h>
#ifdef _WIN32
#include <windows.h>
#endif

namespace zen {
namespace {

// Case of one character. The C runtime on Windows only knows ASCII unless the
// locale is changed, so ask the system there (needed for Vietnamese).
struct CharCase {
#ifdef _WIN32
    static wchar_t upper(wchar_t c) { CharUpperBuffW(&c, 1); return c; }
    static wchar_t lower(wchar_t c) { CharLowerBuffW(&c, 1); return c; }
    static bool isLower(wchar_t c) { return IsCharLowerW(c) != 0; }
    static bool isWord(wchar_t c) { return IsCharAlphaNumericW(c) != 0; }
#else
    static wchar_t upper(wchar_t c) { return static_cast<wchar_t>(wxToupper(c)); }
    static wchar_t lower(wchar_t c) { return static_cast<wchar_t>(wxTolower(c)); }
    static bool isLower(wchar_t c) { return wxIslower(c) != 0; }
    static bool isWord(wchar_t c) { return wxIsalnum(c) != 0; }
#endif
};

std::string rangeText(wxStyledTextCtrl& e, int from, int to)
{
    const wxCharBuffer raw = e.GetTextRangeRaw(from, to);
    return std::string(raw.data(), static_cast<std::size_t>(to - from));
}

void replaceRange(wxStyledTextCtrl& e, int from, int to, const std::string& text)
{
    e.SetTargetStart(from);
    e.SetTargetEnd(to);
    e.ReplaceTargetRaw(text.data(), static_cast<int>(text.size()));
}

struct Lines {
    int from = 0, to = 0; // byte range, without the final line end
    std::vector<std::string> text;
    bool selection = false;
};

Lines selectedLines(wxStyledTextCtrl& e, bool wholeDocument)
{
    Lines lines;
    const int start = e.GetSelectionStart(), end = e.GetSelectionEnd();
    lines.selection = start != end;
    int first = e.LineFromPosition(start), last = e.LineFromPosition(end);
    if (!lines.selection && wholeDocument) {
        first = 0;
        last = e.GetLineCount() - 1;
    }
    // A selection ending at the start of a line does not include that line.
    if (last > first && (lines.selection || wholeDocument) &&
        e.PositionFromLine(last) == (lines.selection ? end : e.GetLength()))
        --last;
    lines.from = e.PositionFromLine(first);
    lines.to = e.GetLineEndPosition(last);
    for (int line = first; line <= last; ++line)
        lines.text.push_back(rangeText(e, e.PositionFromLine(line), e.GetLineEndPosition(line)));
    return lines;
}

void writeLines(wxStyledTextCtrl& e, const Lines& lines, const std::vector<std::string>& changed)
{
    if (changed == lines.text) return;
    const int mode = e.GetEOLMode();
    const char* eol = mode == wxSTC_EOL_CRLF ? "\r\n" : mode == wxSTC_EOL_CR ? "\r" : "\n";
    std::string text;
    for (std::size_t i = 0; i < changed.size(); ++i) {
        if (i) text += eol;
        text += changed[i];
    }
    replaceRange(e, lines.from, lines.to, text);
    if (lines.selection) e.SetSelection(lines.from, lines.from + static_cast<int>(text.size()));
}

std::string expandTabs(const std::string& line, int width)
{
    std::string out;
    int column = 0;
    for (char c : line) {
        if (c == '\t') {
            const int spaces = width - column % width;
            out.append(spaces, ' ');
            column += spaces;
        } else {
            out += c;
            // Continuation bytes of UTF-8 do not take a column.
            if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++column;
        }
    }
    return out;
}

std::string indentWithTabs(const std::string& line, int width)
{
    int column = 0;
    std::size_t i = 0;
    for (; i < line.size() && (line[i] == ' ' || line[i] == '\t'); ++i)
        column = line[i] == '\t' ? (column / width + 1) * width : column + 1;
    return std::string(column / width, '\t') + std::string(column % width, ' ') + line.substr(i);
}

struct CommentStyle { const char* open; const char* close; };

CommentStyle commentStyle(const Language& language)
{
    const std::string_view id = language.id;
    if (id == "php") return {"//", ""};
    if (id == "ini") return {";", ""};
    switch (language.lexer) {
    case Lexer::Cpp: case Lexer::Rust: case Lexer::Json: return {"//", ""};
    case Lexer::Python: case Lexer::Ruby: case Lexer::Bash: case Lexer::PowerShell:
    case Lexer::Yaml: case Lexer::Toml: case Lexer::Makefile: case Lexer::Props: return {"#", ""};
    case Lexer::Sql: return {"--", ""};
    case Lexer::Vb: return {"'", ""};
    case Lexer::Batch: return {"REM", ""};
    case Lexer::Latex: return {"%", ""};
    case Lexer::Css: return {"/*", "*/"};
    case Lexer::Html: case Lexer::Xml: case Lexer::Markdown: return {"<!--", "-->"};
    default: return {"", ""};
    }
}

} // namespace

void transformLines(wxStyledTextCtrl& e, LineCommand command)
{
    const Lines lines = selectedLines(e, true);
    std::vector<std::string> out = lines.text;
    switch (command) {
    case LineCommand::SortAscending: std::stable_sort(out.begin(), out.end()); break;
    case LineCommand::SortDescending: std::stable_sort(out.rbegin(), out.rend()); break;
    case LineCommand::Reverse: std::reverse(out.begin(), out.end()); break;
    case LineCommand::RemoveDuplicates: {
        std::set<std::string> seen;
        std::erase_if(out, [&seen](const std::string& line) { return !seen.insert(line).second; });
        break;
    }
    case LineCommand::RemoveEmpty:
        std::erase_if(out, [](const std::string& line) { return line.find_first_not_of(" \t") == std::string::npos; });
        break;
    case LineCommand::TrimTrailing:
        for (auto& line : out) line.erase(line.find_last_not_of(" \t") + 1);
        break;
    case LineCommand::TrimLeading:
        for (auto& line : out) line.erase(0, std::min(line.find_first_not_of(" \t"), line.size()));
        break;
    case LineCommand::TabsToSpaces:
        for (auto& line : out) line = expandTabs(line, std::max(1, e.GetTabWidth()));
        break;
    case LineCommand::SpacesToTabs:
        for (auto& line : out) line = indentWithTabs(line, std::max(1, e.GetTabWidth()));
        break;
    }
    writeLines(e, lines, out);
}

bool toggleComment(wxStyledTextCtrl& e, const Language& language)
{
    const CommentStyle style = commentStyle(language);
    const std::string open = style.open, close = style.close;
    if (open.empty()) return false;

    const Lines lines = selectedLines(e, false);
    bool commented = true;
    std::size_t indent = std::string::npos;
    for (const auto& line : lines.text) {
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        indent = std::min(indent, first);
        if (line.compare(first, open.size(), open) != 0) commented = false;
    }
    if (indent == std::string::npos) return true; // only blank lines

    std::vector<std::string> out = lines.text;
    for (auto& line : out) {
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        if (commented) {
            const bool space = first + open.size() < line.size() && line[first + open.size()] == ' ';
            line.erase(first, open.size() + (space ? 1 : 0));
            if (!close.empty()) {
                if (const auto end = line.rfind(close); end != std::string::npos) {
                    const std::size_t from = end > 0 && line[end - 1] == ' ' ? end - 1 : end;
                    line.erase(from, end + close.size() - from);
                }
            }
        } else {
            line.insert(indent, open + " ");
            if (!close.empty()) line += " " + close;
        }
    }
    writeLines(e, lines, out);
    return true;
}

void changeCase(wxStyledTextCtrl& e, CaseCommand command)
{
    // Each selection, last one first so that the others do not move.
    std::vector<std::pair<int, int>> ranges;
    for (int i = 0; i < e.GetSelections(); ++i)
        ranges.emplace_back(e.GetSelectionNStart(i), e.GetSelectionNEnd(i));
    std::sort(ranges.rbegin(), ranges.rend());

    e.BeginUndoAction();
    for (const auto& [start, end] : ranges) {
        if (start == end) continue;
        const std::string bytes = rangeText(e, start, end);
        std::wstring text = wxString::FromUTF8(bytes.data(), bytes.size()).ToStdWstring();
        if (text.empty()) continue; // not valid UTF-8

        bool inWord = false;
        for (wchar_t& c : text) {
            bool upper = command == CaseCommand::Upper;
            if (command == CaseCommand::Title) upper = !inWord;
            if (command == CaseCommand::Invert) upper = CharCase::isLower(c);
            inWord = CharCase::isWord(c) || c == L'\'';
            c = upper ? CharCase::upper(c) : CharCase::lower(c);
        }
        // Keep the string alive: utf8_str() may only point into it.
        const wxString changed(text);
        const auto utf8 = changed.utf8_str();
        replaceRange(e, start, end, std::string(utf8.data(), utf8.length()));
        if (ranges.size() == 1) e.SetSelection(start, start + static_cast<int>(utf8.length()));
    }
    e.EndUndoAction();
}

void joinLines(wxStyledTextCtrl& e)
{
    const int start = e.GetSelectionStart();
    int first = e.LineFromPosition(start), last = e.LineFromPosition(e.GetSelectionEnd());
    if (first == last) ++last;
    if (last >= e.GetLineCount()) return;
    e.SetTargetStart(e.PositionFromLine(first));
    e.SetTargetEnd(e.GetLineEndPosition(last));
    e.LinesJoin();
}

void toggleBookmark(wxStyledTextCtrl& e, int line)
{
    if (e.MarkerGet(line) & (1 << kBookmarkMarker)) e.MarkerDelete(line, kBookmarkMarker);
    else e.MarkerAdd(line, kBookmarkMarker);
}

void gotoBookmark(wxStyledTextCtrl& e, bool forward)
{
    const int mask = 1 << kBookmarkMarker;
    const int current = e.GetCurrentLine();
    int line = -1;
    if (forward) {
        line = e.MarkerNext(current + 1, mask);
        if (line < 0) line = e.MarkerNext(0, mask);
    } else {
        if (current > 0) line = e.MarkerPrevious(current - 1, mask);
        if (line < 0) line = e.MarkerPrevious(e.GetLineCount() - 1, mask);
    }
    if (line < 0) return;
    e.EnsureVisibleEnforcePolicy(line);
    e.GotoLine(line);
}

TextSummary summarize(wxStyledTextCtrl& e)
{
    TextSummary s;
    s.lines = e.GetLineCount();
    s.bytes = e.GetLength();
    bool inWord = false;
    const char* text = e.GetCharacterPointer();
    for (std::size_t i = 0; i < s.bytes; ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if ((c & 0xC0) != 0x80 && c != '\r' && c != '\n') ++s.characters;
        const bool space = c == ' ' || c == '\t' || c == '\r' || c == '\n';
        if (!space && !inWord) ++s.words;
        inWord = !space;
    }
    s.selected = e.CountCharacters(e.GetSelectionStart(), e.GetSelectionEnd());
    return s;
}

} // namespace zen
