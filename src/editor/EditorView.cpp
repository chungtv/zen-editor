#include "editor/EditorView.h"

#include <algorithm>
#include <cstring>

#include <wx/filename.h>
#include <wx/settings.h>

#include "editor/EditorCommands.h"
#include "editor/Theme.h"
#include "preview/PdfView.h"

namespace zen {
namespace {

constexpr int kSciCreateDocument = 2375; // wxSTC has no overload with options

Eol platformEol()
{
#ifdef _WIN32
    return Eol::CrLf;
#else
    return Eol::Lf;
#endif
}

bool systemIsDark() { return wxSystemSettings::GetAppearance().IsDark(); }

const Language& languageFor(const wxString& path, std::string_view firstLine)
{
    // Keep the string alive: utf8_str() may only point into it.
    const wxString fileName = wxFileName(path).GetFullName();
    const wxScopedCharBuffer utf8 = fileName.utf8_str();
    return detectLanguage({utf8.data(), utf8.length()}, firstLine);
}

} // namespace

std::filesystem::path toPath(const wxString& path)
{
#ifdef _WIN32
    return std::filesystem::path(path.ToStdWstring());
#else
    const wxScopedCharBuffer utf8 = path.utf8_str();
    return std::filesystem::path(std::string(utf8.data(), utf8.length()));
#endif
}

EditorView::EditorView(wxWindow* parent, int untitledNumber)
    : wxStyledTextCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_untitled(untitledNumber)
{
#ifdef __WXMSW__
    // The default GDI drawing gives thin, jagged text (no anti-aliasing with
    // Courier New, for one). DirectWrite draws ClearType as Notepad++ does.
    SetTechnology(wxSTC_TECHNOLOGY_DIRECTWRITE);
    SetFontQuality(wxSTC_EFF_QUALITY_LCD_OPTIMIZED);
#endif
    SetCodePage(wxSTC_CP_UTF8);
    SetEOLMode(static_cast<int>(platformEol())); // Eol matches SC_EOL_* values
    SetMarginType(0, wxSTC_MARGIN_NUMBER);
    SetMarginType(1, wxSTC_MARGIN_SYMBOL);
    SetMarginMask(1, wxSTC_MASK_FOLDERS);
    SetMarginSensitive(1, true);
    MarkerDefine(wxSTC_MARKNUM_FOLDEROPEN, wxSTC_MARK_BOXMINUS);
    MarkerDefine(wxSTC_MARKNUM_FOLDER, wxSTC_MARK_BOXPLUS);
    MarkerDefine(wxSTC_MARKNUM_FOLDERSUB, wxSTC_MARK_VLINE);
    MarkerDefine(wxSTC_MARKNUM_FOLDERTAIL, wxSTC_MARK_LCORNER);
    MarkerDefine(wxSTC_MARKNUM_FOLDEREND, wxSTC_MARK_BOXPLUSCONNECTED);
    MarkerDefine(wxSTC_MARKNUM_FOLDEROPENMID, wxSTC_MARK_BOXMINUSCONNECTED);
    MarkerDefine(wxSTC_MARKNUM_FOLDERMIDTAIL, wxSTC_MARK_TCORNER);
    // Bookmarks, in their own margin.
    SetMarginType(2, wxSTC_MARGIN_SYMBOL);
    SetMarginMask(2, 1 << kBookmarkMarker);
    SetMarginSensitive(2, true);
    SetMarginWidth(2, FromDIP(12));
    SetMultipleSelection(true);
    SetAdditionalSelectionTyping(true);
    SetMultiPaste(wxSTC_MULTIPASTE_EACH);
    SetVirtualSpaceOptions(wxSTC_VS_RECTANGULARSELECTION);
    SetScrollWidth(1);
    SetScrollWidthTracking(true);
    SetTabWidth(editorPrefs().tabWidth);
    SetIndent(editorPrefs().tabWidth);
    SetUseTabs(!editorPrefs().useSpaces);
    SetBackSpaceUnIndents(true);
    refreshTheme();
    updateLineMargin();

    Bind(wxEVT_STC_UPDATEUI, &EditorView::onUpdateUI, this);
    Bind(wxEVT_STC_ZOOM, [this](wxStyledTextEvent& event) {
        m_marginDigits = 0; // the number margin must be measured again
        updateLineMargin();
        event.Skip();
    });
    Bind(wxEVT_STC_MODIFIED, &EditorView::onModified, this);
    Bind(wxEVT_STC_CHARADDED, &EditorView::onCharAdded, this);
    Bind(wxEVT_STC_MARGINCLICK, &EditorView::onMarginClick, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        if (m_pdf) m_pdf->SetSize(GetClientSize());
        event.Skip();
    });
}

