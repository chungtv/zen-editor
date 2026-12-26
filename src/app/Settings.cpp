// What the user can choose, how it is remembered, and the dialog for it.
#include "app/MainFrame.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/config.h>
#include <wx/dialog.h>
#include <wx/fontenum.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/toolbar.h>
#include <wx/webview.h>

#include "app/UiText.h"
#include "editor/Theme.h"
#include "preview/MarkdownPreview.h"

namespace zen {
namespace {

constexpr int kMinZoom = -8, kMaxZoom = 20;

struct Options {
    EditorPrefs editor;
    bool wrap, whitespace, eol, guides, wrapSymbol, toolbar, updates;
};

class SettingsDialog : public wxDialog {
public:
    SettingsDialog(wxWindow* parent, const Options& options)
        : wxDialog(parent, wxID_ANY, U("Cài đặt")), m_options(options)
    {
        const int gap = FromDIP(8);
        auto* grid = new wxFlexGridSizer(2, gap, gap * 2);
        auto label = [&](const char* text) {
            grid->Add(new wxStaticText(this, wxID_ANY, U(text)), 0, wxALIGN_CENTER_VERTICAL);
        };

        // Code fonts only, the default first.
        wxArrayString faces = wxFontEnumerator::GetFacenames(wxFONTENCODING_SYSTEM, true);
        faces.Sort();
        m_font = new wxChoice(this, wxID_ANY);
        m_font->Append(U("Mặc định (") + defaultFontFace() + ")");
        for (const auto& face : faces)
            if (!face.StartsWith(".") && !face.StartsWith("@")) m_font->Append(face);
        const wxString chosen = wxString::FromUTF8(options.editor.font.c_str());
        if (!chosen.empty() && m_font->FindString(chosen) == wxNOT_FOUND) m_font->Append(chosen);
        label("Font chữ");
        grid->Add(m_font, 0, wxEXPAND);

        auto spin = [&](const char* text, int min, int max, int value) {
            label(text);
            auto* control = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                           FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, min, max, value);
            grid->Add(control);
            return control;
        };
        m_size = spin("Cỡ chữ", 8, 40, defaultFontSize());
        m_tab = spin("Độ rộng Tab", 1, 8, 4);

        auto* boxes = new wxBoxSizer(wxVERTICAL);
        auto check = [&](const char* text) {
            auto* box = new wxCheckBox(this, wxID_ANY, U(text));
            boxes->Add(box, 0, wxTOP, gap);
            return box;
        };
        m_spaces = check("Phím Tab chèn khoảng trắng (file mới)");
        m_wrap = check("Ngắt dòng tự động");
        m_whitespace = check("Hiện khoảng trắng");
        m_eol = check("Hiện ký tự xuống dòng");
        m_guides = check("Hiện đường thụt lề");
        m_wrapSymbol = check("Hiện dấu ngắt dòng");
        m_toolbar = check("Hiện thanh công cụ");
        m_updates = check("Tự kiểm tra bản mới khi mở app");

        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        auto* reset = new wxButton(this, wxID_ANY, U("Mặc định"));
        reset->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            show(Options{EditorPrefs{}, false, false, false, true, false, true, true});
        });
        buttons->Add(reset);
        buttons->AddStretchSpacer();
        buttons->Add(new wxButton(this, wxID_CANCEL, U("Hủy")), 0, wxRIGHT, gap);
        auto* ok = new wxButton(this, wxID_OK, U("Lưu"));
        ok->SetDefault();
        buttons->Add(ok);

        auto* all = new wxBoxSizer(wxVERTICAL);
        all->Add(grid, 0, wxEXPAND | wxALL, gap * 2);
        all->Add(boxes, 0, wxLEFT | wxRIGHT, gap * 2);
        all->Add(buttons, 0, wxEXPAND | wxALL, gap * 2);
        show(options);
        SetSizerAndFit(all);
        CentreOnParent();
    }

    Options result() const
    {
        Options o = m_options;
        o.editor.font = m_font->GetSelection() <= 0 ? std::string() : std::string(m_font->GetStringSelection().utf8_str());
        o.editor.fontSize = m_size->GetValue() == defaultFontSize() ? 0 : m_size->GetValue();
        o.editor.tabWidth = m_tab->GetValue();
        o.editor.useSpaces = m_spaces->GetValue();
        o.wrap = m_wrap->GetValue();
        o.whitespace = m_whitespace->GetValue();
        o.eol = m_eol->GetValue();
        o.guides = m_guides->GetValue();
        o.wrapSymbol = m_wrapSymbol->GetValue();
        o.toolbar = m_toolbar->GetValue();
        o.updates = m_updates->GetValue();
        return o;
    }

