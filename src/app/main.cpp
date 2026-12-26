#include <wx/app.h>
#include <wx/filename.h>
#include <wx/snglinst.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include "app/MainFrame.h"
#ifdef __WXOSX__
#include "app/Services_mac.h"
#endif
#ifdef __WXMSW__
#include "app/Forward_win.h"
#endif

class ZenApp : public wxApp {
public:
    bool OnInit() override
    {
        SetAppName("ZenEditor");
        SetVendorName("ZENTECH");
        SetAppearance(Appearance::System);
        // Only one running copy owns the session; extra copies would overwrite it.
        const bool first = !m_single.Create("ZenEditor-" + wxGetUserId()) || !m_single.IsAnotherRunning();
#ifdef __WXMSW__
        if (!first) {
            // Relative paths mean something only in this process.
            wxArrayString paths;
            for (int i = 1; i < argc; ++i) {
                wxFileName name{wxString(argv[i])};
                name.MakeAbsolute();
                paths.push_back(name.GetFullPath());
            }
            if (zen::forwardToRunning(paths)) return false;
        }
#endif
        wxString sessionDir;
        if (first) {
            if (!wxGetEnv("ZENEDITOR_DATA_DIR", &sessionDir))
                sessionDir = wxStandardPaths::Get().GetUserDataDir();
        }
        m_frame = new zen::MainFrame(sessionDir);
#ifdef __WXMSW__
        m_frame->SetIcon(wxICON(aaaaaaaa));
        if (first)
            m_server = std::make_unique<zen::OpenServer>([this](const wxArrayString& paths) {
                // Answer the other process first; opening may show a dialog.
                m_frame->CallAfter([this, paths] {
                    if (m_frame->IsIconized()) m_frame->Iconize(false);
                    m_frame->Raise();
                    for (const auto& path : paths) m_frame->openFile(path);
                });
            });
#endif
        m_frame->Show();
        if (first) m_frame->checkForUpdatesAtStartup();
#ifdef __WXOSX__
        zen::registerFinderService([this](const wxArrayString& files) { MacOpenFiles(files); });
#endif
        for (int i = 1; i < argc; ++i) m_frame->openFile(wxString(argv[i]));
        return true;
    }

#ifdef __WXOSX__
    // Finder "Open With", drag onto the Dock icon.
    void MacOpenFiles(const wxArrayString& files) override
    {
        for (const auto& file : files) m_frame->openFile(file);
    }
#endif

private:
    zen::MainFrame* m_frame = nullptr;
#ifdef __WXMSW__
    std::unique_ptr<zen::OpenServer> m_server;
#endif
    wxSingleInstanceChecker m_single;
};

wxIMPLEMENT_APP(ZenApp);
