#include "app/MainFrame.h"
#include "preview/PdfView.h"

#include <wx/clipbrd.h>
#include <wx/aui/serializer.h>
#include <wx/choicdlg.h>
#include <wx/config.h>
#include <wx/dirdlg.h>
#include <wx/dnd.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/numdlg.h>
#include <wx/statusbr.h>
#include <wx/toolbar.h>

#include "app/Ids.h"
#include "app/UiText.h"
#include "app/Updater.h"
#include "editor/EditorCommands.h"

namespace zen {
namespace {

const TextFormat kFormats[] = {
    {Encoding::Utf8, false}, {Encoding::Utf8, true}, {Encoding::Utf16Le, true},
    {Encoding::Utf16Be, true}, {Encoding::Cp1252, false}, {Encoding::Cp1258, false}};
constexpr int kFormatCount = static_cast<int>(std::size(kFormats));

enum Field { FieldMessage, FieldPosition, FieldLanguage, FieldEncoding, FieldEol, FieldCount };

// Accepts files (open them) as well as text (normal editor drag and drop).
class DropTarget : public wxDropTarget {
public:
    DropTarget(MainFrame* frame, EditorView* editor) : m_frame(frame), m_editor(editor)
    {
        auto* data = new wxDataObjectComposite;
        data->Add(m_files = new wxFileDataObject, true);
        data->Add(m_text = new wxTextDataObject);
        SetDataObject(data);
    }
    wxDragResult OnEnter(wxCoord x, wxCoord y, wxDragResult def) override
    {
        return m_editor->DoDragEnter(x, y, def);
    }
    wxDragResult OnDragOver(wxCoord x, wxCoord y, wxDragResult def) override
    {
        m_editor->DoDragOver(x, y, def);
        return def;
    }
    void OnLeave() override { m_editor->DoDragLeave(); }
    wxDragResult OnData(wxCoord x, wxCoord y, wxDragResult def) override
    {
        if (!GetData()) return wxDragNone;
        auto* data = static_cast<wxDataObjectComposite*>(GetDataObject());
        if (data->GetReceivedFormat() == wxDataFormat(wxDF_FILENAME)) {
            const wxArrayString files = m_files->GetFilenames();
            MainFrame* frame = m_frame; // this target dies if its tab is replaced
            frame->CallAfter([frame, files] {
                for (const auto& file : files) frame->openFile(file);
            });
            return wxDragCopy;
        }
        return m_editor->DoDropText(x, y, m_text->GetText()) ? def : wxDragNone;
    }

private:
    MainFrame* m_frame;
    EditorView* m_editor;
    wxFileDataObject* m_files;
    wxTextDataObject* m_text;
};

wxString normalized(const wxString& path)
{
    wxFileName name(path);
    name.Normalize(wxPATH_NORM_ABSOLUTE | wxPATH_NORM_DOTS | wxPATH_NORM_TILDE);
    return name.GetFullPath();
}

} // namespace

MainFrame::MainFrame(const wxString& sessionDir)
    : wxFrame(nullptr, wxID_ANY, "ZenEditor"), m_sessionDir(sessionDir)
{
    auto* config = wxConfigBase::Get();
    SetSize(FromDIP(wxSize(static_cast<int>(config->ReadLong("/window/width", 1000)),
                           static_cast<int>(config->ReadLong("/window/height", 680)))));
    loadSettings();
    m_history.Load(*config);

    m_tabs = new wxAuiNotebook(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                               wxAUI_NB_TOP | wxAUI_NB_TAB_MOVE | wxAUI_NB_TAB_SPLIT |
                                   wxAUI_NB_SCROLL_BUTTONS | wxAUI_NB_CLOSE_ON_ALL_TABS |
                                   wxAUI_NB_PIN_ON_ACTIVE_TAB | wxAUI_NB_UNPIN_ON_ALL_PINNED |
                                   wxAUI_NB_MIDDLE_CLICK_CLOSE);
    m_tabs->Bind(wxEVT_AUINOTEBOOK_TAB_RIGHT_UP, &MainFrame::showTabMenu, this);

    CreateStatusBar(FieldCount);
    const int widths[FieldCount] = {-1, FromDIP(150), FromDIP(110), FromDIP(110), FromDIP(60)};
    SetStatusWidths(FieldCount, widths);
    GetStatusBar()->Bind(wxEVT_LEFT_DOWN, &MainFrame::onStatusClick, this);

    m_updater = std::make_unique<Updater>(this);
    createPanels();
    buildMenus();
    buildToolbar();
    bindCommands();
    bindEditCommands();
    // As in Notepad++: double click the free space of a tab bar for a new tab.
    m_tabs->Bind(wxEVT_AUINOTEBOOK_BG_DCLICK, [this](wxAuiNotebookEvent&) { newFile(); });

    m_tabs->Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, [this](wxAuiNotebookEvent& e) {
        refresh();
        updatePreview();
        e.Skip();
    });
    m_tabs->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, [this](wxAuiNotebookEvent& e) {
        if (!confirmClose(editorAt(e.GetSelection()))) e.Veto();
    });
    m_tabs->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSED, [this](wxAuiNotebookEvent&) {
        CallAfter([this] {
            if (m_tabs->GetPageCount() == 0) newFile();
            refresh();
        });
    });
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::onClose, this);
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& e) {
        onSystemColours();
        buildToolbar();
        syncMenus();
        e.Skip();
    });

    if (!m_sessionDir.empty()) restoreSession();
    if (m_tabs->GetPageCount() == 0) newFile();
    if (!m_sessionDir.empty()) {
        // Keeps unsaved text even if the app is killed.
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) { saveSession(); }, m_autosave.GetId());
        m_autosave.Start(3000);
    }
}

