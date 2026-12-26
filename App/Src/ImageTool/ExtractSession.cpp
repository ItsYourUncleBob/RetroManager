#include "ImageTool/ExtractSession.h"

#include <ostream>
#include <system_error>

#include "ImageTool/ExtractDestination.h"
#include "ImageTool/FileExtractor.h"
#include "ImageTool/ImageToolLines.h"
#include "ImageTool/JsonLine.h"
#include "Path.h"

namespace RetroManager
{

ExtractSession::ExtractSession(ImageToolContext& context, const FileSource& source, std::filesystem::path imagePath, std::filesystem::path target,
                               ImageToolProgress& progress, std::string_view command)
    : m_context(context), m_source(source), m_imagePath(std::move(imagePath)), m_target(std::move(target)), m_progress(progress),
      m_command(command), m_start(std::chrono::steady_clock::now())
{
    std::error_code ec;
    const std::filesystem::path absolute = std::filesystem::absolute(m_target, ec);
    if (!ec)
        m_target = absolute;
}

bool ExtractSession::ExtractFile(std::string_view sharePath, const std::vector<std::string>& parts)
{
    if (m_context.Cancelled())
    {
        m_cancelled = true;
        return false;
    }
    bool renamed = false;
    const std::filesystem::path destination = ExtractDestination::Join(m_target, parts, renamed);
    const std::string destinationText = GenericData::Path::ToNativeUtf8(destination);
    const std::expected<FileEntry, GenericData::Error> entry = m_source.Stat(sharePath);

    const ExtractOutcome outcome = FileExtractor::Extract(m_source, sharePath, destination, m_imagePath, m_context.cancel, m_progress.BytesCounter());
    if (outcome.status == ExtractStatus::Cancelled)
    {
        JsonLine line;
        line.Add("path", sharePath).Add("destination", destinationText).Add("status", "cancelled").AddSeconds("seconds", outcome.seconds);
        line.Write(m_context.out);
        m_cancelled = true;
        return false;
    }

    JsonLine line;
    line.Add("path", sharePath);
    line.Add("destination", destinationText);
    if (entry && entry->kind == FileKind::File)
        line.Add("size", entry->size);
    if (outcome.status == ExtractStatus::Copied || outcome.status == ExtractStatus::Present || (outcome.status == ExtractStatus::Conflict && !outcome.hashes.crc32.empty()))
    {
        line.Add("crc32", outcome.hashes.crc32).Add("md5", outcome.hashes.md5).Add("sha1", outcome.hashes.sha1);
    }
    if (entry && entry->isSymlink && !entry->linkTarget.empty())
        line.Add("link", entry->linkTarget);
    if (renamed)
        line.AddBool("renamed", true);
    switch (outcome.status)
    {
    case ExtractStatus::Copied:
        line.Add("status", "copied");
        ++m_copied;
        m_bytes += outcome.hashes.size;
        break;
    case ExtractStatus::Present:
        line.Add("status", "present");
        ++m_present;
        break;
    case ExtractStatus::Conflict:
        line.Add("status", "conflict").Add("error", outcome.error);
        ++m_conflicts;
        break;
    default:
        line.Add("status", "error").Add("error", outcome.error);
        ++m_failures;
        break;
    }
    line.AddSeconds("seconds", outcome.seconds);
    line.Write(m_context.out);
    m_progress.FileDone();
    return true;
}

void ExtractSession::Fail(std::string_view sharePath, std::string_view message)
{
    ++m_failures;
    JsonLine line;
    line.Add("path", sharePath).Add("status", "error").Add("error", message);
    line.Write(m_context.out);
    m_progress.FileDone();
}

void ExtractSession::Skip(std::string_view sharePath, std::string_view reason)
{
    ++m_skipped;
    JsonLine line;
    line.Add("path", sharePath).Add("status", "skipped").Add("reason", reason);
    line.Write(m_context.out);
}

int ExtractSession::Finish()
{
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
    JsonLine counts;
    counts.Add("command", m_command)
        .Add("copied", m_copied)
        .Add("present", m_present)
        .Add("conflicts", m_conflicts)
        .Add("skipped", m_skipped)
        .Add("failures", m_failures + m_conflicts)
        .Add("bytes", m_bytes)
        .AddBool("cancelled", m_cancelled)
        .AddSeconds("elapsedSeconds", seconds);
    ImageToolLines::WriteSummary(m_context.out, counts);
    return (m_failures + m_conflicts) != 0 || m_cancelled ? 1 : 0;
}

} // namespace RetroManager
