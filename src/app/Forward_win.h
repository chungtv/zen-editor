// Explorer starts a new process for every file opened. These hand the paths to
// the window that is already running.
#pragma once

#include <functional>
#include <memory>

#include <wx/arrstr.h>

namespace zen {

class OpenServer {
public:
    explicit OpenServer(std::function<void(const wxArrayString&)> open);
    ~OpenServer();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

// False when no running copy answered.
bool forwardToRunning(const wxArrayString& paths);

} // namespace zen