void EditorView::SetFocus()
{
    if (m_pdf) m_pdf->SetFocus();
    else wxStyledTextCtrl::SetFocus();
}

bool EditorView::loadPdf(const wxString& path, wxString& error)
{
    PdfView* view = m_pdf ? m_pdf : new PdfView(this);
    const FileStamp stamp = stampOf(toPath(path));
    if (!view->load(path)) {
        if (!m_pdf) view->Destroy();
        error = wxString::FromUTF8("File PDF bị hỏng hoặc không đọc được.");
        return false;
    }
    m_pdf = view;
    m_pdf->SetSize(GetClientSize());
    m_path = path;
    m_format = {};
    m_binary = true; // never written back from the editor
    m_stamp = stamp;
    m_noticed = stamp;
    m_formatChanged = false;
    setText({}, false);
    setLanguage(plainText());
    SetReadOnly(true);
    return true;
}

wxString EditorView::name() const
{
    if (!m_path.empty()) return wxFileName(m_path).GetFullName();
    return wxString::Format(wxString::FromUTF8("Mới %d"), m_untitled);
}

wxString EditorView::tabTitle() const
{
    return isModified() ? wxString::FromUTF8("● ") + name() : name();
}

bool EditorView::load(const wxString& path, wxString& error, const Encoding* forced)
{
    const auto file = toPath(path);
    if (isPdfFile(file)) return loadPdf(path, error);
    const FileStamp stamp = stampOf(file);
    std::string bytes;
    if (const std::string message = readFile(file, bytes); !message.empty()) {
        error = wxString::FromUTF8(message.c_str());
        return false;
    }

    Detection found = detect(bytes);
    if (forced) {
        found.format = {*forced, bomLength(bytes, *forced) > 0};
        found.binary = false;
    }

    // UTF-8 is used in place to avoid a second copy of large files.
    bool lossy = false;
    std::string converted;
    std::string_view text(bytes);
    if (found.format.encoding == Encoding::Utf8) {
        text.remove_prefix(bomLength(bytes, Encoding::Utf8));
    } else {
        converted = decode(bytes, found.format.encoding, &lossy);
        text = converted;
    }

    if (m_pdf) {
        m_pdf->Destroy();
        m_pdf = nullptr;
    }
    m_path = path;
    m_format = found.format;
    m_binary = found.binary || lossy;
    m_stamp = stamp;
    m_noticed = stamp;
    m_formatChanged = false;
    setText(text, text.size() > kLargeFile);

    const auto firstLine = text.substr(0, std::min(text.find('\n'), std::size_t{512}));
    setLanguage(languageFor(path, firstLine));
    SetEOLMode(static_cast<int>(detectEol(text, platformEol())));
    detectIndentation(text);
    SetReadOnly(m_binary);
    updateLineMargin();
    return true;
}

void EditorView::setText(std::string_view utf8, bool large)
{
    const int mask = GetModEventMask();
    SetModEventMask(0); // otherwise wx copies all inserted text into an event
    SetReadOnly(false);

    if (large != m_large) {
        const int options = large ? wxSTC_DOCUMENTOPTION_STYLES_NONE : wxSTC_DOCUMENTOPTION_DEFAULT;
        void* doc = reinterpret_cast<void*>(SendMsg(kSciCreateDocument, utf8.size() + 1, options));
        SetDocPointer(doc);
        ReleaseDocument(doc);
        SetCodePage(wxSTC_CP_UTF8);
        m_large = large;
    }
    if (large) SetWrapMode(wxSTC_WRAP_NONE);

    SetUndoCollection(false);
    ClearAll();
    Allocate(static_cast<int>(utf8.size()) + 1);
    AddTextRaw(utf8.data(), static_cast<int>(utf8.size()));
    SetUndoCollection(true);
    EmptyUndoBuffer();
    SetSavePoint();
    GotoPos(0);
    SetModEventMask(mask);
}

