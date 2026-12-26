#include "ImageTool/FileExtractor.h"

#include <chrono>
#include <format>
#include <random>
#include <system_error>

#include "Browser/ExportFileSink.h"
#include "ImageTool/ExtractDestination.h"
#include "ImageTool/ExtractSink.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::HashResult;

namespace
{

namespace fs = std::filesystem;

bool SameHashes(const HashResult& a, const HashResult& b)
{
    return a.size == b.size && a.crc32 == b.crc32 && a.md5 == b.md5 && a.sha1 == b.sha1;
}

bool IsCancelled(const std::atomic<bool>* cancel)
{
    return cancel != nullptr && cancel->load();
}

ExtractOutcome Failed(std::string message)
{
    ExtractOutcome outcome;
    outcome.status = ExtractStatus::Error;
    outcome.error = std::move(message);
    return outcome;
}

std::string RandomSuffix()
{
    static std::mt19937_64 generator{std::random_device{}()};
    return std::format("{:08x}", static_cast<std::uint32_t>(generator()));
}

// Reads the whole file from the image into the sink; the Error is turned into text.
std::expected<void, std::string> Stream(const FileSource& source, std::string_view sharePath, ExtractSink& sink, const std::atomic<bool>* cancel)
{
    const std::expected<std::uint64_t, Error> copied = source.CopyFileTo(sharePath, sink, FileExtractor::BlockSize, cancel);
    if (!copied)
        return std::unexpected(copied.error().ToString());
    return {};
}

ExtractOutcome ExtractCore(const FileSource& source, std::string_view sharePath, const fs::path& destination, const fs::path& imagePath,
                           const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone)
{
    const std::expected<FileEntry, Error> entry = source.Stat(sharePath);
    if (!entry)
        return Failed(entry.error().ToString());
    if (entry->kind == FileKind::Missing)
        return Failed(std::format("'{}' does not exist in the image{}", sharePath, entry->isSymlink ? " (a symbolic link that leads nowhere)" : ""));
    if (entry->kind == FileKind::Directory)
        return Failed(std::format("'{}' is a folder (use extract-tree)", sharePath));
    if (entry->kind != FileKind::File)
        return Failed(std::format("'{}' is not a regular file", sharePath));

    const fs::path target = ExtractDestination::ForFileFunctions(destination);
    std::error_code ec;
    if (fs::exists(imagePath, ec) && fs::exists(target, ec) && fs::equivalent(imagePath, target, ec))
        return Failed("the destination is the image file itself; nothing was written");

    // A target that is there already.
    const fs::file_status existing = fs::symlink_status(target, ec);
    if (!ec && fs::exists(existing))
    {
        ExtractOutcome outcome;
        outcome.status = ExtractStatus::Conflict;
        if (!fs::is_regular_file(existing))
        {
            outcome.error = "the destination exists and is not a file; not touched";
            return outcome;
        }
        const std::uintmax_t existingSize = fs::file_size(target, ec);
        if (ec || existingSize != entry->size)
        {
            outcome.error = std::format("the destination exists with another size ({} bytes, the image has {}); not overwritten", ec ? 0 : existingSize, entry->size);
            outcome.hashes.size = entry->size;
            return outcome;
        }
        // Same size: the hashes decide. The image's side is read once, the file's side too.
        ExtractSink hashOnly(nullptr, cancel, bytesDone, entry->size);
        if (const std::expected<void, std::string> streamed = Stream(source, sharePath, hashOnly, cancel); !streamed)
            return IsCancelled(cancel) ? ExtractOutcome{ExtractStatus::Cancelled, {}, {}, 0.0} : Failed(streamed.error());
        outcome.hashes = hashOnly.Result();
        const std::expected<HashResult, Error> onDisk = GenericData::BlockHasher::ComputeFile(target, cancel);
        if (!onDisk)
            return IsCancelled(cancel) ? ExtractOutcome{ExtractStatus::Cancelled, {}, {}, 0.0} : Failed(std::format("cannot read the existing destination: {}", onDisk.error().ToString()));
        if (SameHashes(*onDisk, outcome.hashes))
            outcome.status = ExtractStatus::Present;
        else
            outcome.error = "the destination exists with the same size and other content; not overwritten";
        return outcome;
    }

    fs::create_directories(target.parent_path(), ec);
    if (ec)
        return Failed(std::format("cannot create the folder '{}': {}", GenericData::Path::ToNativeUtf8(destination.parent_path()), ec.message()));

    fs::path temporary = target;
    temporary += ".part-" + RandomSuffix();
    std::expected<std::unique_ptr<ExportFileSink>, Error> file = ExportFileSink::Create(temporary, nullptr);
    if (!file)
        return Failed(file.error().ToString());

    ExtractSink sink(file->get(), cancel, bytesDone, entry->size);
    const std::expected<void, std::string> streamed = Stream(source, sharePath, sink, cancel);
    const std::expected<void, Error> closed = (*file)->Close();
    file->reset();
    if (!streamed || !closed)
    {
        fs::remove(temporary, ec);
        if (IsCancelled(cancel))
            return ExtractOutcome{ExtractStatus::Cancelled, {}, {}, 0.0};
        return Failed(!streamed ? streamed.error() : closed.error().ToString());
    }

    const HashResult hashes = sink.Result();
    // Read the file back from the disk: what is renamed into place is what was verified.
    const std::expected<HashResult, Error> written = GenericData::BlockHasher::ComputeFile(temporary, cancel);
    if (!written || !SameHashes(*written, hashes))
    {
        fs::remove(temporary, ec);
        if (IsCancelled(cancel))
            return ExtractOutcome{ExtractStatus::Cancelled, {}, {}, 0.0};
        return Failed(written ? "the written file differs from what was read from the image (disk problem?); removed" : std::format("cannot verify the written file: {}", written.error().ToString()));
    }
    // Another program may have created the name in the meantime: never replace it.
    if (fs::exists(fs::symlink_status(target, ec)))
    {
        fs::remove(temporary, ec);
        ExtractOutcome outcome;
        outcome.status = ExtractStatus::Conflict;
        outcome.hashes = hashes;
        outcome.error = "the destination appeared while copying; not overwritten";
        return outcome;
    }
    fs::rename(temporary, target, ec);
    if (ec)
    {
        std::error_code removeError;
        fs::remove(temporary, removeError);
        return Failed(std::format("cannot rename the finished file to '{}': {}", GenericData::Path::ToNativeUtf8(destination), ec.message()));
    }
    ExtractOutcome outcome;
    outcome.status = ExtractStatus::Copied;
    outcome.hashes = hashes;
    return outcome;
}

} // namespace

ExtractOutcome FileExtractor::Extract(const FileSource& source, std::string_view sharePath, const fs::path& destination, const fs::path& imagePath,
                                      const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone)
{
    const auto start = std::chrono::steady_clock::now();
    ExtractOutcome outcome = ExtractCore(source, sharePath, destination, imagePath, cancel, bytesDone);
    outcome.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return outcome;
}

} // namespace RetroManager
