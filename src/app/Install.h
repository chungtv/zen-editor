// Replacing the running program with a downloaded installer.
#pragma once

#include <wx/string.h>

namespace zen {

// False for a portable or unpacked copy, which must be updated by hand.
bool canSelfInstall();

// Starts the installer, which waits for this process to end and then restarts
// ZenEditor. The caller exits right after.
bool launchInstaller(const wxString& installer);

} // namespace zen
