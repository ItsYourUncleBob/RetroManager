#include "Browser/DirectoryExporter.h"

#include <format>
#include <system_error>

#include "Browser/ExportNames.h"
#include "Browser/FileExporter.h"
#include "Path.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

namespace
{

// Why a link is not exported.
std::string LinkReason(const FileEntry& entry)
{
    switch (entry.linkState)
    {
    case LinkState::Broken: return "broken link";
    case LinkState::Loop: return "link loop";
    case LinkState::TooDeep: return "links nested too deeply";
    default: break;
    }
    if (entry.kind == FileKind::Directory)
        return "link to a folder (not exported)";
    return "link that does not lead to a file";
}

} // namespace

ExportPlan DirectoryExporter::Plan(const FileSource& source, std::string_view sharePath, BrowserTaskState* state)
{
    ExportPlan plan;
    struct Pending
    {
        std::string sharePath;
        std::string relativePath;
        int depth = 0;
    };
    std::vector<Pending> stack;
    stack.push_back(Pending{SharePath::Clean(sharePath), {}, 0});
    while (!stack.empty())
    {
        const Pending current = std::move(stack.back());
        stack.pop_back();
        if (state != nullptr && state->cancel.load())
        {
            plan.cancelled = true;
            return plan;
        }
        if (current.depth > MaxDepth)
        {
            plan.skipped.push_back(current.sharePath + ": folders nested too deeply");
            continue;
        }
        const auto listing = source.ListDirectory(current.sharePath);
        if (!listing)
        {
            plan.failures.push_back(current.sharePath + ": " + listing.error().ToString());
            continue;
        }
        // Folders are pushed in reverse so that they come out in listing order.
        std::vector<Pending> folders;
        for (const FileEntry& entry : *listing)
        {
            const std::string child = SharePath::Join(current.sharePath, entry.name);
            if (!ExportNames::IsSafe(entry.name))
            {
                plan.skipped.push_back(child + ": the name cannot be used as a file name on this computer");
                continue;
            }
            const std::string relative = current.relativePath.empty() ? entry.name : current.relativePath + "/" + entry.name;
            if (entry.isSymlink && !(entry.linkState == LinkState::Resolved && entry.kind == FileKind::File))
            {
                plan.skipped.push_back(child + ": " + LinkReason(entry));
                continue;
            }
            if (entry.kind == FileKind::Directory)
            {
                plan.items.push_back(ExportPlanItem{child, relative, true, 0});
                folders.push_back(Pending{child, relative, current.depth + 1});
            }
            else if (entry.kind == FileKind::File)
            {
                plan.items.push_back(ExportPlanItem{child, relative, false, entry.size});
                plan.totalBytes += entry.size;
                ++plan.fileCount;
            }
            else
            {
                plan.skipped.push_back(child + ": not a file or folder");
            }
        }
        for (auto it = folders.rbegin(); it != folders.rend(); ++it)
            stack.push_back(std::move(*it));
    }
    return plan;
}

ExportResult DirectoryExporter::ExportDirectory(const FileSource& source, std::string_view sharePath, const std::filesystem::path& destinationFolder,
                                                std::string_view folderName, BrowserTaskState* state)
{
    ExportResult result;
    if (!ExportNames::IsSafe(folderName))
    {
        result.failed = true;
        result.error = std::format("'{}' cannot be used as a folder name", folderName);
        return result;
    }
    const auto entry = source.Stat(sharePath);
    if (!entry)
    {
        result.failed = true;
        result.error = entry.error().ToString();
        return result;
    }
    if (entry->kind != FileKind::Directory)
    {
        result.failed = true;
        result.error = std::format("{} is not a folder", sharePath);
        return result;
    }

    ExportPlan plan = Plan(source, sharePath, state);
    result.skipped = std::move(plan.skipped);
    result.failures = std::move(plan.failures);
    if (plan.cancelled)
    {
        result.cancelled = true;
        return result;
    }
    if (state != nullptr)
    {
        state->bytesTotal = plan.totalBytes;
        state->filesTotal = plan.fileCount;
    }

    const std::filesystem::path root = destinationFolder / GenericData::Path::FromUtf8(folderName);
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    if (ec)
    {
        result.failed = true;
        result.error = std::format("cannot create '{}': {}", GenericData::Path::ToUtf8(root), ec.message());
        return result;
    }
    ++result.foldersCreated;

    for (const ExportPlanItem& item : plan.items)
    {
        if (state != nullptr && state->cancel.load())
        {
            result.cancelled = true;
            return result;
        }
        const std::filesystem::path target = root / GenericData::Path::FromUtf8(item.relativePath);
        if (item.isDirectory)
        {
            std::error_code folderError;
            std::filesystem::create_directories(target, folderError);
            if (folderError)
                result.failures.push_back(std::format("{}: cannot create the folder: {}", item.sharePath, folderError.message()));
            else
                ++result.foldersCreated;
            continue;
        }
        ExportResult one = FileExporter::ExportFile(source, item.sharePath, target, state, false);
        if (one.cancelled)
        {
            result.cancelled = true;
            return result;
        }
        if (one.failed)
        {
            result.failures.push_back(item.sharePath + ": " + one.error);
            // The bytes of this file that were not written still count as done, so the progress ends at the total.
            continue;
        }
        ++result.filesWritten;
        result.bytesWritten += one.bytesWritten;
        if (state != nullptr)
            state->filesDone.fetch_add(1);
    }
    return result;
}

} // namespace RetroManager
