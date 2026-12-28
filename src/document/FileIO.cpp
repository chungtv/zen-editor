#include "document/FileIO.h"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace zen {
namespace {

std::FILE* openFile(const fs::path& path, const char* mode)
{
#ifdef _WIN32
    const std::wstring wmode(mode, mode + std::strlen(mode));
    return _wfopen(path.c_str(), wmode.c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

std::string lastError() { return std::strerror(errno); }

// Writes and flushes to disk; closes the file in every case.
bool writeAndClose(std::FILE* f, const std::string& bytes)
{
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = std::fflush(f) == 0 && ok;
#ifdef _WIN32
    ok = _commit(_fileno(f)) == 0 && ok;
#else
    ok = fsync(fileno(f)) == 0 && ok;
#endif
    return std::fclose(f) == 0 && ok;
}

} // namespace

FileStamp stampOf(const fs::path& path)
{
    std::error_code ec;
    FileStamp s;
    const auto time = fs::last_write_time(path, ec);
    if (ec) return s;
    s.size = fs::file_size(path, ec);
    if (ec) return {};
    s.mtime = time.time_since_epoch().count();
    s.exists = true;
    return s;
}

bool isPdfFile(const fs::path& path)
{
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return false;
    std::FILE* f = openFile(path, "rb");
    if (!f) return false;
    char head[5] = {};
    const bool pdf = std::fread(head, 1, sizeof head, f) == sizeof head && std::memcmp(head, "%PDF-", 5) == 0;
    std::fclose(f);
    return pdf;
}

std::string fileUrl(const std::string& path)
{
    std::string rest = path;
    // A drive or share path: only there is '\\' a separator rather than part of a name.
    if (rest.starts_with("\\\\") || (rest.size() > 1 && rest[1] == ':'))
        for (char& c : rest)
            if (c == '\\') c = '/';
    std::string url = "file://";
    if (rest.starts_with("//")) rest.erase(0, 2);       // \\server\share
    else if (!rest.starts_with("/")) url += '/';        // C:/...
    const char* const hex = "0123456789ABCDEF";
    for (unsigned char c : rest) {
        if ((c < 128 && std::isalnum(c)) || (c && std::strchr("/:-._~", c))) {
            url += static_cast<char>(c);
        } else {
            url += '%';
            url += hex[c >> 4];
            url += hex[c & 15];
        }
    }
    return url;
}

std::string readFile(const fs::path& path, std::string& bytes)
{
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return "Not a regular file.";
    const auto size = fs::file_size(path, ec);
    if (ec) return ec.message();
    // Scintilla positions are 32-bit in this build, and UTF-16 can grow by half.
    if (size > (std::uintmax_t{1} << 30)) return "The file is larger than 1 GB.";

    std::FILE* f = openFile(path, "rb");
    if (!f) return lastError();
    bytes.resize(static_cast<std::size_t>(size));
    const std::size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
    const bool failed = std::ferror(f) != 0;
    std::fclose(f);
    if (failed) return "Read error.";
    bytes.resize(got);
    return {};
}

std::string writeFile(const fs::path& path, const std::string& bytes)
{
    std::error_code ec;
    fs::path target = path;
    if (fs::is_symlink(target, ec)) {
        target = fs::weakly_canonical(target, ec);
        if (ec) return ec.message();
    }
    const bool exists = fs::exists(target, ec);

    if (exists) {
#ifdef _WIN32
        if (_waccess(target.c_str(), 2) != 0) return "The file is read-only.";
#else
        if (access(target.c_str(), W_OK) != 0) return "The file is read-only.";
#endif
        // Renaming over a hard link would detach it from its other names.
        if (fs::hard_link_count(target, ec) > 1 && !ec) {
            std::FILE* f = openFile(target, "wb");
            if (!f) return lastError();
            return writeAndClose(f, bytes) ? std::string() : "Write error.";
        }
    }

    fs::path temp;
    std::FILE* f = nullptr;
    for (int i = 0; i < 100 && !f; ++i) {
        temp = target;
        temp += ".zeneditor-tmp" + std::to_string(i);
        f = openFile(temp, "wbx"); // x: fail instead of overwriting
        if (!f && errno != EEXIST) break;
    }
    if (!f) return lastError();

    if (!writeAndClose(f, bytes)) {
        fs::remove(temp, ec);
        return "Write error (is the disk full?).";
    }

    if (exists) {
        copyMetadata(target, temp);
        const auto status = fs::status(target, ec);
        if (!ec) fs::permissions(temp, status.permissions(), ec);
    }

#ifdef _WIN32
    // ReplaceFileW keeps the attributes and ACL of the original file.
    const bool ok = exists
        ? ReplaceFileW(target.c_str(), temp.c_str(), nullptr, 0, nullptr, nullptr) != 0
        : MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) {
        const std::string message = std::system_category().message(static_cast<int>(GetLastError()));
        fs::remove(temp, ec);
        return message;
    }
#else
    fs::rename(temp, target, ec);
    if (ec) {
        const std::string message = ec.message();
        fs::remove(temp, ec);
        return message;
    }
#endif
    return {};
}

#ifndef __APPLE__
void copyMetadata(const fs::path&, const fs::path&) {}
#endif

} // namespace zen