void EditorView::detectIndentation(std::string_view text)
{
    int tabs = 0, spaces = 0, two = 0, lines = 0;
    for (std::size_t pos = 0; pos < text.size() && lines < 500; ++lines) {
        if (text[pos] == '\t') {
            ++tabs;
        } else if (text[pos] == ' ') {
            std::size_t n = 0;
            while (pos + n < text.size() && text[pos + n] == ' ') ++n;
            if (n >= 2) { ++spaces; two += n % 4 == 2; }
        }
        const auto next = text.find('\n', pos);
        if (next == std::string_view::npos) break;
        pos = next + 1;
    }
    const EditorPrefs& prefs = editorPrefs();
    SetTabWidth(prefs.tabWidth);
    if (tabs == 0 && spaces == 0) {
        SetUseTabs(!prefs.useSpaces);
        SetIndent(prefs.tabWidth);
    } else if (tabs > spaces) {
        SetUseTabs(true);
        SetIndent(prefs.tabWidth);
    } else {
        SetUseTabs(false);
        SetIndent(two * 5 > spaces ? 2 : 4);
    }
}

std::string_view EditorView::textView()
{
    // GetCharacterPointer avoids copying the whole document.
    return {GetCharacterPointer(), static_cast<std::size_t>(GetLength())};
}

void EditorView::restoreUnsaved(std::string_view utf8, const FileStamp& basedOn, bool formatChanged,
                                TextFormat format, Eol eolMode)
{
    if (textView() != utf8) {
        SetTargetStart(0);
        SetTargetEnd(GetLength());
        ReplaceTargetRaw(utf8.data(), static_cast<int>(utf8.size()));
    }
    m_format = format;
    m_formatChanged = formatChanged;
    SetEOLMode(static_cast<int>(eolMode));
    m_stamp = basedOn;
    m_noticed = basedOn;
}

void EditorView::onModified(wxStyledTextEvent& event)
{
    if (event.GetModificationType() & (wxSTC_MOD_INSERTTEXT | wxSTC_MOD_DELETETEXT)) ++m_revision;
    // Text pasted or dropped as the whole content of a new tab. The lexer must
    // not be changed while Scintilla is still reporting the change.
    if ((event.GetModificationType() & wxSTC_MOD_INSERTTEXT) && m_path.empty() && !m_languageChosen &&
        event.GetLength() >= 12 && event.GetLength() == GetLength())
        CallAfter(&EditorView::guessFromContent);
    event.Skip();
}

bool EditorView::save(const wxString& path, wxString& error)
{
    if (m_pdf) {
        // "Save as" of a PDF copies the file.
        const auto from = toPath(m_path), to = toPath(path);
        std::error_code ec;
        if (std::filesystem::equivalent(from, to, ec)) return true;
        std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            error = wxString::FromUTF8("Không chép được file PDF.");
            return false;
        }
        m_path = path;
        m_stamp = stampOf(to);
        m_noticed = m_stamp;
        return true;
    }
    std::size_t badLine = 0;
    const auto bytes = encode(textView(), m_format, &badLine);
    if (!bytes) {
        error = wxString::Format(
            wxString::FromUTF8("Dòng %zu có ký tự không lưu được bằng %s. Hãy đổi sang UTF-8 rồi lưu."),
            badLine, displayName(m_format));
        return false;
    }
    const auto file = toPath(path);
    if (const std::string message = writeFile(file, *bytes); !message.empty()) {
        error = wxString::FromUTF8(message.c_str());
        return false;
    }

    const bool renamed = path != m_path;
    m_path = path;
    m_stamp = stampOf(file);
    m_noticed = m_stamp;
    m_formatChanged = false;
    SetSavePoint();
    if (renamed) {
        const Language& detected = languageFor(path, {});
        if (&detected != &plainText()) setLanguage(detected);
    }
    return true;
}

void EditorView::setNewPath(const wxString& path)
{
    m_path = path;
    setLanguage(languageFor(path, {}));
}

bool EditorView::changedOnDisk() const
{
    return !m_path.empty() && m_stamp.exists && stampOf(toPath(m_path)) != m_stamp;
}

bool EditorView::noticeDiskChange()
{
    if (m_path.empty() || !m_stamp.exists) return false;
    const FileStamp now = stampOf(toPath(m_path));
    if (now == m_stamp || now == m_noticed) return false;
    m_noticed = now;
    return true;
}

