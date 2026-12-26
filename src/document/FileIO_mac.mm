#include "document/FileIO.h"

#include <copyfile.h>

namespace zen {

void copyMetadata(const std::filesystem::path& from, const std::filesystem::path& to)
{
    copyfile(from.c_str(), to.c_str(), nullptr, COPYFILE_ACL | COPYFILE_XATTR);
}

} // namespace zen