void MainFrame::checkForUpdatesAtStartup() { m_updater->checkAtStartup(); }

bool MainFrame::Show(bool show)
{
    EditorView* selected = current();
    const bool changed = wxFrame::Show(show);
    if (show && selected) {
        m_tabs->SetSelection(pageOf(selected));
        selected->SetFocus();
        refresh();
    }
    return changed;
}

EditorView* MainFrame::editorAt(std::size_t index) const
{
    return static_cast<EditorView*>(m_tabs->GetPage(index));
}

EditorView* MainFrame::current() const
{
    const int i = m_tabs->GetSelection();
    return i == wxNOT_FOUND ? nullptr : editorAt(i);
}

int MainFrame::pageOf(const EditorView* editor) const
{
    return m_tabs->GetPageIndex(const_cast<EditorView*>(editor));
}

EditorView* MainFrame::addEditor()
{
    auto* editor = new EditorView(m_tabs, ++m_untitled);
    const wxString id = wxString::Format("%s-%u.bak", wxGetUTCTimeMillis().ToString(), ++m_nextBackup);
    editor->setBackupId(id.ToStdString());
    applyViewOptions(editor);
    editor->SetZoom(m_zoom);
    editor->onLanguageGuessed = [this, editor] {
        if (editor == current()) refresh();
    };
    // Ctrl + wheel or a pinch in one tab applies to all of them.
    editor->Bind(wxEVT_STC_ZOOM, [this, editor](wxStyledTextEvent& e) {
        if (editor->GetZoom() != m_zoom) setZoom(editor->GetZoom());
        e.Skip();
    });
    editor->SetDropTarget(new DropTarget(this, editor));
    auto changed = [this, editor](wxStyledTextEvent& e) {
        const int page = pageOf(editor);
        if (page != wxNOT_FOUND) m_tabs->SetPageText(page, editor->tabTitle());
        if (editor == current()) refresh();
        e.Skip();
    };
    editor->Bind(wxEVT_STC_SAVEPOINTLEFT, changed);
    editor->Bind(wxEVT_STC_SAVEPOINTREACHED, changed);
    editor->Bind(wxEVT_STC_UPDATEUI, [this, editor](wxStyledTextEvent& e) {
        if (editor == current()) {
            refreshStatus();
            if (e.GetUpdated() & wxSTC_UPDATE_V_SCROLL) syncPreviewScroll();
        }
        e.Skip();
    });
    editor->Bind(wxEVT_STC_CHANGE, [this, editor](wxStyledTextEvent& e) {
        if (editor == current() && previewShown()) m_previewDelay.StartOnce(300);
        e.Skip();
    });
    editor->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
        if (e.GetKeyCode() == WXK_ESCAPE && m_manager.GetPane(m_find).IsShown()) closeFind();
        else e.Skip();
    });
    m_tabs->AddPage(editor, editor->tabTitle(), true);
    return editor;
}

void MainFrame::newFile()
{
    addEditor()->SetFocus();
    refresh();
}

void MainFrame::openFile(const wxString& rawPath)
{
    const wxString path = normalized(rawPath);
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) {
        const wxString& other = editorAt(i)->path();
        if (!other.empty() && wxFileName(other).SameAs(wxFileName(path))) {
            m_tabs->SetSelection(i);
            editorAt(i)->SetFocus();
            return;
        }
    }
    if (wxDirExists(path)) {
        openFolder(path);
        return;
    }

    // Reuse the empty "new" tab instead of leaving it behind.
    EditorView* editor = current();
    const bool reuse = editor && editor->isPristine();
    if (!reuse) editor = addEditor();

    if (wxFileExists(path)) {
        wxString error;
        if (!editor->load(path, error)) {
            wxMessageBox(path + "\n\n" + error, U("Không mở được file"), wxOK | wxICON_ERROR, this);
            if (!reuse) m_tabs->DeletePage(pageOf(editor));
            return;
        }
        m_history.AddFileToHistory(path);
        if (editor->isBinary() && !editor->pdf())
            wxMessageBox(U("File này không phải văn bản thuần nên chỉ mở để xem."), "ZenEditor",
                         wxOK | wxICON_INFORMATION, this);
    } else {
        editor->setNewPath(path);
    }
    m_tabs->SetPageText(pageOf(editor), editor->tabTitle());
    editor->SetFocus();
    refresh();
}

void MainFrame::openDialog()
{
    wxFileDialog dialog(this, U("Mở file"), wxEmptyString, wxEmptyString,
                        wxFileSelectorDefaultWildcardStr,
                        wxFD_OPEN | wxFD_MULTIPLE | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() != wxID_OK) return;
    wxArrayString paths;
    dialog.GetPaths(paths);
    for (const auto& path : paths) openFile(path);
}

