// One open document: a Scintilla control plus how it is stored on disk.
#pragma once

#include <functional>

#include <wx/stc/stc.h>

#include "document/Encoding.h"
#include "document/FileIO.h"
#include "editor/LanguageRegistry.h"

namespace zen {

class PdfView;

std::filesystem::path toPath(const wxString& path);

class EditorView : public wxStyledTextCtrl {
public:
    // Above this size highlighting, folding and wrapping are turned off.
    static constexpr std::size_t kLargeFile = 20 * 1024 * 1024;

    EditorView(wxWindow* parent, int untitledNumber);

    // Replaces the content with the file. `forced` overrides encoding detection.
    bool load(const wxString& path, wxString& error, const Encoding* forced = nullptr);
    bool save(const wxString& path, wxString& error);
    // A not yet existing file given on the command line.
    void setNewPath(const wxString& path);

    const wxString& path() const { return m_path; }
    wxString name() const;
    wxString tabTitle() const;
    bool isModified() const { return m_formatChanged || GetModify(); }
    bool isPristine() const { return m_path.empty() && !isModified() && GetLength() == 0; }
    bool isLarge() const { return m_large; }
    bool isBinary() const { return m_binary; }
    // Set while the tab shows a PDF: the view covers the (empty, read-only) editor.
    PdfView* pdf() const { return m_pdf; }
    void SetFocus() override;
    bool changedOnDisk() const;
    // True once for every new version (or removal) of the file made elsewhere.
    bool noticeDiskChange();

    // Session support.
    const std::string& backupId() const { return m_backupId; }
    void setBackupId(const std::string& id) { m_backupId = id; }
    unsigned revision() const { return m_revision; } // bumps on every text change
    int untitledNumber() const { return m_untitled; }
    FileStamp stamp() const { return m_stamp; }
    bool formatChanged() const { return m_formatChanged; }
    // Puts unsaved text back on top of what was loaded, as one undoable edit.
    void restoreUnsaved(std::string_view utf8, const FileStamp& basedOn, bool formatChanged,
                        TextFormat format, Eol eol);
    std::string_view textView(); // valid until the next change

    TextFormat format() const { return m_format; }
    void setFormat(TextFormat format); // used by the next save
    Eol eol() const;
    void setEol(Eol eol);

    const Language& language() const { return *m_language; }
    void setLanguage(const Language& language);
    // The user's pick from the menu: pasting no longer guesses over it.
    void chooseLanguage(const Language& language);
    std::function<void()> onLanguageGuessed;
    void refreshTheme();
    void setWrap(bool wrap);
    void applyPrefs(); // font and tab settings changed

private:
    bool loadPdf(const wxString& path, wxString& error);
    void setText(std::string_view utf8, bool large);
    void detectIndentation(std::string_view text);
    void updateLineMargin();
    void guessFromContent();
    void onModified(wxStyledTextEvent& event);
    void onUpdateUI(wxStyledTextEvent& event);
    void onCharAdded(wxStyledTextEvent& event);
    void onMarginClick(wxStyledTextEvent& event);

    wxString m_path;
    int m_untitled;
    TextFormat m_format;
    const Language* m_language = &plainText();
    FileStamp m_stamp;
    FileStamp m_noticed;
    bool m_large = false;
    bool m_binary = false;
    bool m_formatChanged = false;
    bool m_languageChosen = false;
    int m_marginDigits = 0;
    std::string m_backupId;
    unsigned m_revision = 0;
    PdfView* m_pdf = nullptr;
};

} // namespace zen
