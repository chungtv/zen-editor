// Looks for a newer release, asks, downloads it and has it installed on exit.
#pragma once

#include <wx/event.h>
#include <wx/timer.h>
#include <wx/webrequest.h>

#include "update/Release.h"

class wxWindow;

namespace zen {

class Updater : public wxEvtHandler {
public:
    explicit Updater(wxWindow* window);
    ~Updater() override;

    // Quietly, a few seconds from now, at most once a day and only if wanted.
    void checkAtStartup();
    // Asked for by the user: also says when there is nothing new or it failed.
    void checkNow();

    // To be called once the window is sure to close.
    void installPending();
    void cancelPending() { m_installer.clear(); }

private:
    void start(bool manual);
    void onState(wxWebRequestEvent& event);
    void offer(const Release& release);

    wxWindow* m_window;
    wxTimer m_delay{this};
    wxWebRequest m_request;
    bool m_manual = false;
    wxString m_installer; // downloaded and verified, waiting for the exit
};

} // namespace zen