bool MainFrame::save(EditorView* editor)
{
    if (editor->path().empty()) return saveAs(editor);
    if (editor->isBinary()) return false;
    if (editor->changedOnDisk() &&
        wxMessageBox(U("File đã bị chương trình khác sửa. Ghi đè lên?"), editor->name(),
                     wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
        return false;
    wxString error;
    if (!editor->save(editor->path(), error)) {
        wxMessageBox(error, U("Không lưu được"), wxOK | wxICON_ERROR, this);
        return false;
    }
    refresh();
    return true;
}

bool MainFrame::saveAs(EditorView* editor)
{
    const wxFileName current(editor->path());
    wxFileDialog dialog(this, U("Lưu file"), current.GetPath(),
                        editor->path().empty() ? editor->name() + ".txt" : current.GetFullName(),
                        wxFileSelectorDefaultWildcardStr, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK) return false;
    wxString error;
    if (!editor->save(dialog.GetPath(), error)) {
        wxMessageBox(error, U("Không lưu được"), wxOK | wxICON_ERROR, this);
        return false;
    }
    m_history.AddFileToHistory(editor->path());
    const int page = pageOf(editor);
    if (page != wxNOT_FOUND) m_tabs->SetPageText(page, editor->tabTitle());
    refresh();
    return true;
}

bool MainFrame::confirmClose(EditorView* editor)
{
    if (!editor->isModified()) return true;
    wxMessageDialog dialog(this, U("Lưu thay đổi của \"") + editor->name() + "\"?", "ZenEditor",
                           wxYES_NO | wxCANCEL | wxICON_QUESTION);
    dialog.SetYesNoCancelLabels(U("Lưu"), U("Không lưu"), U("Hủy"));
    switch (dialog.ShowModal()) {
    case wxID_YES: return save(editor);
    case wxID_NO: return true;
    default: return false;
    }
}

void MainFrame::closeCurrent()
{
    EditorView* editor = current();
    if (!editor) return;
    if (m_tabs->GetPageCount() == 1 && editor->isPristine()) {
        Close();
        return;
    }
    if (!confirmClose(editor)) return;
    m_tabs->DeletePage(pageOf(editor));
    if (m_tabs->GetPageCount() == 0) newFile();
    refresh();
}

void MainFrame::closeAll(const EditorView* keep)
{
    std::vector<EditorView*> victims;
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i)
        if (editorAt(i) != keep && m_tabs->GetPageKind(i) != wxAuiTabKind::Pinned)
            victims.push_back(editorAt(i));
    for (EditorView* editor : victims) {
        if (editor->isModified()) m_tabs->SetSelection(pageOf(editor));
        if (!confirmClose(editor)) break;
        m_tabs->DeletePage(pageOf(editor));
    }
    if (m_tabs->GetPageCount() == 0) newFile();
    refresh();
}

void MainFrame::split(int direction)
{
    if (!current()) return;
    // A split needs two tabs: with only one, open an empty one beside it.
    if (m_tabs->GetPageCount() < 2) newFile();
    m_tabs->Split(m_tabs->GetSelection(), direction);
    current()->SetFocus();
    refresh();
}

void MainFrame::setPinned(int page, bool pinned)
{
    if (page == wxNOT_FOUND) return;
    m_tabs->SetPageKind(page, pinned ? wxAuiTabKind::Pinned : wxAuiTabKind::Normal);
    refresh();
}

wxMenu* MainFrame::splitMenu()
{
    auto* menu = new wxMenu;
    menu->Append(ID_SplitRight, U("Sang phải\tCtrl+\\"));
    menu->Append(ID_SplitDown, U("Xuống dưới\tCtrl+Shift+\\"));
    menu->Append(ID_SplitLeft, U("Sang trái"));
    menu->Append(ID_SplitUp, U("Lên trên"));
    menu->AppendSeparator();
    menu->Append(ID_Unsplit, U("Gộp lại một khung"));
    return menu;
}

void MainFrame::showTabMenu(wxAuiNotebookEvent& event)
{
    const int page = event.GetSelection();
    if (page == wxNOT_FOUND) return;
    m_tabs->SetSelection(page);
    wxMenu menu;
    menu.Append(wxID_CLOSE, U("Đóng"));
    menu.Append(ID_CloseOthers, U("Đóng các tab khác"));
    menu.Append(ID_CloseAll, U("Đóng tất cả"));
    menu.AppendSeparator();
    menu.AppendCheckItem(ID_Pin, U("Ghim tab"))->Check(m_tabs->GetPageKind(page) ==
                                                     wxAuiTabKind::Pinned);
    menu.AppendSubMenu(splitMenu(), U("Chia màn hình"));
    menu.AppendSeparator();
    menu.Append(ID_CopyPath, U("Chép đường dẫn"))->Enable(!current()->path().empty());
    PopupMenu(&menu);
}

wxString MainFrame::sessionFile(const wxString& name) const
{
    return wxFileName(m_sessionDir, name).GetFullPath();
}

bool MainFrame::saveSession()
{
    if (m_sessionDir.empty()) return false;
    if (!wxFileName::Mkdir(m_sessionDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) return false;

    bool ok = true;
    Session session;
    std::map<std::string, unsigned> backups;
    std::vector<int> index(m_tabs->GetPageCount(), -1);
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) {
        EditorView* e = editorAt(i);
        if (e->isPristine()) continue;
        SessionTab t;
        t.path = e->path().utf8_string();
        t.untitled = e->untitledNumber();
        t.format = e->format();
        t.eol = e->eol();
        t.language = e->language().id;
        t.caret = e->GetCurrentPos();
        t.firstLine = e->GetFirstVisibleLine();
        t.stamp = e->stamp();
        t.formatChanged = e->formatChanged();
        if (e->isModified()) {
            const std::string& id = e->backupId();
            const auto old = m_backups.find(id);
            // Only rewrite text that changed since the last pass.
            if (old != m_backups.end() && old->second == e->revision()) {
                t.backup = id;
            } else if (writeFile(toPath(sessionFile(id)), std::string(e->textView())).empty()) {
                t.backup = id;
            } else {
                ok = false;
            }
            if (!t.backup.empty()) backups[id] = e->revision();
        }
        index[i] = static_cast<int>(session.tabs.size());
        if (static_cast<int>(i) == m_tabs->GetSelection()) session.selected = index[i];
        session.tabs.push_back(std::move(t));
    }

    struct Collect : wxAuiBookSerializer {
        std::vector<SessionPane>& out;
        explicit Collect(std::vector<SessionPane>& panes) : out(panes) {}
        void BeforeSaveNotebook(const wxString&) override {}
        void SaveNotebookTabControl(const wxAuiTabLayoutInfo& t) override
        {
            out.push_back({t.dock_direction, t.dock_layer, t.dock_row, t.dock_pos,
                           t.dock_proportion, t.dock_size, t.active, t.pages, t.pinned});
        }
    } collect(session.panes);
    m_tabs->SaveLayout("tabs", collect);
    // An empty page list means "all tabs": keep that meaning if tabs were skipped.
    remapPanes(session.panes, index);

    session.folder = folder().utf8_string();
    session.preview = previewShown();
    const std::string manifest = serialize(session);
    if (manifest != m_savedManifest) {
        if (!writeFile(toPath(sessionFile("session.txt")), manifest).empty()) return false;
        m_savedManifest = manifest;
    }
    // Remove backups that the manifest no longer refers to.
    for (const auto& [id, revision] : m_backups)
        if (!backups.count(id)) wxRemoveFile(sessionFile(id));
    m_backups = std::move(backups);
    return ok;
}

bool MainFrame::restoreTab(const SessionTab& t)
{
    const wxString path = wxString::FromUTF8(t.path);
    const bool onDisk = !path.empty() && wxFileExists(path);
    std::string unsaved;
    const bool hasBackup =
        !t.backup.empty() && readFile(toPath(sessionFile(t.backup)), unsaved).empty();
    if (!onDisk && !hasBackup) return false;

    EditorView* editor = addEditor();
    wxString error;
    if (onDisk) {
        const Encoding* forced = &t.format.encoding;
        if (!editor->load(path, error, t.formatChanged ? nullptr : forced) && !hasBackup) {
            m_tabs->DeletePage(pageOf(editor));
            return false;
        }
    } else if (!path.empty()) {
        editor->setNewPath(path);
    }
    if (const Language* language = findLanguage(t.language)) editor->chooseLanguage(*language);
    if (hasBackup) {
        editor->setBackupId(t.backup);
        editor->restoreUnsaved(unsaved, t.stamp, t.formatChanged, t.format, t.eol);
        m_backups[t.backup] = editor->revision();
    }
    editor->GotoPos(t.caret);
    editor->SetFirstVisibleLine(t.firstLine);
    m_tabs->SetPageText(pageOf(editor), editor->tabTitle());
    return true;
}

void MainFrame::restoreSession()
{
    std::string manifest;
    if (!readFile(toPath(sessionFile("session.txt")), manifest).empty()) return;
    auto session = parseSession(manifest);
    if (!session) return;

    if (const wxString dir = wxString::FromUTF8(session->folder); !dir.empty() && wxDirExists(dir))
        openFolder(dir);
    if (session->preview) showPreview(true);

    std::vector<int> index;
    int restored = 0, untitled = 0;
    for (const auto& tab : session->tabs) {
        // New tabs must not reuse the numbers of restored ones.
        untitled = std::max(untitled, tab.untitled);
        m_untitled = tab.untitled - 1;
        index.push_back(restoreTab(tab) ? restored++ : -1);
    }
    m_untitled = untitled;
    if (restored == 0) return;

    remapPanes(session->panes, index);
    struct Provide : wxAuiBookDeserializer {
        const std::vector<SessionPane>& panes;
        explicit Provide(const std::vector<SessionPane>& p) : panes(p) {}
        std::vector<wxAuiTabLayoutInfo> LoadNotebookTabs(const wxString&) override
        {
            std::vector<wxAuiTabLayoutInfo> out;
            for (const auto& p : panes) {
                wxAuiTabLayoutInfo t;
                t.dock_direction = p.direction;
                t.dock_layer = p.layer;
                t.dock_row = p.row;
                t.dock_pos = p.position;
                t.dock_proportion = p.proportion;
                t.dock_size = p.size;
                t.active = p.active;
                t.pages = p.pages;
                t.pinned = p.pinned;
                out.push_back(t);
            }
            return out;
        }
    } provide(session->panes);
    m_tabs->LoadLayout("tabs", provide);
    if (const int i = session->selected; i >= 0 && i < index.size() && index[i] >= 0)
        m_tabs->SetSelection(index[i]);
    refresh();
}

void MainFrame::reload(const Encoding* encoding)
{
    EditorView* editor = current();
    if (!editor || editor->path().empty()) return;
    if (editor->isModified() &&
        wxMessageBox(U("Bỏ các thay đổi chưa lưu và đọc lại từ đĩa?"), editor->name(),
                     wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
        return;
    const int line = editor->GetFirstVisibleLine();
    wxString error;
    if (!editor->load(editor->path(), error, encoding))
        wxMessageBox(error, U("Không đọc được file"), wxOK | wxICON_ERROR, this);
    editor->SetFirstVisibleLine(line);
    m_tabs->SetPageText(pageOf(editor), editor->tabTitle());
    refresh();
}

void MainFrame::goToLine()
{
    EditorView* editor = current();
    const long line = wxGetNumberFromUser(wxEmptyString, U("Dòng:"), U("Đi tới dòng"),
                                          editor->GetCurrentLine() + 1, 1,
                                          editor->GetLineCount(), this);
    if (line < 1) return;
    editor->EnsureVisibleEnforcePolicy(static_cast<int>(line) - 1);
    editor->GotoLine(static_cast<int>(line) - 1);
    editor->VerticalCentreCaret();
    editor->SetFocus();
}

void MainFrame::chooseEol(Eol eol)
{
    current()->setEol(eol);
    refresh();
}

void MainFrame::chooseEncoding(TextFormat format)
{
    EditorView* editor = current();
    editor->setFormat(format);
    m_tabs->SetPageText(pageOf(editor), editor->tabTitle());
    refresh();
}

wxMenu* MainFrame::languageMenu()
{
    auto* menu = new wxMenu;
    for (std::size_t i = 0; i < languages().size(); ++i) {
        menu->AppendRadioItem(ID_Language + static_cast<int>(i), languages()[i].name);
        if (i % 16 == 15) menu->Break();
    }
    return menu;
}

wxMenu* MainFrame::reopenMenu()
{
    auto* menu = new wxMenu;
    for (int i = 0; i < kFormatCount; ++i) {
        if (i == 1) continue; // UTF-8 BOM reads the same as UTF-8
        menu->Append(ID_Reopen + i, displayName(kFormats[i]));
    }
    return menu;
}

wxMenu* MainFrame::saveEncodingMenu()
{
    auto* menu = new wxMenu;
    for (int i = 0; i < kFormatCount; ++i)
        menu->AppendRadioItem(ID_SaveFormat + i, displayName(kFormats[i]));
    return menu;
}

wxMenu* MainFrame::eolMenu()
{
    auto* menu = new wxMenu;
    menu->AppendRadioItem(ID_Eol + static_cast<int>(Eol::Lf), "LF (macOS, Linux)");
    menu->AppendRadioItem(ID_Eol + static_cast<int>(Eol::CrLf), "CRLF (Windows)");
    menu->AppendRadioItem(ID_Eol + static_cast<int>(Eol::Cr), "CR");
    return menu;
}

void MainFrame::buildMenus()
{
    auto* file = new wxMenu;
    file->Append(wxID_NEW, U("Mới\tCtrl+N"));
    file->Append(wxID_OPEN, U("Mở...\tCtrl+O"));
    auto* recent = new wxMenu;
    m_history.UseMenu(recent);
    m_history.AddFilesToMenu(recent);
    file->AppendSubMenu(recent, U("Mở gần đây"));
    file->Append(ID_OpenFolder, U("Mở thư mục...\tCtrl+Shift+O"));
    file->Append(ID_CloseFolder, U("Đóng thư mục"));
    file->AppendSeparator();
    file->Append(wxID_SAVE, U("Lưu\tCtrl+S"));
    file->Append(wxID_SAVEAS, U("Lưu thành...\tCtrl+Shift+S"));
    file->Append(ID_SaveAll, U("Lưu tất cả\tCtrl+Alt+S"));
    file->Append(ID_Reload, U("Đọc lại từ đĩa"));
    file->AppendSeparator();
    file->Append(wxID_CLOSE, U("Đóng tab\tCtrl+W"));
    file->Append(ID_CloseOthers, U("Đóng các tab khác"));
    file->Append(ID_CloseAll, U("Đóng tất cả\tCtrl+Shift+W"));
    file->Append(wxID_EXIT, U("Thoát\tCtrl+Q"));

    auto* edit = new wxMenu;
    edit->Append(wxID_UNDO, U("Hoàn tác\tCtrl+Z"));
#ifdef __WXOSX__
    edit->Append(wxID_REDO, U("Làm lại\tCtrl+Shift+Z"));
#else
    edit->Append(wxID_REDO, U("Làm lại\tCtrl+Y"));
#endif
    edit->AppendSeparator();
    edit->Append(wxID_CUT, U("Cắt\tCtrl+X"));
    edit->Append(wxID_COPY, U("Sao chép\tCtrl+C"));
    edit->Append(wxID_PASTE, U("Dán\tCtrl+V"));
    edit->Append(wxID_SELECTALL, U("Chọn tất cả\tCtrl+A"));
    appendEditItems(edit);
    edit->AppendSeparator();
    edit->Append(wxID_PREFERENCES, U("Cài đặt...\tCtrl+,"));

    auto* search = new wxMenu;
    search->Append(ID_Find, U("Tìm...\tCtrl+F"));
    search->Append(ID_FindNext, U("Tìm tiếp\tCtrl+G"));
    search->Append(ID_FindPrev, U("Tìm ngược\tCtrl+Shift+G"));
    search->Append(ID_Replace, U("Thay thế...\tCtrl+Alt+F"));
    search->Append(ID_FindInFolder, U("Tìm trong thư mục\tCtrl+Shift+F"));

    search->Append(ID_GoToLine, U("Đi tới dòng...\tCtrl+L"));
    search->AppendSeparator();
    search->Append(ID_Bookmark, U("Đánh dấu / bỏ dấu dòng\tCtrl+F2"));
    search->Append(ID_NextBookmark, U("Dấu kế tiếp\tF2"));
    search->Append(ID_PrevBookmark, U("Dấu trước\tShift+F2"));
    search->Append(ID_ClearBookmarks, U("Xóa hết dấu"));

    auto* view = new wxMenu;
    view->AppendCheckItem(ID_Tree, U("Cây thư mục\tCtrl+B"));
    view->AppendCheckItem(ID_Preview, U("Xem trước Markdown, LaTeX, CSV\tCtrl+Shift+V"));
    view->AppendSeparator();
    appendViewItems(view);
    view->AppendSeparator();
    view->Append(wxID_ZOOM_IN, U("Phóng to\tCtrl++"));
    view->Append(wxID_ZOOM_OUT, U("Thu nhỏ\tCtrl+-"));
    view->Append(wxID_ZOOM_100, U("Cỡ mặc định\tCtrl+0"));
    view->AppendSeparator();
    view->AppendSubMenu(splitMenu(), U("Chia màn hình"));
    view->AppendCheckItem(ID_Pin, U("Ghim tab"));
    view->Append(ID_NextTab, U("Tab kế\tCtrl+Shift+]"));
    view->Append(ID_PrevTab, U("Tab trước\tCtrl+Shift+["));

    auto* encoding = new wxMenu;
    encoding->AppendSubMenu(reopenMenu(), U("Đọc lại bằng"));
    encoding->AppendSubMenu(saveEncodingMenu(), U("Lưu bằng"));
    encoding->AppendSubMenu(eolMenu(), U("Kiểu xuống dòng"));

    auto* help = new wxMenu;
    help->Append(ID_CheckUpdate, U("Kiểm tra cập nhật..."));
    help->Append(wxID_ABOUT, U("Giới thiệu ZenEditor"));

    auto* bar = new wxMenuBar;
    bar->Append(file, U("Tệp"));
    bar->Append(edit, U("Sửa"));
    bar->Append(search, U("Tìm"));
    bar->Append(view, U("Xem"));
    bar->Append(languageMenu(), U("Ngôn ngữ"));
    bar->Append(encoding, U("Mã hóa"));
    bar->Append(help, U("Trợ giúp"));
    SetMenuBar(bar);
}

void MainFrame::bindCommands()
{
    auto on = [this](int id, auto action) {
        Bind(wxEVT_MENU, [action](wxCommandEvent&) { action(); }, id);
    };
    // Editor commands only run when there is a current editor.
    auto edit = [this, on](int id, auto action) {
        on(id, [this, action] { if (EditorView* e = current()) action(e); });
    };

    on(wxID_NEW, [this] { newFile(); });
    on(wxID_OPEN, [this] { openDialog(); });
    edit(wxID_SAVE, [this](EditorView* e) { save(e); });
    edit(wxID_SAVEAS, [this](EditorView* e) { saveAs(e); });
    on(ID_SaveAll, [this] {
        for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i)
            if (editorAt(i)->isModified() && !save(editorAt(i))) break;
    });
    on(ID_Reload, [this] { reload(nullptr); });
    on(wxID_CLOSE, [this] { closeCurrent(); });
    on(wxID_EXIT, [this] { Close(); });
    on(ID_CloseOthers, [this] { closeAll(current()); });
    on(ID_CloseAll, [this] { closeAll(nullptr); });
    const std::pair<int, int> splits[] = {{ID_SplitRight, wxRIGHT}, {ID_SplitDown, wxBOTTOM},
                                          {ID_SplitLeft, wxLEFT}, {ID_SplitUp, wxTOP}};
    for (const auto& [id, direction] : splits)
        on(id, [this, direction = direction] { split(direction); });
    on(ID_Unsplit, [this] {
        m_tabs->UnsplitAll();
        refresh();
    });
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) {
        setPinned(m_tabs->GetSelection(), event.IsChecked());
    }, ID_Pin);
    on(ID_NextTab, [this] { m_tabs->AdvanceSelection(true); });
    on(ID_PrevTab, [this] { m_tabs->AdvanceSelection(false); });
    auto clipboard = [this](int id, void (*action)(EditorView*)) {
        Bind(wxEVT_MENU, [this, id, action](wxCommandEvent&) {
            if (routeEditCommand(id)) return;
            if (EditorView* e = current()) action(e);
        }, id);
    };
    clipboard(wxID_UNDO, [](EditorView* e) { e->Undo(); });
    clipboard(wxID_REDO, [](EditorView* e) { e->Redo(); });
    clipboard(wxID_CUT, [](EditorView* e) { e->Cut(); });
    clipboard(wxID_COPY, [](EditorView* e) { e->Copy(); });
    clipboard(wxID_PASTE, [](EditorView* e) { e->Paste(); });
    clipboard(wxID_SELECTALL, [](EditorView* e) { e->SelectAll(); });

    on(ID_OpenFolder, [this] {
        wxDirDialog dialog(this, U("Mở thư mục"), folder(), wxDD_DIR_MUST_EXIST);
        if (dialog.ShowModal() == wxID_OK) openFolder(dialog.GetPath());
    });
    on(ID_CloseFolder, [this] { closeFolder(); });
    // There is no text to search in a PDF tab.
    auto find = [this, on](int id, auto action) {
        on(id, [this, action] {
            if (current() && current()->pdf()) SetStatusText(U("Chưa tìm được trong file PDF."), 0);
            else action();
        });
    };
    find(ID_Find, [this] { openFind(false); });
    find(ID_Replace, [this] { openFind(true); });
    find(ID_FindNext, [this] { m_find->next(true); });
    find(ID_FindPrev, [this] { m_find->next(false); });
    on(ID_FindInFolder, [this] { startFolderSearch(); });
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) {
        if (event.IsChecked() && folder().empty()) {
            wxDirDialog dialog(this, U("Mở thư mục"), wxEmptyString, wxDD_DIR_MUST_EXIST);
            if (dialog.ShowModal() == wxID_OK) openFolder(dialog.GetPath());
        } else {
            m_manager.GetPane("tree").Show(event.IsChecked());
            m_manager.Update();
        }
        syncMenus();
    }, ID_Tree);
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) { showPreview(event.IsChecked()); }, ID_Preview);
    edit(ID_GoToLine, [this](EditorView*) { goToLine(); });

    // On a PDF tab the zoom keys act on the pages, not on the editor font.
    auto zoom = [this](int step) {
        EditorView* e = current();
        if (e && e->pdf()) e->pdf()->zoom(step);
        else setZoom(step == 0 ? 0 : m_zoom + step);
    };
    on(wxID_ZOOM_IN, [zoom] { zoom(1); });
    on(wxID_ZOOM_OUT, [zoom] { zoom(-1); });
    on(wxID_ZOOM_100, [zoom] { zoom(0); });
    on(wxID_PREFERENCES, [this] { showSettings(); });

    for (std::size_t i = 0; i < languages().size(); ++i)
        edit(ID_Language + static_cast<int>(i), [this, i](EditorView* e) {
            e->chooseLanguage(languages()[i]);
            refresh();
        });
    for (int i = 0; i < kFormatCount; ++i) {
        on(ID_Reopen + i, [this, i] { reload(&kFormats[i].encoding); });
        edit(ID_SaveFormat + i, [this, i](EditorView*) { chooseEncoding(kFormats[i]); });
    }
    for (Eol eol : {Eol::Lf, Eol::CrLf, Eol::Cr})
        edit(ID_Eol + static_cast<int>(eol), [this, eol](EditorView*) { chooseEol(eol); });

    Bind(wxEVT_MENU, [this](wxCommandEvent& event) {
        const wxString path = m_history.GetHistoryFile(event.GetId() - wxID_FILE1);
        if (wxFileExists(path)) openFile(path);
        else wxMessageBox(U("File không còn nữa:\n") + path, "ZenEditor", wxOK, this);
    }, wxID_FILE1, wxID_FILE9 + 1);
    on(ID_CheckUpdate, [this] { m_updater->checkNow(); });
    on(wxID_ABOUT, [this] {
        wxMessageBox(U("ZenEditor " ZENEDITOR_VERSION "\nXem và sửa file, nhẹ và nhanh.\nZENTECH"),
                     U("Giới thiệu"), wxOK | wxICON_INFORMATION, this);
    });
}

