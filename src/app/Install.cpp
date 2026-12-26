#include "app/Install.h"

#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include "app/UiText.h"

namespace zen {

#if defined(__WXMSW__)

bool canSelfInstall()
{
    // Present only where the installer put the program.
    wxFileName uninstaller(wxStandardPaths::Get().GetExecutablePath());
    uninstaller.SetFullName("unins000.exe");
    return uninstaller.FileExists();
}

bool launchInstaller(const wxString& installer)
{
    return wxExecute("\"" + installer + "\" /SILENT /SUPPRESSMSGBOXES /NORESTART /RELAUNCH=1",
                     wxEXEC_ASYNC) != 0;
}

#elif defined(__WXOSX__)

namespace {

wxString bundlePath()
{
    // <bundle>/Contents/MacOS/ZenEditor
    wxFileName path(wxStandardPaths::Get().GetExecutablePath());
    wxString bundle = path.GetPath();
    for (int i = 0; i < 2; ++i) bundle = bundle.BeforeLast('/');
    return bundle;
}

// The new copy is put beside the old one first, so a failure leaves a working app.
const char* const kScript = R"(#!/bin/bash
pid=$1 dmg=$2 app=$3
for i in $(seq 150); do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
kill -0 "$pid" 2>/dev/null && exit 1
mount=$(mktemp -d) || exit 1
if ! hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mount" "$dmg"; then
    open "$dmg"
    exit 1
fi
new="$app.new" old="$app.old"
rm -rf "$new" "$old"
if ditto "$mount/ZenEditor.app" "$new" && codesign --verify --strict "$new"; then
    mv "$app" "$old" && { mv "$new" "$app" || mv "$old" "$app"; }
fi
rm -rf "$new" "$old"
hdiutil detach -quiet "$mount"
rmdir "$mount"
open "$app"
)";

} // namespace

bool canSelfInstall()
{
    const wxString bundle = bundlePath();
    // Not when run from the disk image or from Gatekeeper's read only copy.
    return bundle.EndsWith(".app") && !bundle.StartsWith("/Volumes/") &&
           !bundle.Contains("/AppTranslocation/") && wxFileName::IsDirWritable(bundle.BeforeLast('/'));
}

bool launchInstaller(const wxString& installer)
{
    const wxString script = installer + ".sh";
    if (wxFFile file(script, "w"); !file.IsOpened() || !file.Write(wxString(kScript), wxConvUTF8))
        return false;
    const wxString pid = wxString::Format("%lu", wxGetProcessId()), app = bundlePath();
    // Passed as arguments, so no path is ever read by the shell as code.
    const wxScopedCharBuffer s = script.utf8_str(), p = pid.utf8_str(), d = installer.utf8_str(),
                             a = app.utf8_str();
    const char* argv[] = {"/bin/bash", s.data(), p.data(), d.data(), a.data(), nullptr};
    return wxExecute(argv, wxEXEC_ASYNC | wxEXEC_MAKE_GROUP_LEADER) != 0;
}

#else

bool canSelfInstall() { return false; }
bool launchInstaller(const wxString&) { return false; }

#endif

} // namespace zen
