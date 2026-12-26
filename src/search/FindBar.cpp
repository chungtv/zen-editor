#include "search/FindBar.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/stc/stc.h>
#include <wx/textctrl.h>

#include "app/UiText.h"

namespace zen {

FindBar::FindBar(wxWindow* parent, std::function<wxStyledTextCtrl*()> editor)
    : wxPanel(parent), m_editor(std::move(editor))
{
    const int gap = FromDIP(4);
    auto button = [this](wxSizer* row, const char* label, std::function<void()> action) {
        auto* b = new wxButton(this, wxID_ANY, U(label), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        b->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
        row->Add(b, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(4));
    };
    auto field = [this](const char* hint) {
        auto* text = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                    FromDIP(wxSize(180, -1)), wxTE_PROCESS_ENTER);
        text->SetHint(U(hint));
        return text;
    };

    auto* findRow = new wxBoxSizer(wxHORIZONTAL);
    findRow->Add(m_find = field("Tìm"), 0, wxALIGN_CENTER_VERTICAL);
    button(findRow, "Trước", [this] { next(false); });
    button(findRow, "Sau", [this] { next(true); });
    m_case = new wxCheckBox(this, wxID_ANY, "Aa");
    m_case->SetToolTip(U("Phân biệt hoa thường"));
    m_word = new wxCheckBox(this, wxID_ANY, U("Từ"));
    m_word->SetToolTip(U("Khớp nguyên từ"));
    m_regex = new wxCheckBox(this, wxID_ANY, "Regex");
    for (auto* box : {m_case, m_word, m_regex})
        findRow->Add(box, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(8));
    button(findRow, "Thư mục", [this] { if (onFolderSearch) onFolderSearch(); });
    button(findRow, "✕", [this] { if (onClose) onClose(); });
    // The message gives up its space first when the window is narrow.
    m_message = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                 wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    findRow->Add(m_message, 1, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(8));

    auto* replaceRow = new wxBoxSizer(wxHORIZONTAL);
    replaceRow->Add(m_replace = field("Thay bằng"), 0, wxALIGN_CENTER_VERTICAL);
    button(replaceRow, "Thay", [this] {
        if (auto* e = m_editor()) report(replaceNext(*e, options(), m_replace->GetValue()));
    });
    button(replaceRow, "Thay tất cả", [this] {
        auto* e = m_editor();
        if (!e) return;
        const int count = replaceAll(*e, options(), m_replace->GetValue());
        if (count < 0) report(Found::BadPattern);
        else setMessage(wxString::Format(U("Đã thay %d chỗ"), count));
    });
    m_replaceRow = replaceRow;

    auto* rows = new wxBoxSizer(wxVERTICAL);
    rows->Add(findRow, 0, wxEXPAND | wxALL, gap);
    rows->Add(replaceRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(rows);

    m_find->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { next(!wxGetKeyState(WXK_SHIFT)); });
    m_find->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { setMessage(wxEmptyString); });
    m_replace->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
        if (auto* e = m_editor()) report(replaceNext(*e, options(), m_replace->GetValue()));
    });
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
        if (event.GetKeyCode() == WXK_ESCAPE && onClose) onClose();
        else event.Skip();
    });
}

void FindBar::activate(bool replace, const wxString& initial)
{
    GetSizer()->Show(m_replaceRow, replace, true);
    if (!initial.empty()) m_find->ChangeValue(initial);
    SetMinSize(GetSizer()->GetMinSize());
    Layout();
    m_find->SetFocus();
    m_find->SelectAll();
}

bool FindBar::replaceMode() const { return GetSizer()->IsShown(m_replaceRow); }

SearchOptions FindBar::options() const
{
    return {m_find->GetValue().utf8_string(), m_case->IsChecked(), m_word->IsChecked(),
            m_regex->IsChecked()};
}

void FindBar::next(bool forward)
{
    if (auto* editor = m_editor()) report(findNext(*editor, options(), forward));
}

void FindBar::setMessage(const wxString& message) { m_message->SetLabel(message); }

void FindBar::report(Found result)
{
    switch (result) {
    case Found::Yes: setMessage(wxEmptyString); break;
    case Found::Wrapped: setMessage(U("Đã quay vòng")); break;
    case Found::No: setMessage(U("Không tìm thấy")); break;
    case Found::BadPattern: setMessage(U("Biểu thức regex không hợp lệ")); break;
    }
}

} // namespace zen
