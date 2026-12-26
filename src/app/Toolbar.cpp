// The toolbar, with line icons drawn here so that no image files are needed.
#include "app/MainFrame.h"

#include <wx/bmpbndl.h>
#include <wx/settings.h>
#include <wx/toolbar.h>

#include "app/Ids.h"
#include "app/UiText.h"

namespace zen {
namespace {

struct Button {
    int id; // 0 is a separator
    const char* label;
    const char* shape; // SVG inside a 16x16 view box
    bool check;
};

const Button kButtons[] = {
    {wxID_NEW, "Tệp mới", "<path d='M3.5 1.5h6l3 3v10h-9z M9.5 1.5v3h3 M8 7v5 M5.5 9.5h5'/>", false},
    {wxID_OPEN, "Mở file", "<path d='M1.5 13V3.5h4l1.5 2h6.5V7 M1.5 13l2-6h11l-2 6z'/>", false},
    {wxID_SAVE, "Lưu", "<path d='M2.5 2.5h9l2 2v9h-11z M5 2.5v4h5v-4 M5 13.5v-4h6v4'/>", false},
    {ID_SaveAll, "Lưu tất cả", "<path d='M4.500 4.500h8l2 2v8h-10z M6.500 14.500v-4h5v4 M1.500 11.500v-10h9'/>", false},
    {0, nullptr, nullptr, false},
    {wxID_CUT, "Cắt", "<path d='M4.500 1.500l6 9 M11.500 1.500l-6 9'/><circle cx='4' cy='12.500' r='2'/><circle cx='12' cy='12.500' r='2'/>", false},
    {wxID_COPY, "Sao chép", "<path d='M5.500 5.500h8v9h-8z M10.500 5.500v-4h-8v9h3'/>", false},
    {wxID_PASTE, "Dán", "<path d='M5.500 2.500h-2v12h9v-12h-2 M5.500 1.500h5v3h-5z'/>", false},
    {0, nullptr, nullptr, false},
    {wxID_UNDO, "Hoàn tác", "<path d='M5.500 2.500l-3 3l3 3 M2.500 5.500h7a4 4 0 0 1 0 8h-4'/>", false},
    {wxID_REDO, "Làm lại", "<path d='M10.500 2.500l3 3l-3 3 M13.500 5.500h-7a4 4 0 0 0 0 8h4'/>", false},
    {0, nullptr, nullptr, false},
    {ID_Find, "Tìm", "<circle cx='6.500' cy='6.500' r='4.500'/><path d='M10 10l4.500 4.500'/>", false},
    {ID_Replace, "Thay thế", "<circle cx='5.500' cy='5.500' r='3.500'/><path d='M8 8l2 2 M8.500 13.500h6 M12.500 11.500l2 2l-2 2'/>", false},
    {0, nullptr, nullptr, false},
    {wxID_ZOOM_IN, "Phóng to", "<circle cx='6.500' cy='6.500' r='4.500'/><path d='M10 10l4.500 4.500 M4 6.500h5 M6.500 4v5'/>", false},
    {wxID_ZOOM_OUT, "Thu nhỏ", "<circle cx='6.500' cy='6.500' r='4.500'/><path d='M10 10l4.500 4.500 M4 6.500h5'/>", false},
    {0, nullptr, nullptr, false},
    {ID_Wrap, "Ngắt dòng tự động", "<path d='M2 3h12 M2 8h10a2.500 2.500 0 0 1 0 5H8 M10 11l-2 2l2 2 M2 13h3'/>", true},
    {ID_Whitespace, "Hiện khoảng trắng", "<path d='M12.500 2.500h-6a3.500 3.500 0 0 0 0 7h2 M8.500 2.500v12 M11.500 2.500v12'/>", true},
    {0, nullptr, nullptr, false},
    {ID_Tree, "Cây thư mục", "<path d='M2 2.500h5 M4 2.500v11h3 M4 8h3 M9 6.500h5v3H9z M9 12h5v3H9z'/>", true},
    {ID_Preview, "Xem trước", "<path d='M1.500 8s2.500-4.500 6.500-4.500s6.500 4.500 6.500 4.500s-2.500 4.500-6.500 4.500s-6.500-4.500-6.500-4.500z'/><circle cx='8' cy='8' r='2'/>", true},
    {ID_SplitRight, "Chia đôi màn hình", "<path d='M1.500 2.500h13v11h-13z M8 2.500v11'/>", false},
    {wxID_PREFERENCES, "Cài đặt", "<path d='M2 4h12 M2 8h12 M2 12h12'/><circle cx='10' cy='4' r='1.700'/><circle cx='5' cy='8' r='1.700'/><circle cx='11' cy='12' r='1.700'/>", false},
};

wxBitmapBundle icon(const char* shape, const wxColour& colour)
{
    const wxString svg = wxString::Format(
        "<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16' viewBox='0 0 16 16' fill='none' "
        "stroke='%s' stroke-width='1.3' stroke-linecap='round' stroke-linejoin='round'>%s</svg>",
        colour.GetAsString(wxC2S_HTML_SYNTAX), shape);
    const auto utf8 = svg.utf8_str();
    return wxBitmapBundle::FromSVG(utf8.data(), wxSize(18, 18));
}

} // namespace

void MainFrame::buildToolbar()
{
    wxToolBar* bar = GetToolBar();
    if (!bar) bar = CreateToolBar(wxTB_HORIZONTAL | wxTB_FLAT);
    bar->ClearTools();
    const wxColour colour = wxSystemSettings::GetAppearance().IsDark() ? wxColour(0xD6, 0xDB, 0xE1)
                                                                       : wxColour(0x1A, 0x36, 0x52);
    bar->SetToolBitmapSize(FromDIP(wxSize(18, 18)));
    bool separated = true;
    for (const Button& b : kButtons) {
#ifdef __WXOSX__
        // The window title bar is short of room, and these keys are universal.
        if (b.id == wxID_CUT || b.id == wxID_COPY || b.id == wxID_PASTE) continue;
#endif
        if (!b.id && separated) continue;
        separated = !b.id;
        if (!b.id) {
            bar->AddSeparator();
            continue;
        }
        bar->AddTool(b.id, U(b.label), icon(b.shape, colour), U(b.label),
                     b.check ? wxITEM_CHECK : wxITEM_NORMAL);
    }
    bar->Realize();
    bar->Show(m_showToolbar);
}

} // namespace zen
