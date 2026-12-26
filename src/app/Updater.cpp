#include "app/Updater.h"

#include <wx/button.h>
#include <wx/config.h>
#include <wx/datetime.h>
#include <wx/dialog.h>
#include <wx/filename.h>
#include <wx/gauge.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/stream.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "app/Install.h"
#include "app/UiText.h"

namespace zen {
namespace {

const char* const kReleases = "https://github.com/chungtv/zen-editor/releases";
#ifdef __WXMSW__
const char* const kPlatform = "windows";
const char* const kInstallerName = "ZenEditor-update.exe";
#else
const char* const kPlatform = "macos";
const char* const kInstallerName = "ZenEditor-update.dmg";
#endif

// ZENEDITOR_UPDATE_URL points a test build at another manifest.
wxString manifestUrl()
{
    wxString url;
    if (!wxGetEnv("ZENEDITOR_UPDATE_URL", &url))
        url = wxString(kReleases) + "/latest/download/update.txt";
    return url;
}

// Installers are only taken from where this project publishes them.
bool trusted(const wxString& url)
{
    wxString test;
    if (wxGetEnv("ZENEDITOR_UPDATE_URL", &test)) return url.StartsWith(test.BeforeLast('/') + "/");
    return url.StartsWith(wxString(kReleases) + "/download/");
}

long today() { return static_cast<long>(wxDateTime::Now().GetModifiedJulianDayNumber()); }

class ReleaseDialog : public wxDialog {
public:
    enum { Install = wxID_HIGHEST + 1, Skip };

    ReleaseDialog(wxWindow* parent, const Release& release, bool selfInstall)
        : wxDialog(parent, wxID_ANY, U("Cập nhật ZenEditor"))
    {
        const int gap = FromDIP(8);
        auto* all = new wxBoxSizer(wxVERTICAL);
        const wxString title = U("Đã có ZenEditor ") + wxString::FromUTF8(release.version.c_str()) +
                               U(" (đang dùng " ZENEDITOR_VERSION ").");
        all->Add(new wxStaticText(this, wxID_ANY, title), 0, wxALL, gap * 2);
        const wxString notes = wxString::FromUTF8(release.notes.c_str());
        if (!notes.empty())
            all->Add(new wxTextCtrl(this, wxID_ANY, notes, wxDefaultPosition, FromDIP(wxSize(440, 180)),
                                    wxTE_MULTILINE | wxTE_READONLY),
                     1, wxEXPAND | wxLEFT | wxRIGHT, gap * 2);

        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        auto button = [&](const char* text, int result) {
            auto* b = new wxButton(this, wxID_ANY, U(text));
            b->Bind(wxEVT_BUTTON, [this, result](wxCommandEvent&) { EndModal(result); });
            return b;
        };
        buttons->Add(button("Bỏ qua bản này", Skip));
        buttons->AddStretchSpacer();
        buttons->Add(button("Để sau", wxID_CANCEL), 0, wxRIGHT, gap);
        auto* install = button(selfInstall ? "Cập nhật và mở lại" : "Mở trang tải", Install);
        install->SetDefault();
        buttons->Add(install);
        all->Add(buttons, 0, wxEXPAND | wxALL, gap * 2);
        SetEscapeId(wxID_NONE);
        Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
            if (e.GetKeyCode() == WXK_ESCAPE) EndModal(wxID_CANCEL);
            else e.Skip();
        });
        SetSizerAndFit(all);
        CentreOnParent();
    }
};

// Downloads the installer and checks it; ShowModal() gives wxID_OK when `file` is good.
class DownloadDialog : public wxDialog {
public:
    DownloadDialog(wxWindow* parent, const Release& release)
        : wxDialog(parent, wxID_ANY, U("Đang tải bản mới")), m_sha256(release.sha256)
    {
        const int gap = FromDIP(8);
        auto* all = new wxBoxSizer(wxVERTICAL);
        m_gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, FromDIP(wxSize(320, -1)));
        all->Add(m_gauge, 0, wxEXPAND | wxALL, gap * 2);
        all->Add(new wxButton(this, wxID_CANCEL, U("Hủy")), 0, wxALIGN_RIGHT | wxALL, gap);
        SetSizerAndFit(all);
        CentreOnParent();

        Bind(wxEVT_WEBREQUEST_STATE, &DownloadDialog::onState, this);
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
            const wxFileOffset total = m_request.GetBytesExpectedToReceive();
            if (total > 0)
                m_gauge->SetValue(static_cast<int>(std::min<wxFileOffset>(100, m_request.GetBytesReceived() * 100 / total)));
            else
                m_gauge->Pulse();
        });
        Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { cancel(); }, wxID_CANCEL);
        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { cancel(); });

        m_request = wxWebSession::GetDefault().CreateRequest(this, wxString::FromUTF8(release.url.c_str()));
        if (m_request.IsOk()) {
            m_request.SetStorage(wxWebRequest::Storage_File);
            m_request.Start();
            m_timer.SetOwner(this);
            m_timer.Start(150);
        } else {
            CallAfter([this] { fail(U("Không tải được bản mới.")); });
        }
    }

    const wxString& file() const { return m_file; }
    const wxString& error() const { return m_error; }

