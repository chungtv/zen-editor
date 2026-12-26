// Searching the text files under a folder. UI independent.
#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace zen {

struct SearchOptions {
    std::string text; // UTF-8
    bool matchCase = false;
    bool wholeWord = false;
    bool regex = false;
};

struct Match {
    std::filesystem::path path;
    int line = 0;         // 1-based
    std::string preview;  // UTF-8, trimmed
};

class Matcher {
public:
    explicit Matcher(const SearchOptions& options);
    ~Matcher();
    bool valid() const { return m_valid; } // false for a broken expression
    bool matches(std::string_view line) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    bool m_valid = false;
};

struct SearchResult {
    std::vector<Match> matches;
    int filesSearched = 0;
    bool truncated = false; // stopped at `limit`
};

// Skips hidden entries, build output folders, binary and very large files.
SearchResult searchFolder(const std::filesystem::path& root, const SearchOptions& options,
                          const std::atomic<bool>& cancel, std::size_t limit = 5000);

bool isSkippedFolder(std::string_view name);

} // namespace zen
