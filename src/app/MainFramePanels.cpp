// The parts of MainFrame around the tabs: folder tree, find bar, search
// results, Markdown preview, and watching the disk.
#include "app/MainFrame.h"

#include <algorithm>

#include <wx/dataview.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/msgdlg.h>
#include <wx/settings.h>
#include <wx/textctrl.h>
#include <wx/webview.h>

#include "app/UiText.h"
#include "app/Updater.h"
#include "preview/MarkdownPreview.h"
#include "workspace/FolderTree.h"

namespace fs = std::filesystem;

namespace zen {
namespace {

constexpr int kLargestPreview = 2 * 1024 * 1024;

bool isDark() { return wxSystemSettings::GetAppearance().IsDark(); }

} // namespace

void MainFrame::createPanels()
{
    m_manager.SetManagedWindow(this);

    m_tree = new FolderTree(this);
    m_tree->onOpenFile = [this](const wxString& path) { openFile(path); };
    m_find = new FindBar(this, [this]() -> wxStyledTextCtrl* { return current(); });
    m_find->onClose = [this] { closeFind(); };
    m_find->onFolderSearch = [this] { startFolderSearch(); };
    m_results = new wxDataViewListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                       wxDV_ROW_LINES | wxBORDER_NONE);
    m_results->AppendTextColumn(U("File : dòng"), wxDATAVIEW_CELL_INERT, FromDIP(260));
    m_results->AppendTextColumn(U("Nội dung"), wxDATAVIEW_CELL_INERT, FromDIP(900));
    m_results->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, [this](wxDataViewEvent& e) {
        openResult(m_results->ItemToRow(e.GetItem()));
    });

    m_manager.AddPane(m_tabs, wxAuiPaneInfo().Name("tabs").CenterPane().PaneBorder(false));
    m_manager.AddPane(m_tree, wxAuiPaneInfo().Name("tree").Left().Layer(2).Caption(U("Thư mục"))
                                  .BestSize(FromDIP(wxSize(230, -1))).MinSize(FromDIP(wxSize(140, -1)))
                                  .CloseButton().Floatable(false).Movable(false).Hide());
    m_manager.AddPane(m_find, wxAuiPaneInfo().Name("find").Bottom().Layer(0).CaptionVisible(false)
                                  .Resizable(false).PaneBorder(false).Floatable(false).Movable(false).Hide());
    m_manager.AddPane(m_results, wxAuiPaneInfo().Name("results").Bottom().Layer(1).Caption(U("Kết quả tìm"))
                                     .BestSize(FromDIP(wxSize(-1, 180))).MinSize(FromDIP(wxSize(-1, 80)))
                                     .CloseButton().Floatable(false).Movable(false).Hide());
    m_manager.Update();

    Bind(wxEVT_AUI_PANE_CLOSE, [this](wxAuiManagerEvent& e) {
        e.Skip();
        CallAfter([this] {
            if (!previewShown()) m_previewDelay.Stop();
            syncMenus();
        });
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { checkDisk(); }, m_watch.GetId());
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { updatePreview(); }, m_previewDelay.GetId());
    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e) {
        if (e.GetActive()) CallAfter([this] { checkDisk(); });
        e.Skip();
    });
    m_watch.Start(2000);
}

MainFrame::~MainFrame()
{
    m_autosave.Stop();
    m_watch.Stop();
    m_previewDelay.Stop();
    stopSearch();
    m_manager.UnInit();
}

void MainFrame::openFolder(const wxString& dir)
{
    m_tree->setRoot(dir);
    m_manager.GetPane("tree").Show();
    m_manager.Update();
    syncMenus();
}

void MainFrame::closeFolder()
{
    m_tree->clear();
    m_manager.GetPane("tree").Hide();
    m_manager.Update();
    syncMenus();
}

wxString MainFrame::folder() const { return m_tree->root(); }

void MainFrame::openFind(bool replace)
{
    EditorView* editor = current();
    wxString selected;
    if (editor && editor->GetSelections() == 1) {
        selected = editor->GetSelectedText();
        if (selected.length() > 200 || selected.Contains("\n") || selected.Contains("\r")) selected.clear();
    }
    auto& pane = m_manager.GetPane(m_find);
    pane.Show();
    m_find->activate(replace, selected);
    const wxSize size(-1, m_find->GetSizer()->GetMinSize().y);
    pane.BestSize(size).MinSize(size);
    m_manager.Update();
}

