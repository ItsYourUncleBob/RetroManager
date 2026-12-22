#include "Hashing/RomHasher.h"

#include <format>
#include <vector>

#include "Hashing/HashingSink.h"
#include "StringUtil.h"
#include "ZipReader.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::ZipReader;

namespace
{

bool IsCancelled(const RomHashOptions& options)
{
    return options.cancel != nullptr && options.cancel->load();
}

bool EndsWithZip(std::string_view fileName)
{
    return fileName.size() > 4 && GenericData::StringUtil::EqualsIgnoreCase(fileName.substr(fileName.size() - 4), ".zip");
}

// Hashes the whole source in blocks.
std::expected<RomHashResult, Error> HashFile(GenericData::IReadSource& source, const RomHashOptions& options, std::string problem, std::uint64_t alreadyReported = 0)
{
    RomHashResult result;
    result.fileSize = source.Size();
    result.problem = std::move(problem);
    HashingSink sink(options.cancel, options.bytesDone, result.fileSize, alreadyReported);
    std::vector<std::byte> block(GenericData::BlockHasher::BlockSize);
    std::uint64_t offset = 0;
    while (offset < result.fileSize)
    {
        const std::expected<std::size_t, Error> read = source.Read(offset, block);
        if (!read)
            return std::unexpected(read.error());
        if (*read == 0)
            return std::unexpected(Error(std::format("the file ended at {} of {} bytes", offset, result.fileSize)));
        if (const std::expected<void, Error> written = sink.Write(std::span<const std::byte>(block.data(), *read)); !written)
            return std::unexpected(written.error());
        offset += *read;
    }
    result.hashes = sink.Result();
    return result;
}

} // namespace

std::expected<RomHashResult, Error> RomHasher::Hash(GenericData::IReadSource& source, std::string_view fileName, const RomHashOptions& options)
{
    if (IsCancelled(options))
        return std::unexpected(Error("Cancelled"));
    if (!EndsWithZip(fileName))
        return HashFile(source, options, {});

    std::expected<ZipReader, Error> zip = ZipReader::Open(source);
    if (!zip)
        return HashFile(source, options, std::format("not a readable zip: {}", zip.error().Message()));

    int entryIndex = -1;
    int fileEntries = 0;
    const std::vector<GenericData::ZipEntry>& entries = zip->Entries();
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (entries[i].isDirectory)
            continue;
        ++fileEntries;
        entryIndex = static_cast<int>(i);
    }
    if (fileEntries != 1)
        return HashFile(source, options, {});
    const GenericData::ZipEntry& entry = entries[static_cast<std::size_t>(entryIndex)];
    if (!entry.isReadable)
        return HashFile(source, options, std::format("the zip entry '{}' cannot be read (encrypted or an unsupported method)", entry.name));

    HashingSink sink(options.cancel, options.bytesDone, source.Size());
    if (const std::expected<void, Error> streamed = zip->ReadEntryTo(static_cast<std::size_t>(entryIndex), sink); !streamed)
    {
        if (IsCancelled(options))
            return std::unexpected(Error("Cancelled"));
        // A damaged entry: what the sink received is discarded and the file is hashed as it is.
        return HashFile(source, options, std::format("the zip entry '{}' is damaged: {}", entry.name, streamed.error().Message()),
                        sink.Reported());
    }
    // The entry's bytes are not the file's bytes: make the progress add up to the file's size.
    if (options.bytesDone != nullptr && sink.Reported() < source.Size())
        options.bytesDone->fetch_add(source.Size() - sink.Reported());
    RomHashResult result;
    result.fileSize = source.Size();
    result.hashes = sink.Result();
    result.hashed = RomHashedPart::ZipEntry;
    result.entryName = entry.name;
    return result;
}

} // namespace RetroManager