void MainFrame::syncMenus()
{
    EditorView* editor = current();
    wxMenuBar* bar = GetMenuBar();
    if (!editor || !bar) return;
    for (std::size_t i = 0; i < languages().size(); ++i)
        if (&languages()[i] == &editor->language()) bar->Check(ID_Language + static_cast<int>(i), true);
    for (int i = 0; i < kFormatCount; ++i)
        if (kFormats[i] == editor->format()) bar->Check(ID_SaveFormat + i, true);
    bar->Check(ID_Eol + static_cast<int>(editor->eol()), true);
    bar->Check(ID_Wrap, m_wrap);
    bar->Check(ID_Whitespace, m_whitespace);
    bar->Check(ID_ShowEol, m_eolMarks);
    bar->Check(ID_Guides, m_guides);
    bar->Check(ID_WrapSymbol, m_wrapSymbol);
    bar->Check(ID_Toolbar, m_showToolbar);
    bar->Check(ID_ReadOnly, editor->GetReadOnly());
    bar->Check(ID_FullScreen, IsFullScreen());
    if (wxToolBar* tools = GetToolBar()) {
        tools->ToggleTool(ID_Wrap, m_wrap);
        tools->ToggleTool(ID_Whitespace, m_whitespace);
        tools->ToggleTool(ID_Tree, m_manager.GetPane("tree").IsShown());
        tools->ToggleTool(ID_Preview, previewShown());
    }
    bar->Check(ID_Tree, m_manager.GetPane("tree").IsShown());
    bar->Check(ID_Preview, previewShown());
    bar->Check(ID_Pin, m_tabs->GetPageKind(m_tabs->GetSelection()) == wxAuiTabKind::Pinned);
}