void MainFrame::closeFind()
{
    m_manager.GetPane(m_find).Hide();
    m_manager.Update();
    if (EditorView* editor = current()) editor->SetFocus();
}

void MainFrame::startFolderSearch()
{
    if (!m_manager.GetPane(m_find).IsShown()) openFind(false);
    const SearchOptions options = m_find->options();
    if (options.text.empty()) {
        m_find->setMessage(U("Nhập nội dung rồi bấm \"Trong thư mục\""));
        return;
    }
    if (folder().empty()) {
        wxDirDialog dialog(this, U("Tìm trong thư mục nào?"), wxEmptyString, wxDD_DIR_MUST_EXIST);
        if (dialog.ShowModal() != wxID_OK) return;
        openFolder(dialog.GetPath());
    }
    searchFolderFor(options);
}

void MainFrame::stopSearch()
{
    m_cancelSearch = true;
    if (m_search.joinable()) m_search.join();
    m_cancelSearch = false;
}

void MainFrame::searchFolderFor(const SearchOptions& options)
{
    if (folder().empty()) return;
    if (!Matcher(options).valid()) {
        m_find->setMessage(U("Biểu thức regex không hợp lệ"));
        return;
    }
    stopSearch();
    const unsigned run = ++m_searchRun;
    const fs::path root = toPath(folder());
    m_find->setMessage(U("Đang tìm..."));
    m_search = std::thread([this, run, root, options] {
        auto result = std::make_shared<SearchResult>(searchFolder(root, options, m_cancelSearch));
        CallAfter([this, run, root, result] {
            if (run == m_searchRun) showResults(*result, root);
        });
    });
}

void MainFrame::showResults(const SearchResult& result, const fs::path& root)
{
    m_matches = result.matches;
    m_results->DeleteAllItems();
    for (const auto& match : m_matches) {
        const auto name = match.path.lexically_relative(root).u8string();
        wxVector<wxVariant> row;
        row.push_back(wxVariant(wxString::FromUTF8(std::string(name.begin(), name.end())) +
                                wxString::Format(" : %d", match.line)));
        row.push_back(wxVariant(wxString::FromUTF8(match.preview)));
        m_results->AppendItem(row);
    }
    wxString summary = wxString::Format(U("%zu dòng khớp trong %d file đã đọc"), m_matches.size(),
                                        result.filesSearched);
    if (result.truncated) summary += U(" (dừng ở giới hạn)");
    m_find->setMessage(summary);
    m_manager.GetPane("results").Show().Caption(U("Kết quả tìm: ") + summary);
    m_manager.Update();
}

void MainFrame::openResult(int row)
{
    if (row < 0 || row >= static_cast<int>(m_matches.size())) return;
    const Match match = m_matches[row];
    const auto name = match.path.u8string();
    openFile(wxString::FromUTF8(std::string(name.begin(), name.end())));
    EditorView* editor = current();
    const int line = match.line - 1;
    editor->EnsureVisibleEnforcePolicy(line);
    editor->GotoLine(line);
    editor->VerticalCentreCaret();
    // Select the match itself when it is still on that line.
    const SearchOptions options = m_find->options();
    if (findNext(*editor, options, true) != Found::Yes || editor->GetCurrentLine() != line)
        editor->GotoLine(line);
    editor->SetFocus();
}

bool MainFrame::previewShown()
{
    return m_preview && m_manager.GetPane(m_preview).IsShown();
}

void MainFrame::showPreview(bool show)
{
#ifdef __WXMSW__
    if (show && !m_preview && !wxWebView::IsBackendAvailable(wxWebViewBackendEdge)) {
        wxMessageBox(U("Cần cài Microsoft Edge WebView2 Runtime để xem trước."), "ZenEditor",
                     wxOK | wxICON_INFORMATION, this);
        syncMenus();
        return;
    }
#endif
    if (show && !m_preview) {
        // Created on first use: the web view is by far the heaviest part.
        m_preview = new MarkdownPreview(this, isDark());
        const int width = std::max(FromDIP(300), GetClientSize().x * 2 / 5);
        m_manager.AddPane(m_preview, wxAuiPaneInfo().Name("preview").Right().Layer(0)
                                         .Caption(U("Xem trước")).BestSize(width, -1)
                                         .MinSize(FromDIP(wxSize(220, -1))).CloseButton()
                                         .Floatable(false).Movable(false));
    }
    if (m_preview) {
        m_manager.GetPane(m_preview).Show(show);
        m_manager.Update();
    }
    if (show) updatePreview();
    syncMenus();
}

