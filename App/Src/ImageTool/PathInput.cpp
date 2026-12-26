#include "ImageTool/PathInput.h"

#include <unordered_set>

#include "ImageTool/PathListReader.h"
#include "ImageTool/ShareArgument.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<std::vector<std::string>, Error> PathInput::Collect(const ImageToolOptions& options, ImageToolContext& context)
{
    std::vector<std::string> raw = options.paths;
    if (!options.fromListFile.empty())
    {
        std::expected<std::vector<std::string>, Error> fromFile = PathListReader::ReadFile(GenericData::Path::FromUtf8(options.fromListFile));
        if (!fromFile)
            return std::unexpected(fromFile.error());
        raw.insert(raw.end(), fromFile->begin(), fromFile->end());
    }
    if (options.fromStdin)
    {
        const std::vector<std::string> fromInput = PathListReader::ReadStream(context.in);
        raw.insert(raw.end(), fromInput.begin(), fromInput.end());
    }
    std::vector<std::string> paths;
    std::unordered_set<std::string> seen;
    for (const std::string& item : raw)
    {
        std::string path = ShareArgument::Normalize(item);
        if (seen.insert(path).second)
            paths.push_back(std::move(path));
    }
    return paths;
}

} // namespace RetroManager