void EditorView::setFormat(TextFormat format)
{
    if (m_pdf || format == m_format) return;
    m_format = format;
    m_formatChanged = true;
    ++m_revision;
}

Eol EditorView::eol() const { return static_cast<Eol>(GetEOLMode()); }

void EditorView::setEol(Eol eol)
{
    if (GetReadOnly()) return;
    SetEOLMode(static_cast<int>(eol));
    ConvertEOLs(static_cast<int>(eol));
}

void EditorView::guessFromContent()
{
    if (!m_path.empty() || m_languageChosen || m_large) return;
    const Language& guess = guessLanguage(textView());
    if (&guess == m_language) return;
    setLanguage(guess);
    if (onLanguageGuessed) onLanguageGuessed();
}

void EditorView::chooseLanguage(const Language& language)
{
    m_languageChosen = true;
    setLanguage(language);
}

void EditorView::setLanguage(const Language& language)
{
    m_language = &language;
    refreshTheme();
}

void EditorView::refreshTheme()
{
    const Lexer lexer = m_large ? Lexer::None : m_language->lexer;
    SetLexer(scintillaLexer(lexer));
    for (int set = 0; set < 9; ++set) SetKeyWords(set, wxString());
    if (!m_large)
        for (const auto& keywords : m_language->keywords) SetKeyWords(keywords.set, keywords.words);
    SetProperty("fold", m_large ? "0" : "1");
    SetProperty("fold.compact", "0");
    SetProperty("fold.html", "1");
    SetProperty("lexer.cpp.track.preprocessor", "0");
    SetProperty("lexer.cpp.backquoted.strings", "1");
    applyTheme(*this, lexer, systemIsDark());
    MarkerDefine(kBookmarkMarker, wxSTC_MARK_CIRCLE, wxColour(0xF4, 0x77, 0x21), wxColour(0xF4, 0x77, 0x21));
    SetMarginWidth(1, m_large || lexer == Lexer::None ? 0 : FromDIP(14));
    m_marginDigits = 0;
    updateLineMargin();
    if (!m_large) Colourise(0, 0); // restart styling; the visible part is done on paint
}

void EditorView::applyPrefs()
{
    detectIndentation(textView());
    refreshTheme();
}

void EditorView::setWrap(bool wrap)
{
    SetWrapMode(wrap && !m_large ? wxSTC_WRAP_WORD : wxSTC_WRAP_NONE);
}

void EditorView::updateLineMargin()
{
    const int digits = std::max(3, static_cast<int>(wxString::Format("%d", GetLineCount()).length()));
    if (digits == m_marginDigits) return;
    m_marginDigits = digits;
    SetMarginWidth(0, TextWidth(wxSTC_STYLE_LINENUMBER, wxString('9', digits + 1)));
}

void EditorView::onUpdateUI(wxStyledTextEvent& event)
{
    updateLineMargin();
    auto isBrace = [this](int pos) {
        const int c = GetCharAt(pos);
        return c > 0 && c < 128 && std::strchr("()[]{}", c) != nullptr;
    };
    const int caret = GetCurrentPos();
    int brace = -1;
    if (caret > 0 && isBrace(caret - 1)) brace = caret - 1;
    else if (isBrace(caret)) brace = caret;
    if (brace < 0) {
        BraceHighlight(wxSTC_INVALID_POSITION, wxSTC_INVALID_POSITION);
    } else if (const int match = BraceMatch(brace); match >= 0) {
        BraceHighlight(brace, match);
    } else {
        BraceBadLight(brace);
    }
    event.Skip();
}

void EditorView::onCharAdded(wxStyledTextEvent& event)
{
    const int c = event.GetKey();
    const bool newLine = c == '\n' || (c == '\r' && GetEOLMode() == wxSTC_EOL_CR);
    const int line = GetCurrentLine();
    if (newLine && line > 0 && GetSelections() == 1) {
        const int indent = GetLineIndentation(line - 1);
        if (indent > 0) {
            SetLineIndentation(line, indent);
            GotoPos(GetLineIndentPosition(line));
        }
    }
    event.Skip();
}

void EditorView::onMarginClick(wxStyledTextEvent& event)
{
    const int line = LineFromPosition(event.GetPosition());
    if (event.GetMargin() == 1) ToggleFold(line);
    if (event.GetMargin() == 2) toggleBookmark(*this, line);
}

} // namespace zen