void MainFrame::updatePreview()
{
    EditorView* editor = current();
    if (!editor || !previewShown()) return;
    const std::string_view language = editor->language().id;
    if (language != "markdown" && language != "latex") {
        m_preview->showNotice(U("Chỉ xem trước được Markdown và LaTeX."));
    } else if (editor->GetLength() > kLargestPreview) {
        m_preview->showNotice(U("File quá lớn để xem trước."));
    } else {
        const fs::path dir = editor->path().empty() ? fs::path() : toPath(editor->path()).parent_path();
        m_preview->show(editor->textView(), dir, language == "latex");
        zoomPreview();
        syncPreviewScroll();
    }
}

void MainFrame::syncPreviewScroll()
{
    EditorView* editor = current();
    if (!editor || !previewShown()) return;
    const int range = editor->GetLineCount() - editor->LinesOnScreen();
    const int first = editor->DocLineFromVisible(editor->GetFirstVisibleLine());
    m_preview->scrollTo(range > 0 ? std::clamp(static_cast<double>(first) / range, 0.0, 1.0) : 0.0);
}

void MainFrame::onSystemColours()
{
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) editorAt(i)->refreshTheme();
    if (!m_preview || m_preview->dark() == isDark()) return;
    // The page's colours are fixed when it is built, so build it again.
    const bool shown = previewShown();
    m_manager.DetachPane(m_preview);
    m_preview->Destroy();
    m_preview = nullptr;
    if (shown) showPreview(true);
    else m_manager.Update();
}

bool MainFrame::routeEditCommand(int id)
{
    wxWindow* focus = wxWindow::FindFocus();
    if (auto* text = dynamic_cast<wxTextCtrl*>(focus)) {
        if (id == wxID_UNDO) text->Undo();
        if (id == wxID_REDO) text->Redo();
        if (id == wxID_CUT) text->Cut();
        if (id == wxID_COPY) text->Copy();
        if (id == wxID_PASTE) text->Paste();
        if (id == wxID_SELECTALL) text->SelectAll();
        return true;
    }
    for (wxWindow* w = focus; w && m_preview; w = w->GetParent()) {
        if (w != m_preview) continue;
        if (id == wxID_COPY) m_preview->view()->Copy();
        if (id == wxID_SELECTALL) m_preview->view()->SelectAll();
        return true;
    }
    return false;
}

void MainFrame::checkDisk()
{
    if (m_checkingDisk) return; // the question below re-activates the window
    m_checkingDisk = true;
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) {
        EditorView* editor = editorAt(i);
        if (!editor->noticeDiskChange()) continue;
        if (!wxFileExists(editor->path())) {
            SetStatusText(U("File đã bị xóa trên đĩa: ") + editor->path(), 0);
            continue;
        }
        if (editor->isModified()) {
            m_tabs->SetSelection(i);
            if (wxMessageBox(U("File đã được chương trình khác sửa. Đọc lại và bỏ thay đổi của bạn?"),
                             editor->name(), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
                continue;
        }
        // Keep the place; follow the end if the caret was there (growing logs).
        const bool atEnd = editor->GetCurrentPos() == editor->GetLength() && editor->GetLength() > 0;
        const int caret = editor->GetCurrentPos(), first = editor->GetFirstVisibleLine();
        wxString error;
        if (!editor->load(editor->path(), error)) continue;
        if (atEnd) {
            editor->GotoPos(editor->GetLength());
        } else {
            editor->GotoPos(std::min(caret, editor->GetLength()));
            editor->SetFirstVisibleLine(first);
        }
        m_tabs->SetPageText(i, editor->tabTitle());
        if (editor == current()) {
            refresh();
            SetStatusText(U("Đã đọc lại vì file thay đổi: ") + editor->path(), 0);
            updatePreview();
        }
    }
    m_checkingDisk = false;
}

} // namespace zen
