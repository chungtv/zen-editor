// The folder shown on the left. Sub folders are read when first expanded.
#pragma once

#include <functional>

#include <wx/treectrl.h>

namespace zen {

class FolderTree : public wxTreeCtrl {
public:
    explicit FolderTree(wxWindow* parent);

    void setRoot(const wxString& folder);
    const wxString& root() const { return m_root; }
    void reload();
    void clear();

    std::function<void(const wxString&)> onOpenFile;

private:
    wxTreeItemId addItem(const wxTreeItemId& parent, const wxString& path, const wxString& name,
                         bool folder);
    void populate(const wxTreeItemId& item);
    void onMenu(wxTreeEvent& event);

    wxString m_root;
};

} // namespace zen
