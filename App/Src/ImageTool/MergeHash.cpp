#include "ImageTool/MergeHash.h"

#include "Hashing/RomHasher.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

bool MergeHash::IdentifiesGame(std::string_view path, std::uint64_t size)
{
    const std::string lower = GenericData::StringUtil::ToLowerAscii(path);
    for (const std::string_view type : {".m3u", ".cue", ".gdi", ".scummvm", ".svm", ".daphne"})
    {
        if (lower.ends_with(type))
            return false;
    }
    return size > 0;
}

std::expected<RomHashResult, GenericData::Error> MergeHash::Of(const FileSource& source, std::string_view path, bool raw,
                                                               const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone)
{
    std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> file = source.OpenFile(path);
    if (!file)
        return std::unexpected(file.error());
    RomHashOptions options;
    options.cancel = cancel;
    options.bytesDone = bytesDone;
    // The name only decides the zip rule: an empty one hashes the file itself.
    return RomHasher::Hash(**file, raw ? std::string() : SharePath::FileName(path), options);
}

} // namespace RetroManager
