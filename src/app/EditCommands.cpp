// Menus and handlers for the text, bookmark and view commands.
#include "app/MainFrame.h"

#include <wx/clipbrd.h>
#include <wx/datetime.h>
#include <wx/filename.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/toolbar.h>

#include "app/Ids.h"
#include "app/UiText.h"
#include "editor/EditorCommands.h"

namespace zen {
namespace {

struct Item { int id; const char* label; const char* key; };

wxMenu* menuOf(std::initializer_list<Item> items)
{
    auto* menu = new wxMenu;
    for (const Item& item : items) {
        if (!item.id) menu->AppendSeparator();
        else menu->Append(item.id, U(item.label) + (*item.key ? wxString("\t") + item.key : wxString()));
    }
    return menu;
}

void copyText(const wxString& text)
{
    if (!wxTheClipboard->Open()) return;
    wxTheClipboard->SetData(new wxTextDataObject(text));
    wxTheClipboard->Close();
}

} // namespace

void MainFrame::appendEditItems(wxMenu* edit)
{
    edit->AppendSeparator();
    edit->Append(ID_Comment, U("Chú thích / bỏ chú thích\tCtrl+/"));
    edit->Append(ID_Indent, U("Thụt vào"));
    edit->Append(ID_Outdent, U("Lùi ra"));
    edit->AppendSubMenu(menuOf({{ID_Upper, "CHỮ HOA", "Ctrl+Shift+U"}, {ID_Lower, "chữ thường", "Ctrl+U"},
                                {ID_Title, "Viết Hoa Đầu Từ", ""}, {ID_Invert, "Đảo hoa thường", ""}}),
                        U("Chuyển hoa / thường"));
    edit->AppendSubMenu(menuOf({{ID_Duplicate, "Nhân đôi dòng / vùng chọn", "Ctrl+D"},
                                {ID_DeleteLine, "Xóa dòng", "Ctrl+Shift+K"},
                                {ID_MoveUp, "Chuyển dòng lên", "Alt+Up"},
                                {ID_MoveDown, "Chuyển dòng xuống", "Alt+Down"},
                                {ID_Join, "Nối các dòng", "Ctrl+J"}, {0, "", ""},
                                {ID_SortAsc, "Sắp xếp tăng dần", ""},
                                {ID_SortDesc, "Sắp xếp giảm dần", ""},
                                {ID_Reverse, "Đảo ngược thứ tự dòng", ""},
                                {ID_RemoveDuplicates, "Bỏ dòng trùng", ""},
                                {ID_RemoveEmpty, "Bỏ dòng trống", ""}}),
                        U("Thao tác dòng"));
    edit->AppendSubMenu(menuOf({{ID_TrimTrailing, "Bỏ khoảng trắng cuối dòng", ""},
                                {ID_TrimLeading, "Bỏ khoảng trắng đầu dòng", ""},
                                {ID_TabsToSpaces, "Tab thành khoảng trắng", ""},
                                {ID_SpacesToTabs, "Khoảng trắng đầu dòng thành Tab", ""}}),
                        U("Khoảng trắng"));
    edit->AppendSubMenu(menuOf({{ID_CopyPath, "Đường dẫn đầy đủ", ""}, {ID_CopyName, "Tên file", ""},
                                {ID_CopyFolder, "Đường dẫn thư mục", ""}}),
                        U("Chép vào clipboard"));
    edit->Append(ID_InsertDate, U("Chèn ngày giờ"));
    edit->AppendSeparator();
    edit->AppendCheckItem(ID_ReadOnly, U("Chỉ đọc"));
}

void MainFrame::appendViewItems(wxMenu* view)
{
    view->AppendCheckItem(ID_Toolbar, U("Thanh công cụ"));
    view->AppendCheckItem(ID_OnTop, U("Luôn nằm trên"));
#ifdef __WXOSX__
    view->AppendCheckItem(ID_FullScreen, U("Toàn màn hình\tRawCtrl+Ctrl+F"));
#else
    view->AppendCheckItem(ID_FullScreen, U("Toàn màn hình\tF11"));
#endif
    view->AppendSeparator();
    view->AppendCheckItem(ID_Wrap, U("Ngắt dòng tự động"));
    view->AppendCheckItem(ID_Whitespace, U("Hiện khoảng trắng"));
    view->AppendCheckItem(ID_ShowEol, U("Hiện ký tự xuống dòng"));
    view->AppendCheckItem(ID_Guides, U("Hiện đường thụt lề"));
    view->AppendCheckItem(ID_WrapSymbol, U("Hiện dấu ngắt dòng"));
    view->AppendSeparator();
    view->Append(ID_FoldAll, U("Thu gọn tất cả"));
    view->Append(ID_UnfoldAll, U("Mở rộng tất cả"));
    view->Append(ID_Summary, U("Thống kê tài liệu..."));
}

void MainFrame::applyViewOptions(EditorView* e)
{
    e->setWrap(m_wrap);
    e->SetViewWhiteSpace(m_whitespace ? wxSTC_WS_VISIBLEALWAYS : wxSTC_WS_INVISIBLE);
    e->SetViewEOL(m_eolMarks);
    e->SetIndentationGuides(m_guides ? wxSTC_IV_LOOKBOTH : wxSTC_IV_NONE);
    e->SetWrapVisualFlags(m_wrapSymbol ? wxSTC_WRAPVISUALFLAG_END : wxSTC_WRAPVISUALFLAG_NONE);
}

void MainFrame::bindEditCommands()
{
    auto edit = [this](int id, auto action) {
        Bind(wxEVT_MENU, [this, action](wxCommandEvent&) {
            if (EditorView* e = current()) action(e);
        }, id);
    };

    edit(ID_Comment, [this](EditorView* e) {
        if (!toggleComment(*e, e->language()))
            SetStatusText(U("Ngôn ngữ này không có cú pháp chú thích."), 0);
    });
    edit(ID_Indent, [](EditorView* e) { e->CmdKeyExecute(wxSTC_CMD_TAB); });
    edit(ID_Outdent, [](EditorView* e) { e->CmdKeyExecute(wxSTC_CMD_BACKTAB); });
    const std::pair<int, CaseCommand> cases[] = {{ID_Upper, CaseCommand::Upper}, {ID_Lower, CaseCommand::Lower},
                                                 {ID_Title, CaseCommand::Title}, {ID_Invert, CaseCommand::Invert}};
    for (const auto& [id, command] : cases)
        edit(id, [command = command](EditorView* e) { changeCase(*e, command); });
    edit(ID_Duplicate, [](EditorView* e) { e->SelectionDuplicate(); });
    edit(ID_DeleteLine, [](EditorView* e) { e->LineDelete(); });
    edit(ID_MoveUp, [](EditorView* e) { e->MoveSelectedLinesUp(); });
    edit(ID_MoveDown, [](EditorView* e) { e->MoveSelectedLinesDown(); });
    edit(ID_Join, [](EditorView* e) { joinLines(*e); });
    for (int id = ID_SortAsc; id <= ID_SpacesToTabs; ++id)
        edit(id, [id](EditorView* e) { transformLines(*e, static_cast<LineCommand>(id - ID_SortAsc)); });

    edit(ID_CopyPath, [](EditorView* e) { copyText(e->path()); });
    edit(ID_CopyName, [](EditorView* e) { copyText(e->name()); });
    edit(ID_CopyFolder, [](EditorView* e) { copyText(wxFileName(e->path()).GetPath()); });
    edit(ID_InsertDate, [](EditorView* e) {
        e->ReplaceSelection(wxDateTime::Now().Format("%d/%m/%Y %H:%M"));
    });
    edit(ID_ReadOnly, [this](EditorView* e) {
        e->SetReadOnly(e->isBinary() || !e->GetReadOnly());
        refresh();
    });

    edit(ID_Bookmark, [](EditorView* e) { toggleBookmark(*e, e->GetCurrentLine()); });
    edit(ID_NextBookmark, [](EditorView* e) { gotoBookmark(*e, true); });
    edit(ID_PrevBookmark, [](EditorView* e) { gotoBookmark(*e, false); });
    edit(ID_ClearBookmarks, [](EditorView* e) { e->MarkerDeleteAll(kBookmarkMarker); });

    const std::pair<int, bool MainFrame::*> options[] = {
        {ID_Wrap, &MainFrame::m_wrap}, {ID_Whitespace, &MainFrame::m_whitespace},
        {ID_ShowEol, &MainFrame::m_eolMarks}, {ID_Guides, &MainFrame::m_guides},
        {ID_WrapSymbol, &MainFrame::m_wrapSymbol}};
    for (const auto& [id, option] : options) {
        Bind(wxEVT_MENU, [this, option = option](wxCommandEvent&) {
            this->*option = !(this->*option);
            for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) applyViewOptions(editorAt(i));
            syncMenus();
            saveSettings();
        }, id);
    }
    edit(ID_FoldAll, [](EditorView* e) { e->FoldAll(wxSTC_FOLDACTION_CONTRACT); });
    edit(ID_UnfoldAll, [](EditorView* e) { e->FoldAll(wxSTC_FOLDACTION_EXPAND); });

    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        m_showToolbar = !m_showToolbar;
        if (GetToolBar()) GetToolBar()->Show(m_showToolbar);
        SendSizeEvent();
        syncMenus();
        saveSettings();
    }, ID_Toolbar);
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) {
        const long style = GetWindowStyleFlag();
        SetWindowStyleFlag(event.IsChecked() ? style | wxSTAY_ON_TOP : style & ~wxSTAY_ON_TOP);
    }, ID_OnTop);
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) { ShowFullScreen(event.IsChecked()); }, ID_FullScreen);
    edit(ID_Summary, [this](EditorView* e) {
        const TextSummary s = summarize(*e);
        wxMessageBox(wxString::Format(U("Số dòng: %zu\nSố từ: %zu\nSố ký tự: %zu\nDung lượng: %zu byte\n"
                                        "Đang chọn: %zu ký tự"),
                                      s.lines, s.words, s.characters, s.bytes, s.selected),
                     e->name(), wxOK | wxICON_INFORMATION, this);
    });
}

} // namespace zen