void MainFrame::refresh()
{
    EditorView* editor = current();
    if (!editor) return;
    SetTitle(editor->tabTitle() + " - ZenEditor");
    syncMenus();
    refreshStatus();
    // The tab or its language may have changed.
    if (previewShown()) m_previewDelay.StartOnce(150);
}

void MainFrame::refreshStatus()
{
    EditorView* editor = current();
    if (!editor) return;
    if (PdfView* pdf = editor->pdf()) {
        const int pages = pdf->pageCount();
        SetStatusText(editor->path(), FieldMessage);
        SetStatusText(pages ? wxString::Format(U("%d trang"), pages) : wxString(), FieldPosition);
        SetStatusText("PDF", FieldLanguage);
        SetStatusText(wxString(), FieldEncoding);
        SetStatusText(wxString(), FieldEol);
        return;
    }
    wxString message = editor->path();
    if (editor->GetReadOnly()) message = U("[Chỉ đọc] ") + message;
    if (editor->isLarge()) message = U("[File lớn: tắt tô màu] ") + message;
    const int pos = editor->GetCurrentPos();
    SetStatusText(message, FieldMessage);
    SetStatusText(wxString::Format(U("Dòng %d, cột %d"), editor->LineFromPosition(pos) + 1,
                                   editor->GetColumn(pos) + 1), FieldPosition);
    SetStatusText(editor->language().name, FieldLanguage);
    SetStatusText(displayName(editor->format()), FieldEncoding);
    SetStatusText(displayName(editor->eol()), FieldEol);
}

