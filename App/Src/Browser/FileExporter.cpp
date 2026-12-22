#include "Browser/FileExporter.h"

#include <format>
#include <system_error>

#include "Browser/ExportFileSink.h"
#include "Path.h"

namespace RetroManager
{

ExportResult FileExporter::ExportFile(const FileSource& source, std::string_view sharePath, const std::filesystem::path& destination, BrowserTaskState* state,
                                    bool setTotals)
{
    ExportResult result;
    const auto entry = source.Stat(sharePath);
    if (!entry)
    {
        result.failed = true;
        result.error = entry.error().ToString();
        return result;
    }
    if (entry->kind != FileKind::File)
    {
        result.failed = true;
        result.error = std::format("{} is not a file", sharePath);
        return result;
    }
    if (state != nullptr && setTotals)
    {
        state->bytesTotal = entry->size;
        state->filesTotal = 1;
    }

    std::filesystem::path temporary = destination;
    temporary += TemporarySuffix;
    auto sink = ExportFileSink::Create(temporary, state != nullptr ? &state->bytesDone : nullptr);
    if (!sink)
    {
        result.failed = true;
        result.error = sink.error().ToString();
        return result;
    }
    const std::expected<std::uint64_t, GenericData::Error> copied =
        source.CopyFileTo(sharePath, **sink, FileSource::DefaultBlockSize, state != nullptr ? &state->cancel : nullptr);
    std::expected<void, GenericData::Error> closed = (*sink)->Close();
    sink->reset();
    std::error_code ec;
    if (!copied || !closed)
    {
        std::filesystem::remove(temporary, ec);
        if (state != nullptr && state->cancel.load())
            result.cancelled = true;
        else
        {
            result.failed = true;
            result.error = !copied ? copied.error().ToString() : closed.error().ToString();
        }
        return result;
    }
    std::filesystem::rename(temporary, destination, ec);
    if (ec)
    {
        std::error_code removeError;
        std::filesystem::remove(temporary, removeError);
        result.failed = true;
        result.error = std::format("cannot rename the finished file to '{}': {}", GenericData::Path::ToUtf8(destination), ec.message());
        return result;
    }
    result.filesWritten = 1;
    result.bytesWritten = *copied;
    if (state != nullptr && setTotals)
        state->filesDone = 1;
    return result;
}

} // namespace RetroManager
