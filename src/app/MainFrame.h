#pragma once

#include <atomic>
#include <map>
#include <thread>

#include <wx/aui/auibook.h>
#include <wx/aui/framemanager.h>
#include <wx/filehistory.h>
#include <wx/frame.h>
#include <wx/timer.h>

#include "editor/EditorView.h"
#include "search/FindBar.h"
#include "workspace/Session.h"

class wxDataViewListCtrl;

namespace zen {

class FolderTree;
class MarkdownPreview;
class CsvPreview;
class Updater;

class MainFrame : public wxFrame {
public:
    // With an empty `sessionDir` nothing is restored and closing asks to save.
    explicit MainFrame(const wxString& sessionDir = wxString());
    ~MainFrame() override;

    // Opens a file in a tab, or focuses the tab that already shows it.
    void openFile(const wxString& path);

    // Looks for a newer release a moment after the window is up.
    void checkForUpdatesAtStartup();

    // Showing the window focuses the first editor, which would change tabs.
    bool Show(bool show = true) override;

    // Writes the open tabs and unsaved text. False if something could not be written.
    bool saveSession();

    wxAuiNotebook& tabs() { return *m_tabs; }
    EditorView* editorAt(std::size_t index) const;
    void split(int direction); // wxLEFT, wxRIGHT, wxTOP or wxBOTTOM
    void setPinned(int page, bool pinned);
    void openFolder(const wxString& folder);
    void closeFolder();
    wxString folder() const;
    // Picks up files changed by other programs.
    void checkDisk();
    void searchFolderFor(const SearchOptions& options); // runs in the background
    void showPreview(bool show);
    bool previewShown();
    CsvPreview* csvPreview() { return m_csv; } // null until a CSV was previewed
    FindBar& findBar() { return *m_find; }
    void openFind(bool replace);

private:
    EditorView* current() const;
    int pageOf(const EditorView* editor) const;

    EditorView* addEditor();
    void newFile();
    void openDialog();
    bool save(EditorView* editor);
    bool saveAs(EditorView* editor);
    bool confirmClose(EditorView* editor); // false when the user cancels
    void closeCurrent();
    void closeAll(const EditorView* keep); // pinned tabs stay open
    void restoreSession();
    bool restoreTab(const SessionTab& tab);
    wxString sessionFile(const wxString& name) const;
    void showTabMenu(wxAuiNotebookEvent& event);
    wxMenu* splitMenu();
    void reload(const Encoding* encoding);
    void goToLine();
    void chooseEol(Eol eol);
    void chooseEncoding(TextFormat format);

    void createPanels();
    void closeFind();
    void startFolderSearch();
    void showResults(const SearchResult& result, const std::filesystem::path& root);
    void openResult(int row);
    void stopSearch();
    void updatePreview();
    void showInPane(wxWindow* view);
    bool createMarkdownPreview(); // false if the system has no web view
    void showLine(int line);
    void syncPreviewScroll();
    void onSystemColours();
    // Sends Cut/Copy/... to a focused text field or the preview instead.
    bool routeEditCommand(int id);

    void buildMenus();
    void bindCommands();
    void buildToolbar();
    void loadSettings();
    void saveSettings();
    void showSettings();
    void applySettings();
    void setZoom(int zoom);
    void zoomPreview();
    void appendEditItems(wxMenu* edit);
    void appendViewItems(wxMenu* view);
    void bindEditCommands();
    void applyViewOptions(EditorView* editor);
    wxMenu* languageMenu();
    wxMenu* reopenMenu();
    wxMenu* saveEncodingMenu();
    wxMenu* eolMenu();
    void syncMenus();
    void refresh(); // tab label, window title and status bar
    void refreshStatus();
    void onStatusClick(wxMouseEvent& event);
    void onClose(wxCloseEvent& event);

    wxAuiNotebook* m_tabs = nullptr;
    wxFileHistory m_history{10};
    int m_untitled = 0;
    wxString m_sessionDir;
    wxTimer m_autosave{this};
    std::string m_savedManifest;
    std::map<std::string, unsigned> m_backups; // backup name -> revision written
    unsigned m_nextBackup = 0;

    wxAuiManager m_manager;
    FolderTree* m_tree = nullptr;
    FindBar* m_find = nullptr;
    wxDataViewListCtrl* m_results = nullptr;
    // The pane holds whichever view fits the current tab.
    wxPanel* m_previewPane = nullptr;
    MarkdownPreview* m_preview = nullptr;
    CsvPreview* m_csv = nullptr;
    wxTimer m_watch{this};
    wxTimer m_previewDelay{this};
    std::unique_ptr<Updater> m_updater;
    bool m_checkingDisk = false;
    std::thread m_search;
    std::atomic<bool> m_cancelSearch{false};
    unsigned m_searchRun = 0;
    std::vector<Match> m_matches;
    bool m_wrap = false;
    bool m_whitespace = false;
    bool m_eolMarks = false;
    bool m_guides = true;
    bool m_wrapSymbol = false;
    bool m_showToolbar = true;
    int m_zoom = 0;
};

} // namespace zen
