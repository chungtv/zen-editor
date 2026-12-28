#pragma once

#include <wx/panel.h>

class wxWebView;

#ifdef __OBJC__
@class PDFView;
#else
class PDFView;
#endif

namespace zen {

// Read-only view of a PDF file, drawn by what the system already has:
// PDFKit on macOS, the viewer of Edge (WebView2) on Windows.
class PdfView : public wxPanel {
public:
    explicit PdfView(wxWindow* parent);

    // Also reloads, staying on the same page where possible. False if the
    // file cannot be shown (known at once only on macOS).
    bool load(const wxString& path);
    void copy();
    void selectAll();
    void zoom(int step); // +1, -1, or 0 to fit the width again
    int pageCount() const; // 0 when not known
    void SetFocus() override;

private:
    wxWindow* m_host = nullptr;
#ifdef __APPLE__
    PDFView* m_view = nullptr; // owned by m_host
#else
    wxWebView* m_view = nullptr;
    wxString m_url;
#endif
};

} // namespace zen
