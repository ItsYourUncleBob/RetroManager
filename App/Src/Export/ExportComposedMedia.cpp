#include "Export/ExportComposedMedia.h"

#include <format>
#include <span>
#include <system_error>

#include "Browser/ExportFileSink.h"
#include "Export/ExportFileTimes.h"
#include "Export/StagedFile.h"
#include "GDPngEncoder.h"
#include "Imaging/MixCompositor.h"
#include "Path.h"

namespace RetroManager
{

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

bool IsCancelled(const std::atomic<bool>* cancel)
{
    return cancel != nullptr && cancel->load();
}

} // namespace

std::uint64_t ExportComposedMedia::EstimateBytes(const MixPlan& plan)
{
    const MixLevelPlan* level = plan.Active();
    if (level == nullptr || level->canvasWidth <= 0 || level->canvasHeight <= 0)
        return 0;
    return static_cast<std::uint64_t>(level->canvasWidth) * static_cast<std::uint64_t>(level->canvasHeight) * BytesPerPixel;
}

ExportCopyOutcome ExportComposedMedia::Write(const MixPlan& plan, const fs::path& target, bool replace, const std::atomic<bool>* cancel)
{
    ExportCopyOutcome stopped;
    if (IsCancelled(cancel))
        return stopped;
    auto composed = MixCompositor::Compose(plan);
    if (!composed)
        return Failed("the picture cannot be composed: " + composed.error().ToString());
    auto encoded = GenericData::GDPngEncoder::Encode(*composed->image);
    if (!encoded)
        return Failed("the picture cannot be encoded: " + encoded.error().ToString());
    if (IsCancelled(cancel))
        return stopped;

    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    if (ec)
        return Failed(std::format("cannot create the folder '{}': {}", GenericData::Path::ToNativeUtf8(target.parent_path()), ec.message()));
    if (fs::is_directory(target, ec))
        return Failed("a folder is at the target's place");

    const fs::path temporary = StagedFile::TemporaryPathFor(target);
    auto sink = ExportFileSink::Create(temporary, nullptr);
    if (!sink)
        return Failed(sink.error().ToString());
    const auto written = (*sink)->Write(std::span<const std::byte>(encoded->data(), encoded->size()));
    const auto closed = (*sink)->Close();
    sink->reset();
    if (!written || !closed)
    {
        fs::remove(temporary, ec);
        return Failed(!written ? written.error().ToString() : closed.error().ToString());
    }
    if (IsCancelled(cancel))
    {
        fs::remove(temporary, ec);
        return stopped;
    }
    if (!replace && fs::exists(fs::symlink_status(target, ec)))
    {
        fs::remove(temporary, ec);
        ExportCopyOutcome outcome;
        outcome.status = ExportCopyStatus::Conflict;
        outcome.error = "a file appeared at the target while composing; it was not replaced";
        return outcome;
    }
    fs::rename(temporary, target, ec);
    if (ec)
    {
        std::error_code removeError;
        fs::remove(temporary, removeError);
        return Failed(std::format("cannot move the finished file to '{}': {}", GenericData::Path::ToNativeUtf8(target), ec.message()));
    }
    ExportCopyOutcome outcome;
    outcome.status = ExportCopyStatus::Copied;
    outcome.size = encoded->size();
    outcome.time = ExportFileTimes::Of(target).value_or(0);
    return outcome;
}

} // namespace RetroManager
