#include "workspace/Session.h"

#include <sstream>

namespace zen {
namespace {

constexpr const char* kHeader = "zeneditor-session 1";

std::string escape(const std::string& s)
{
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

std::string unescape(const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) { out += s[i]; continue; }
        const char next = s[++i];
        out += next == 'n' ? '\n' : next == 'r' ? '\r' : next;
    }
    return out;
}

void writeList(std::ostream& out, const char* key, const std::vector<int>& values)
{
    out << key;
    for (int v : values) out << ' ' << v;
    out << '\n';
}

std::vector<int> readList(std::istream& in)
{
    std::vector<int> values;
    for (int v; in >> v;) values.push_back(v);
    return values;
}

} // namespace

std::string serialize(const Session& session)
{
    std::ostringstream out;
    out << kHeader << '\n' << "selected " << session.selected << '\n';
    out << "folder " << escape(session.folder) << '\n' << "preview " << session.preview << '\n';
    for (const auto& t : session.tabs) {
        out << "tab\n"
            << "path " << escape(t.path) << '\n'
            << "backup " << escape(t.backup) << '\n'
            << "untitled " << t.untitled << '\n'
            << "format " << static_cast<int>(t.format.encoding) << ' ' << t.format.bom << '\n'
            << "eol " << static_cast<int>(t.eol) << '\n'
            << "language " << t.language << '\n'
            << "view " << t.caret << ' ' << t.firstLine << '\n'
            << "stamp " << t.stamp.mtime << ' ' << t.stamp.size << ' ' << t.stamp.exists << '\n'
            << "formatChanged " << t.formatChanged << '\n';
    }
    for (const auto& p : session.panes) {
        out << "pane " << p.direction << ' ' << p.layer << ' ' << p.row << ' ' << p.position << ' '
            << p.proportion << ' ' << p.size << ' ' << p.active << '\n';
        writeList(out, "pages", p.pages);
        writeList(out, "pinned", p.pinned);
    }
    return out.str();
}

std::optional<Session> parseSession(const std::string& text)
{
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != kHeader) return std::nullopt;

    Session s;
    while (std::getline(in, line)) {
        const auto space = line.find(' ');
        const std::string key = line.substr(0, space);
        const std::string value = space == std::string::npos ? std::string() : line.substr(space + 1);
        std::istringstream v(value);
        SessionTab* t = s.tabs.empty() ? nullptr : &s.tabs.back();
        SessionPane* p = s.panes.empty() ? nullptr : &s.panes.back();

        if (key == "selected") v >> s.selected;
        else if (key == "folder") s.folder = unescape(value);
        else if (key == "preview") v >> s.preview;
        else if (key == "tab") s.tabs.emplace_back();
        else if (key == "pane") {
            SessionPane pane;
            v >> pane.direction >> pane.layer >> pane.row >> pane.position >> pane.proportion
                >> pane.size >> pane.active;
            s.panes.push_back(pane);
        } else if (key == "pages" && p) p->pages = readList(v);
        else if (key == "pinned" && p) p->pinned = readList(v);
        else if (!t) continue;
        else if (key == "path") t->path = unescape(value);
        else if (key == "backup") t->backup = unescape(value);
        else if (key == "untitled") v >> t->untitled;
        else if (key == "format") {
            int encoding = 0;
            v >> encoding >> t->format.bom;
            if (encoding >= 0 && encoding <= static_cast<int>(Encoding::Cp1258))
                t->format.encoding = static_cast<Encoding>(encoding);
        } else if (key == "eol") {
            int eol = 0;
            v >> eol;
            if (eol >= 0 && eol <= static_cast<int>(Eol::Lf)) t->eol = static_cast<Eol>(eol);
        } else if (key == "language") t->language = value;
        else if (key == "view") v >> t->caret >> t->firstLine;
        else if (key == "stamp") v >> t->stamp.mtime >> t->stamp.size >> t->stamp.exists;
        else if (key == "formatChanged") v >> t->formatChanged;
    }
    return s;
}

void remapPanes(std::vector<SessionPane>& panes, const std::vector<int>& newIndex)
{
    const int count = static_cast<int>(newIndex.size());
    auto convert = [&](std::vector<int>& list) {
        std::vector<int> out;
        for (int i : list)
            if (i >= 0 && i < count && newIndex[i] >= 0) out.push_back(newIndex[i]);
        list = std::move(out);
    };
    for (auto& p : panes) {
        convert(p.pages);
        convert(p.pinned);
        p.active = p.active >= 0 && p.active < count && newIndex[p.active] >= 0 ? newIndex[p.active] : 0;
    }
}

} // namespace zen