private:
    void onState(wxWebRequestEvent& event)
    {
        switch (event.GetState()) {
        case wxWebRequest::State_Completed: {
            if (event.GetResponse().GetStatus() != 200) return fail(U("Không tải được bản mới."));
            // The temporary file is removed when this handler returns.
            wxFileName target(wxFileName::GetTempDir(), kInstallerName);
            if (!wxRenameFile(event.GetDataFile(), target.GetFullPath(), true))
                return fail(U("Không lưu được file tải về."));
#ifdef __WXMSW__
            const std::filesystem::path path(target.GetFullPath().ToStdWstring());
#else
            const std::filesystem::path path(target.GetFullPath().utf8_string());
#endif
            if (sha256OfFile(path) != m_sha256) {
                wxRemoveFile(target.GetFullPath());
                return fail(U("File tải về không đúng mã kiểm tra nên đã bị xóa."));
            }
            m_file = target.GetFullPath();
            finish(wxID_OK);
            break;
        }
        case wxWebRequest::State_Failed:
        case wxWebRequest::State_Unauthorized:
            fail(U("Không tải được bản mới.\n") + event.GetErrorDescription());
            break;
        case wxWebRequest::State_Cancelled:
            finish(wxID_CANCEL);
            break;
        default:
            break;
        }
    }

    void fail(const wxString& error)
    {
        m_error = error;
        finish(wxID_ABORT);
    }

    // The dialog must outlive the request, so it closes when the request reports back.
    void cancel()
    {
        if (m_request.IsOk()) m_request.Cancel();
        else finish(wxID_CANCEL);
    }

    void finish(int result)
    {
        m_timer.Stop();
        if (IsModal()) EndModal(result);
    }

    std::string m_sha256;
    wxGauge* m_gauge;
    wxTimer m_timer;
    wxWebRequest m_request;
    wxString m_file, m_error;
};

} // namespace

Updater::Updater(wxWindow* window) : m_window(window)
{
    Bind(wxEVT_WEBREQUEST_STATE, &Updater::onState, this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        auto* config = wxConfigBase::Get();
        if (!config->ReadBool("/update/auto", true) || config->ReadLong("/update/lastCheck", 0) == today()) return;
        start(false);
    }, m_delay.GetId());
}

Updater::~Updater()
{
    Unbind(wxEVT_WEBREQUEST_STATE, &Updater::onState, this);
    if (m_request.IsOk() && m_request.GetState() == wxWebRequest::State_Active) m_request.Cancel();
}

void Updater::checkAtStartup() { m_delay.StartOnce(3000); }

void Updater::checkNow() { start(true); }

void Updater::start(bool manual)
{
    m_manual = m_manual || manual;
    if (m_request.IsOk() && m_request.GetState() == wxWebRequest::State_Active) return;
    m_request = wxWebSession::GetDefault().CreateRequest(this, manifestUrl());
    if (m_request.IsOk()) m_request.Start();
}

void Updater::onState(wxWebRequestEvent& event)
{
    const auto state = event.GetState();
    if (state == wxWebRequest::State_Active || state == wxWebRequest::State_Cancelled) return;
    const bool manual = m_manual;
    m_manual = false;

    std::optional<Release> release;
    if (state == wxWebRequest::State_Completed && event.GetResponse().GetStatus() == 200) {
        std::string text;
        if (wxInputStream* stream = event.GetResponse().GetStream()) {
            char buffer[4096];
            // A manifest is tiny; anything much larger is not one.
            while (text.size() < 64 * 1024 && stream->Read(buffer, sizeof buffer).LastRead())
                text.append(buffer, stream->LastRead());
        }
        release = parseRelease(text, kPlatform);
    }
    if (!release || !trusted(wxString::FromUTF8(release->url.c_str()))) {
        if (manual)
            wxMessageBox(U("Chưa kiểm tra được bản mới. Hãy xem lại kết nối mạng rồi thử lại."),
                         "ZenEditor", wxOK | wxICON_WARNING, m_window);
        return;
    }
    auto* config = wxConfigBase::Get();
    config->Write("/update/lastCheck", today());
    config->Flush();
    const bool newer = isNewerVersion(release->version, ZENEDITOR_VERSION);
    if (manual && !newer)
        wxMessageBox(U("Bạn đang dùng bản mới nhất (" ZENEDITOR_VERSION ")."), "ZenEditor",
                     wxOK | wxICON_INFORMATION, m_window);
    const wxString skipped = config->Read("/update/skipped", wxEmptyString);
    if (newer && (manual || skipped != wxString::FromUTF8(release->version.c_str())))
        // Not from inside the request's own event.
        CallAfter([this, found = *release] { offer(found); });
}

void Updater::offer(const Release& release)
{
    const bool selfInstall = canSelfInstall();
    const int choice = ReleaseDialog(m_window, release, selfInstall).ShowModal();
    if (choice == ReleaseDialog::Skip) {
        wxConfigBase::Get()->Write("/update/skipped", wxString::FromUTF8(release.version.c_str()));
        wxConfigBase::Get()->Flush();
    }
    if (choice != ReleaseDialog::Install) return;
    if (!selfInstall) {
        wxLaunchDefaultBrowser(wxString(kReleases) + "/latest");
        return;
    }
    DownloadDialog download(m_window, release);
    const int result = download.ShowModal();
    if (result == wxID_ABORT) wxMessageBox(download.error(), "ZenEditor", wxOK | wxICON_WARNING, m_window);
    if (result != wxID_OK) return;
    m_installer = download.file();
    m_window->Close();
}

void Updater::installPending()
{
    if (m_installer.empty()) return;
    if (!launchInstaller(m_installer))
        wxMessageBox(U("Không chạy được bộ cài:\n") + m_installer, "ZenEditor", wxOK | wxICON_WARNING);
    m_installer.clear();
}

} // namespace zen
