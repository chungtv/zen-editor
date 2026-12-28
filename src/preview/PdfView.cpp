// Windows: the PDF viewer built into Edge, with its own search, zoom and print.
#include "preview/PdfView.h"

#include <algorithm>

#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/utils.h>
#include <wx/webview.h>

#include "document/FileIO.h"

namespace zen {
namespace {

bool opensOutside(const wxString& url)
{
    return url.StartsWith("http://") || url.StartsWith("https://") || url.StartsWith("mailto:");
}

} // namespace

PdfView::PdfView(wxWindow* parent) : wxPanel(parent)
{
#ifdef __WXMSW__
    const bool available = wxWebView::IsBackendAvailable(wxWebViewBackendEdge);
    const char* backend = wxWebViewBackendEdge;
#else
    const bool available = true;
    const char* backend = wxWebViewBackendDefault;
#endif
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    if (available) {
        m_view = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition, wxDefaultSize,
                                backend, wxBORDER_NONE);
        // Links in the document open in the browser, never in this view.
        m_view->Bind(wxEVT_WEBVIEW_NAVIGATING, [](wxWebViewEvent& e) {
            if (!opensOutside(e.GetURL())) return;
            e.Veto();
            wxLaunchDefaultBrowser(e.GetURL());
        });
        m_view->Bind(wxEVT_WEBVIEW_NEWWINDOW, [](wxWebViewEvent& e) {
            e.Veto();
            if (opensOutside(e.GetURL())) wxLaunchDefaultBrowser(e.GetURL());
        });
        m_host = m_view;
    } else {
        m_host = new wxStaticText(this, wxID_ANY, wxString::FromUTF8(
            "Cần cài Microsoft Edge WebView2 Runtime để xem PDF."));
    }
    sizer->Add(m_host, 1, wxEXPAND);
    SetSizer(sizer);
}

bool PdfView::load(const wxString& path)
{
    if (!m_view) return true;
    const wxString url = wxString::FromUTF8(fileUrl(std::string(path.utf8_str())));
    if (url == m_url) m_view->Reload(wxWEBVIEW_RELOAD_NO_CACHE);
    else m_view->LoadURL(url);
    m_url = url;
    return true;
}

void PdfView::copy()
{
    if (m_view) m_view->Copy();
}

void PdfView::selectAll()
{
    if (m_view) m_view->SelectAll();
}

void PdfView::zoom(int step)
{
    if (!m_view) return;
    const float factor = step == 0 ? 1.0f : m_view->GetZoomFactor() * (step > 0 ? 1.2f : 1 / 1.2f);
    m_view->SetZoomFactor(std::clamp(factor, 0.25f, 5.0f));
}

int PdfView::pageCount() const { return 0; }

void PdfView::SetFocus() { m_host->SetFocus(); }

} // namespace zen
