#pragma once

#include <functional>

#include <wx/panel.h>

#include "search/TextSearch.h"

class wxButton;
class wxCheckBox;
class wxStaticText;
class wxStyledTextCtrl;
class wxTextCtrl;

namespace zen {

class FindBar : public wxPanel {
public:
    FindBar(wxWindow* parent, std::function<wxStyledTextCtrl*()> editor);

    void activate(bool replace, const wxString& initial);
    void next(bool forward);
    SearchOptions options() const;
    bool replaceMode() const;
    void setMessage(const wxString& message);

    std::function<void()> onFolderSearch;
    std::function<void()> onClose;

private:
    void report(Found result);

    std::function<wxStyledTextCtrl*()> m_editor;
    wxTextCtrl* m_find;
    wxTextCtrl* m_replace;
    wxCheckBox* m_case;
    wxCheckBox* m_word;
    wxCheckBox* m_regex;
    wxStaticText* m_message;
    wxSizer* m_replaceRow;
};

} // namespace zen
