#include "workspace/FolderTree.h"

#include <algorithm>

#include <wx/artprov.h>
#include <wx/clipbrd.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/imaglist.h>
#include <wx/log.h>
#include <wx/menu.h>

#include "app/UiText.h"

namespace zen {
namespace {

struct Entry : wxTreeItemData {
    Entry(const wxString& p, bool f) : path(p), folder(f) {}
    wxString path;
    bool folder;
    bool loaded = false;
};

} // namespace

FolderTree::FolderTree(wxWindow* parent)
    : wxTreeCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxTR_HAS_BUTTONS | wxTR_NO_LINES | wxBORDER_NONE)
{
    const wxSize size = FromDIP(wxSize(16, 16));
    auto* images = new wxImageList(size.x, size.y);
    images->Add(wxArtProvider::GetBitmap(wxART_FOLDER, wxART_LIST, size));
    images->Add(wxArtProvider::GetBitmap(wxART_NORMAL_FILE, wxART_LIST, size));
    AssignImageList(images);

    Bind(wxEVT_TREE_ITEM_EXPANDING, [this](wxTreeEvent& e) { populate(e.GetItem()); });
    Bind(wxEVT_TREE_ITEM_ACTIVATED, [this](wxTreeEvent& e) {
        auto* entry = static_cast<Entry*>(GetItemData(e.GetItem()));
        if (!entry) return;
        if (entry->folder) Toggle(e.GetItem());
        else if (onOpenFile) onOpenFile(entry->path);
    });
    Bind(wxEVT_TREE_ITEM_MENU, &FolderTree::onMenu, this);
}

wxTreeItemId FolderTree::addItem(const wxTreeItemId& parent, const wxString& path,
                                 const wxString& name, bool folder)
{
    auto* data = new Entry(path, folder);
    const int image = folder ? 0 : 1;
    const wxTreeItemId item = parent.IsOk() ? AppendItem(parent, name, image, image, data)
                                            : AddRoot(name, image, image, data);
    if (folder) SetItemHasChildren(item);
    return item;
}

void FolderTree::setRoot(const wxString& folder)
{
    m_root = folder;
    DeleteAllItems();
    const wxFileName name = wxFileName::DirName(folder);
    const wxString label = name.GetDirCount() ? name.GetDirs().Last() : folder;
    const auto item = addItem({}, folder, label, true);
    populate(item);
    Expand(item);
}

void FolderTree::clear()
{
    m_root.clear();
    DeleteAllItems();
}

void FolderTree::reload()
{
    if (!m_root.empty()) setRoot(m_root);
}

void FolderTree::populate(const wxTreeItemId& item)
{
    auto* entry = static_cast<Entry*>(GetItemData(item));
    if (!entry || !entry->folder || entry->loaded) return;
    entry->loaded = true;

    const wxLogNull quiet; // unreadable folders just show up empty
    wxDir dir(entry->path);
    if (!dir.IsOpened()) return;
    auto list = [&dir](int flags) {
        wxArrayString names;
        wxString name;
        for (bool more = dir.GetFirst(&name, wxEmptyString, flags); more; more = dir.GetNext(&name))
            if (name != ".git" && name != ".DS_Store") names.push_back(name);
        names.Sort([](const wxString& a, const wxString& b) { return a.CmpNoCase(b); });
        return names;
    };
    for (const bool folder : {true, false})
        for (const auto& name : list((folder ? wxDIR_DIRS : wxDIR_FILES) | wxDIR_HIDDEN))
            addItem(item, wxFileName(entry->path, name).GetFullPath(), name, folder);
    if (GetChildrenCount(item, false) == 0) SetItemHasChildren(item, false);
}

void FolderTree::onMenu(wxTreeEvent& event)
{
    auto* entry = static_cast<Entry*>(GetItemData(event.GetItem()));
    if (!entry) return;
    const wxString path = entry->path;
    wxMenu menu;
    const int refresh = menu.Append(wxID_ANY, U("Làm mới cây thư mục"))->GetId();
    const int copy = menu.Append(wxID_ANY, U("Chép đường dẫn"))->GetId();
    const int chosen = GetPopupMenuSelectionFromUser(menu);
    if (chosen == refresh) CallAfter([this] { reload(); });
    if (chosen == copy && wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(path));
        wxTheClipboard->Close();
    }
}

} // namespace zen
