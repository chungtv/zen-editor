#include "preview/MarkdownPreview.h"

#include <algorithm>
#include <cctype>

#include <wx/sizer.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>
#include <wx/webview.h>

#include "document/FileIO.h"
#include "editor/EditorView.h"
#include "preview/LatexRender.h"
#include "preview/MarkdownRender.h"

namespace fs = std::filesystem;

namespace zen {
namespace {

constexpr std::uintmax_t kMaxImage = 5 * 1024 * 1024;

std::string fileText(const fs::path& path)
{
    std::string bytes;
    if (!readFile(path, bytes).empty()) bytes.clear();
    return bytes;
}

fs::path katexFolder()
{
    return toPath(wxStandardPaths::Get().GetResourcesDir() + "/katex");
}

// KaTeX's style sheet with its fonts embedded: the page cannot read files.
std::string katexStyle()
{
    std::string css = fileText(katexFolder() / "katex.min.css");
    const std::string open = "url(fonts/";
    for (auto pos = css.find(open); pos != std::string::npos; pos = css.find(open, pos + 1)) {
        const auto end = css.find(')', pos);
        const std::string name = css.substr(pos + open.size(), end - pos - open.size());
        if (!name.ends_with(".woff2")) continue;
        const std::string font = fileText(katexFolder() / "fonts" / name);
        css.replace(pos, end - pos + 1, "url(data:font/woff2;base64," + base64(font) + ")");
    }
    return css;
}

std::string page(bool dark)
{
    const std::string colors = dark
        ? ":root{color-scheme:dark;--bg:#1e1f22;--fg:#d4d7dd;--muted:#8b929c;--line:#3a3d43;--code:#2b2d31;--link:#58a6ff}"
        : ":root{color-scheme:light;--bg:#fff;--fg:#1f2328;--muted:#656d76;--line:#d0d7de;--code:#f6f8fa;--link:#0969da}";
    return "<!doctype html><html><head><meta charset=\"utf-8\">"
           "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; "
           "img-src data:; font-src data:; style-src 'unsafe-inline'; script-src 'nonce-zen' 'unsafe-eval'\">"
           "<style>" + katexStyle() + "</style><style>" + colors +
           "body{background:var(--bg);color:var(--fg);font:14px/1.6 -apple-system,'Segoe UI',sans-serif;"
           "margin:0;padding:16px 24px 48px;word-wrap:break-word}"
           "h1,h2{border-bottom:1px solid var(--line);padding-bottom:.25em}a{color:var(--link)}"
           "img{max-width:100%}pre,code{font:12.5px Menlo,Consolas,monospace;background:var(--code);border-radius:6px}"
           "code{padding:.15em .35em}pre{padding:12px;overflow:auto}pre code{padding:0}"
           "blockquote{margin:0;padding-left:14px;border-left:4px solid var(--line);color:var(--muted)}"
           "table{border-collapse:collapse;display:block;overflow:auto}td,th{border:1px solid var(--line);padding:4px 10px}"
           "hr{border:0;border-top:1px solid var(--line)}.notice{color:var(--muted)}"
           // Used by the LaTeX rendering.
           ".pb{display:block;height:.8em}.center,.title,.caption{text-align:center}.title h1{border:0}"
           ".caption{color:var(--muted);margin:6px 0}.block{margin:10px 0}.ref{color:var(--muted)}"
           ".caps{font-variant:small-caps}li.labelled{list-style:none}.center table{margin:0 auto;width:max-content}"
           "</style></head><body><main id=\"c\"></main>"
           "<script nonce=\"zen\">" + fileText(katexFolder() / "katex.min.js") + "</script>"
           "<script nonce=\"zen\">"
           "function zenShow(html){const c=document.getElementById('c');c.innerHTML=html;"
           "for(const e of c.querySelectorAll('x-equation')){const s=document.createElement('span');"
           "if(window.katex)katex.render(e.textContent,s,{displayMode:e.getAttribute('type')==='display',"
           "throwOnError:false,trust:false});else s.textContent=e.textContent;e.replaceWith(s);}}"
           "function zenScroll(f){window.scrollTo(0,f*(document.body.scrollHeight-window.innerHeight));}"
           "window.zen.postMessage('ready');"
           "</script></body></html>";
}

wxString jsString(const std::string& utf8)
{
    std::string out = "\"";
    for (char c : utf8) {
        if (c == '\\' || c == '"') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\0') out += " ";
        else out += c;
    }
    out += '"';
    wxString s = wxString::FromUTF8(out);
    s.Replace(wxString(wxUniChar(0x2028)), "\\u2028");
    s.Replace(wxString(wxUniChar(0x2029)), "\\u2029");
    return s;
}

std::string mimeType(std::string ext)
{
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".webp") return "image/webp";
    if (ext == ".svg") return "image/svg+xml";
    return {};
}

} // namespace

