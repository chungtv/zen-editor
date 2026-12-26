#include "app/Forward_win.h"

#include <windows.h>

#include <wx/ipc.h>
#include <wx/log.h>
#include <wx/utils.h>

namespace zen {
namespace {

wxString serviceName() { return "ZenEditor-" + wxGetUserId(); }
const wxString kTopic = "open";

class Connection : public wxConnection {
public:
    explicit Connection(std::function<void(const wxArrayString&)> open = {}) : m_open(std::move(open)) {}

    // One path per message; an empty one only raises the window.
    bool OnExecute(const wxString&, const void* data, std::size_t size, wxIPCFormat format) override
    {
        wxArrayString paths;
        const wxString path = GetTextFromData(data, size, format);
        if (!path.empty()) paths.push_back(path);
        if (m_open) m_open(paths);
        return true;
    }

private:
    std::function<void(const wxArrayString&)> m_open;
};

class Server : public wxServer {
public:
    std::function<void(const wxArrayString&)> open;
    wxConnectionBase* OnAcceptConnection(const wxString& topic) override
    {
        return topic == kTopic ? new Connection(open) : nullptr;
    }
};

class Client : public wxClient {
public:
    wxConnectionBase* OnMakeConnection() override { return new Connection; }
};

} // namespace

struct OpenServer::Impl {
    Server server;
};

OpenServer::OpenServer(std::function<void(const wxArrayString&)> open) : m_impl(std::make_unique<Impl>())
{
    m_impl->server.open = std::move(open);
    m_impl->server.Create(serviceName());
}

OpenServer::~OpenServer() = default;

bool forwardToRunning(const wxArrayString& paths)
{
    const wxLogNull quiet;
    Client client;
    std::unique_ptr<wxConnectionBase> connection;
    // Several files selected in Explorer start together: the first copy may
    // still be creating its window.
    for (int attempt = 0; attempt < 30 && !connection; ++attempt) {
        connection.reset(client.MakeConnection("localhost", serviceName(), kTopic));
        if (!connection) wxMilliSleep(100);
    }
    if (!connection) return false;
    AllowSetForegroundWindow(ASFW_ANY);
    if (paths.empty()) connection->Execute(wxString());
    for (const auto& path : paths) connection->Execute(path);
    connection->Disconnect();
    return true;
}

} // namespace zen
