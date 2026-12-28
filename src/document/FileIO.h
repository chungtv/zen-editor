// Reading and safe writing of files. UI independent.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace zen {

// Identifies the on-disk version of a file, to notice outside changes.
struct FileStamp {
    std::int64_t mtime = 0;
    std::uintmax_t size = 0;
    bool exists = false;
    bool operator==(const FileStamp&) const = default;
};

FileStamp stampOf(const std::filesystem::path& path);

// Returns an empty string on success, otherwise a message for the user.
std::string readFile(const std::filesystem::path& path, std::string& bytes);

// True when the file starts like a PDF.
bool isPdfFile(const std::filesystem::path& path);

// A file:// address for an absolute UTF-8 path, Windows drive and share paths included.
std::string fileUrl(const std::string& path);

// Writes through a temporary file and renames it over the target, so a crash
// never leaves a half written file. Keeps permissions and follows symlinks.
std::string writeFile(const std::filesystem::path& path, const std::string& bytes);

// Platform hook: copy extended attributes and ACLs to the replacement file.
void copyMetadata(const std::filesystem::path& from, const std::filesystem::path& to);

} // namespace zen
