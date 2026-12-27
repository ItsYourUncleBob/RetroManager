#include "Export/ExportFileCopier.h"

#include <format>
#include <system_error>

#include "BlockHasher.h"
#include "Browser/ExportFileSink.h"
#include "Export/ExportFileTimes.h"
#include "Export/StagedFile.h"
#include "ImageTool/ExtractSink.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Error;

namespace fs = std::filesystem;

namespace
{

ExportCopyOutcome Failed(std::string message)
{
    ExportCopyOutcome outcome;
    outcome.status = ExportCopyStatus::Failed;
    outcome.error = std::move(message);
    return outcome;
}

ExportCopyOutcome Stopped()
{
    ExportCopyOutcome outcome;
    outcome.status = ExportCopyStatus::Cancelled;
    return outcome;
}

bool IsCancelled(const std::atomic<bool>* cancel)
{
    return cancel != nullptr && cancel->load();
}

bool SameHashes(const GenericData::HashResult& a, const GenericData::HashResult& b)
{
    return a.size == b.size && a.crc32 == b.crc32 && a.md5 == b.md5 && a.sha1 == b.sha1;
}

} // namespace

ExportCopyOutcome ExportFileCopier::Copy(const ExportCopyRequest& request, const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone)
{
    if (IsCancelled(cancel))
        return Stopped();
    std::error_code ec;
    fs::create_directories(request.target.parent_path(), ec);
    if (ec)
        return Failed(std::format("cannot create the folder '{}': {}", GenericData::Path::ToNativeUtf8(request.target.parent_path()), ec.message()));
    if (fs::is_directory(request.target, ec))
        return Failed("a folder is at the target's place");

    const fs::path temporary = StagedFile::TemporaryPathFor(request.target);
    std::expected<std::unique_ptr<ExportFileSink>, Error> file = ExportFileSink::Create(temporary, bytesDone);
    if (!file)
        return Failed(file.error().ToString());

    ExtractSink verifying(file->get(), cancel, nullptr, request.expectedSize);
    GenericData::IByteSink& sink = request.verify ? static_cast<GenericData::IByteSink&>(verifying) : static_cast<GenericData::IByteSink&>(**file);
    const std::expected<std::uint64_t, Error> copied = request.source->CopyFileTo(request.sharePath, sink, BlockSize, cancel);
    const std::expected<void, Error> closed = (*file)->Close();
    file->reset();
    if (!copied || !closed)
    {
        fs::remove(temporary, ec);
        if (IsCancelled(cancel))
            return Stopped();
        return Failed(!copied ? copied.error().ToString() : closed.error().ToString());
    }
    if (*copied != request.expectedSize)
    {
        fs::remove(temporary, ec);
        return Failed(std::format("the source file has {} bytes now, the plan expected {} (it changed while exporting)", *copied, request.expectedSize));
    }
    if (request.verify)
    {
        const std::expected<GenericData::HashResult, Error> written = GenericData::BlockHasher::ComputeFile(temporary, cancel);
        if (!written || !SameHashes(*written, verifying.Result()))
        {
            fs::remove(temporary, ec);
            if (IsCancelled(cancel))
                return Stopped();
            return Failed(written ? "the written file differs from what was read from the source (disk problem?); removed"
                                  : std::format("cannot verify the written file: {}", written.error().ToString()));
        }
    }
    if (request.time != 0)
        ExportFileTimes::Set(temporary, request.time);
    if (!request.replace && fs::exists(fs::symlink_status(request.target, ec)))
    {
        fs::remove(temporary, ec);
        ExportCopyOutcome outcome;
        outcome.status = ExportCopyStatus::Conflict;
        outcome.error = "a file appeared at the target while copying; it was not replaced";
        return outcome;
    }
    fs::rename(temporary, request.target, ec);
    if (ec)
    {
        std::error_code removeError;
        fs::remove(temporary, removeError);
        return Failed(std::format("cannot move the finished file to '{}': {}", GenericData::Path::ToNativeUtf8(request.target), ec.message()));
    }
    ExportCopyOutcome outcome;
    outcome.status = ExportCopyStatus::Copied;
    outcome.size = request.expectedSize;
    outcome.time = ExportFileTimes::Of(request.target).value_or(request.time);
    return outcome;
}

} // namespace RetroManager
