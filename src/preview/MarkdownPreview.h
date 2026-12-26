#pragma once

#include <filesystem>
#include <string>

#include <wx/panel.h>

class wxWebView;
class wxWebViewEvent;

namespace zen {

// Rendered view of a Markdown document. Loads nothing from the network and
// runs no script taken from the document.
class MarkdownPreview : public wxPanel {
public:
    MarkdownPreview(wxWindow* parent, bool dark);

    void show(std::string_view text, const std::filesystem::path& folder, bool latex);
    void showNotice(const wxString& message);
    void scrollTo(double fraction); // 0 = top, 1 = bottom
    wxWebView* view() const { return m_view; }
    bool dark() const { return m_dark; }

private:
    void setBody(const std::string& html);
    void onNavigating(wxWebViewEvent& event);

    bool m_dark;
    wxWebView* m_view = nullptr;
    bool m_loaded = false;
    std::string m_pending;
    double m_fraction = 0;
};

} // namespace zen
