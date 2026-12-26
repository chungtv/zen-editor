// What is restored on the next start. UI independent.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "document/Encoding.h"
#include "document/FileIO.h"

namespace zen {

struct SessionTab {
    std::string path;   // UTF-8, empty for a never saved tab
    std::string backup; // file holding unsaved text, empty when there is none
    int untitled = 0;
    TextFormat format;
    Eol eol = Eol::Lf;
    std::string language;
    int caret = 0;
    int firstLine = 0;
    FileStamp stamp; // the on-disk version the text was based on
    bool formatChanged = false;
};

// One split area, mirroring wxAuiTabLayoutInfo.
struct SessionPane {
    int direction = 0, layer = 0, row = 0, position = 0, proportion = 0, size = 0;
    int active = 0;
    std::vector<int> pages;  // tab indices; empty means all, in order
    std::vector<int> pinned; // tab indices
};

struct Session {
    std::vector<SessionTab> tabs;
    std::vector<SessionPane> panes;
    int selected = 0;
    std::string folder; // shown in the tree, UTF-8
    bool preview = false;
};

std::string serialize(const Session& session);
std::optional<Session> parseSession(const std::string& text);

// Renumbers the panes after some tabs could not be restored.
// newIndex[old] is the new tab index, or -1 for a dropped tab.
void remapPanes(std::vector<SessionPane>& panes, const std::vector<int>& newIndex);

} // namespace zen