private:
    void show(const Options& o)
    {
        const wxString face = wxString::FromUTF8(o.editor.font.c_str());
        if (face.empty()) m_font->SetSelection(0);
        else m_font->SetStringSelection(face);
        m_size->SetValue(o.editor.fontSize ? o.editor.fontSize : defaultFontSize());
        m_tab->SetValue(o.editor.tabWidth);
        m_spaces->SetValue(o.editor.useSpaces);
        m_wrap->SetValue(o.wrap);
        m_whitespace->SetValue(o.whitespace);
        m_eol->SetValue(o.eol);
        m_guides->SetValue(o.guides);
        m_wrapSymbol->SetValue(o.wrapSymbol);
        m_toolbar->SetValue(o.toolbar);
        m_updates->SetValue(o.updates);
    }

    Options m_options;
    wxChoice* m_font;
    wxSpinCtrl* m_size;
    wxSpinCtrl* m_tab;
    wxCheckBox *m_spaces, *m_wrap, *m_whitespace, *m_eol, *m_guides, *m_wrapSymbol, *m_toolbar,
        *m_updates;
};

} // namespace

void MainFrame::loadSettings()
{
    auto* config = wxConfigBase::Get();
    m_wrap = config->ReadBool("/view/wrap", false);
    m_whitespace = config->ReadBool("/view/whitespace", false);
    m_eolMarks = config->ReadBool("/view/eol", false);
    m_guides = config->ReadBool("/view/guides", true);
    m_wrapSymbol = config->ReadBool("/view/wrapSymbol", false);
    m_showToolbar = config->ReadBool("/view/toolbar", true);
    m_zoom = std::clamp(static_cast<int>(config->ReadLong("/editor/zoom", 0)), kMinZoom, kMaxZoom);

    EditorPrefs& prefs = editorPrefs();
    prefs.font = config->Read("/editor/font", wxEmptyString).utf8_string();
    const int size = static_cast<int>(config->ReadLong("/editor/fontSize", 0));
    prefs.fontSize = size ? std::clamp(size, 8, 40) : 0;
    prefs.tabWidth = std::clamp(static_cast<int>(config->ReadLong("/editor/tabWidth", 4)), 1, 8);
    prefs.useSpaces = config->ReadBool("/editor/useSpaces", false);
}

// Written at once, so that a choice survives even if the app is killed.
void MainFrame::saveSettings()
{
    auto* config = wxConfigBase::Get();
    config->Write("/view/wrap", m_wrap);
    config->Write("/view/whitespace", m_whitespace);
    config->Write("/view/eol", m_eolMarks);
    config->Write("/view/guides", m_guides);
    config->Write("/view/wrapSymbol", m_wrapSymbol);
    config->Write("/view/toolbar", m_showToolbar);
    config->Write("/editor/zoom", static_cast<long>(m_zoom));
    const EditorPrefs& prefs = editorPrefs();
    config->Write("/editor/font", wxString::FromUTF8(prefs.font.c_str()));
    config->Write("/editor/fontSize", static_cast<long>(prefs.fontSize));
    config->Write("/editor/tabWidth", static_cast<long>(prefs.tabWidth));
    config->Write("/editor/useSpaces", prefs.useSpaces);
    config->Flush();
}

// One zoom level for every tab, whether it comes from the menu or the mouse wheel.
void MainFrame::setZoom(int zoom)
{
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    const bool changed = zoom != m_zoom;
    m_zoom = zoom;
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i)
        if (editorAt(i)->GetZoom() != zoom) editorAt(i)->SetZoom(zoom);
    zoomPreview();
    if (changed) saveSettings();
}

void MainFrame::zoomPreview()
{
    if (!m_preview) return;
    const int normal = defaultFontSize();
    const int size = editorPrefs().fontSize ? editorPrefs().fontSize : normal;
    m_preview->view()->SetZoomFactor(std::max(0.5f, static_cast<float>(size + m_zoom) / normal));
}

void MainFrame::showSettings()
{
    SettingsDialog dialog(this, {editorPrefs(), m_wrap, m_whitespace, m_eolMarks, m_guides,
                                 m_wrapSymbol, m_showToolbar,
                                 wxConfigBase::Get()->ReadBool("/update/auto", true)});
    if (dialog.ShowModal() != wxID_OK) return;
    const Options o = dialog.result();
    const bool resized = o.editor.fontSize != editorPrefs().fontSize;
    editorPrefs() = o.editor;
    m_wrap = o.wrap;
    m_whitespace = o.whitespace;
    m_eolMarks = o.eol;
    m_guides = o.guides;
    m_wrapSymbol = o.wrapSymbol;
    m_showToolbar = o.toolbar;
    // A newly chosen size is shown as chosen.
    if (resized) m_zoom = 0;
    applySettings();
    wxConfigBase::Get()->Write("/update/auto", o.updates);
    saveSettings();
}

void MainFrame::applySettings()
{
    for (std::size_t i = 0; i < m_tabs->GetPageCount(); ++i) {
        EditorView* e = editorAt(i);
        e->applyPrefs();
        e->SetZoom(m_zoom);
        applyViewOptions(e);
    }
    if (GetToolBar()) GetToolBar()->Show(m_showToolbar);
    SendSizeEvent();
    zoomPreview();
    syncMenus();
}

} // namespace zen