void MainFrame::onStatusClick(wxMouseEvent& event)
{
    std::unique_ptr<wxMenu> menu;
    if (current() && current()->pdf()) {
        event.Skip();
        return;
    }
    for (int field = FieldPosition; field < FieldCount; ++field) {
        wxRect rect;
        if (!GetStatusBar()->GetFieldRect(field, rect) || !rect.Contains(event.GetPosition()))
            continue;
        if (field == FieldPosition) {
            goToLine();
            return;
        }
        if (field == FieldLanguage) menu.reset(languageMenu());
        if (field == FieldEncoding) {
            menu = std::make_unique<wxMenu>();
            menu->AppendSubMenu(reopenMenu(), U("Đọc lại bằng"));
            menu->AppendSubMenu(saveEncodingMenu(), U("Lưu bằng"));
        }
        if (field == FieldEol) menu.reset(eolMenu());
    }
    if (!menu) {
        event.Skip();
        return;
    }
    // Tick the current choice; the commands reach the handlers bound on the frame.
    EditorView* editor = current();
    for (std::size_t i = 0; i < languages().size(); ++i)
        if (&languages()[i] == &editor->language())
            if (auto* item = menu->FindItem(ID_Language + static_cast<int>(i))) item->Check();
    for (int i = 0; i < kFormatCount; ++i)
        if (kFormats[i] == editor->format())
            if (auto* item = menu->FindItem(ID_SaveFormat + i)) item->Check();
    if (auto* item = menu->FindItem(ID_Eol + static_cast<int>(editor->eol()))) item->Check();
    PopupMenu(menu.get());
}

void MainFrame::onClose(wxCloseEvent& event)
{
    // Unsaved text goes into the session. Ask only if that is not possible.
    m_autosave.Stop();
    m_watch.Stop();
    stopSearch();
    if (!saveSession()) {
        for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) {
            if (!editorAt(i)->isModified()) continue;
            m_tabs->SetSelection(i);
            if (!confirmClose(editorAt(i)) && event.CanVeto()) {
                event.Veto();
                m_updater->cancelPending();
                if (!m_sessionDir.empty()) m_autosave.Start(3000);
                m_watch.Start(2000);
                return;
            }
        }
    }
    auto* config = wxConfigBase::Get();
    if (!IsMaximized() && !IsFullScreen()) {
        const wxSize size = ToDIP(GetSize());
        config->Write("/window/width", static_cast<long>(size.x));
        config->Write("/window/height", static_cast<long>(size.y));
    }
    m_history.Save(*config);
    saveSettings(); // also flushes
    m_updater->installPending();
    event.Skip();
}

} // namespace zen
