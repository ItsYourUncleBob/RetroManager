#include "ImageTool/PathListReader.h"

#include <fstream>
#include <istream>

#include "Path.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;

std::vector<std::string> PathListReader::ReadStream(std::istream& stream)
{
    std::vector<std::string> paths;
    std::string line;
    bool first = true;
    while (std::getline(stream, line))
    {
        if (first && line.starts_with("\xEF\xBB\xBF"))
            line.erase(0, 3);
        first = false;
        const std::string_view trimmed = GenericData::StringUtil::Trim(line);
        if (trimmed.empty() || trimmed.front() == '#')
            continue;
        paths.emplace_back(trimmed);
    }
    return paths;
}

std::expected<std::vector<std::string>, Error> PathListReader::ReadFile(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
        return std::unexpected(Error("cannot read the list file '" + GenericData::Path::ToNativeUtf8(file) + "'"));
    return ReadStream(stream);
}

} // namespace RetroManager