MarkdownPreview::MarkdownPreview(wxWindow* parent, bool dark) : wxPanel(parent), m_dark(dark)
{
#ifdef __WXMSW__
    const char* backend = wxWebViewBackendEdge; // the old IE engine ignores the page policy
#else
    const char* backend = wxWebViewBackendDefault;
#endif
    m_view = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition, wxDefaultSize,
                            backend, wxBORDER_NONE);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_view, 1, wxEXPAND);
    SetSizer(sizer);

    m_view->Bind(wxEVT_WEBVIEW_NAVIGATING, &MarkdownPreview::onNavigating, this);
    m_view->Bind(wxEVT_WEBVIEW_NEWWINDOW, [](wxWebViewEvent& e) { e.Veto(); });
    // The page reports itself ready: "loaded" events also fire for the blank
    // page the view starts with.
    m_view->AddScriptMessageHandler("zen");
    m_view->Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, [this](wxWebViewEvent&) {
        m_loaded = true;
        setBody(m_pending);
    });
    m_view->SetPage(wxString::FromUTF8(page(dark)), "about:blank");
}

void MarkdownPreview::setBody(const std::string& html)
{
    m_pending = html;
    if (!m_loaded) return;
    m_view->RunScriptAsync("zenShow(" + jsString(html) + ")");
    scrollTo(m_fraction);
}

namespace {

// \includegraphics usually leaves the extension out.
fs::path withImageExtension(const fs::path& path)
{
    if (path.has_extension()) return path;
    const char* const extensions[] = {".png", ".jpg", ".jpeg"};
    for (const char* extension : extensions) {
        fs::path candidate = path;
        candidate += extension;
        std::error_code missing;
        if (fs::is_regular_file(candidate, missing)) return candidate;
    }
    return path;
}

// A data: URI for an image next to the document, or "".
std::string embeddedImage(const fs::path& folder, const std::string& name, bool latex)
{
    fs::path path = folder / fs::path(std::u8string(name.begin(), name.end()));
    if (latex) path = withImageExtension(path);
    const std::string mime = mimeType(path.extension().string());
    std::error_code ec;
    if (mime.empty() || !fs::is_regular_file(path, ec) || fs::file_size(path, ec) > kMaxImage) return {};
    return "data:" + mime + ";base64," + base64(fileText(path));
}

} // namespace

void MarkdownPreview::show(std::string_view text, const fs::path& folder, bool latex)
{
    const ImageLoader images = [&folder, latex](const std::string& name) {
        return embeddedImage(folder, name, latex);
    };
    setBody(latex ? renderLatex(text, images) : renderMarkdown(text, images));
}

void MarkdownPreview::showNotice(const wxString& message)
{
    setBody("<p class=\"notice\">" + message.utf8_string() + "</p>");
}

void MarkdownPreview::scrollTo(double fraction)
{
    m_fraction = fraction;
    if (m_loaded) m_view->RunScriptAsync("zenScroll(" + wxString::FromCDouble(fraction, 4) + ")");
}

void MarkdownPreview::onNavigating(wxWebViewEvent& event)
{
    const wxString url = event.GetURL();
    // Our own page loads first; WebView2 reports it under a data: address.
    if (!m_loaded || url == "about:blank") return;
    event.Veto();
    if (url.StartsWith("http://") || url.StartsWith("https://") || url.StartsWith("mailto:"))
        wxLaunchDefaultBrowser(url);
}

} // namespace zen
