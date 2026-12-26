// What a published release says about itself, and checking a download against it.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace zen {

struct Release {
    std::string version;
    std::string url;    // the installer for one platform
    std::string sha256; // of that installer, lower case hex
    std::string notes;
};

// The manifest is `key=value` lines (version, <platform>_url, <platform>_sha256),
// an empty line, then the release notes. Nothing if a needed key is missing.
std::optional<Release> parseRelease(std::string_view manifest, std::string_view platform);

// Compares dotted numbers: "0.10.0" is newer than "0.9.1".
bool isNewerVersion(std::string_view candidate, std::string_view current);

// Empty if the file cannot be read.
std::string sha256OfFile(const std::filesystem::path& file);

} // namespace zen
