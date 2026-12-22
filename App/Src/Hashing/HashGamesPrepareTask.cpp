#include "Hashing/HashGamesPrepareTask.h"

#include <format>

#include "Sources/SharePath.h"

namespace RetroManager
{

HashGamesPrepareTask::HashGamesPrepareTask(std::size_t sourceIndex, std::string sourceName, std::shared_ptr<const FileSource> source, std::vector<HashGameItem> items)
    : m_sourceIndex(sourceIndex), m_sourceName(std::move(sourceName)), m_source(std::move(source)), m_items(std::move(items))
{
}

void HashGamesPrepareTask::Run()
{
    for (const HashGameItem& item : m_items)
    {
        if (IsCancelled())
            return;
        const std::string sharePath = m_source->ResolveSharePath(item.folderName, item.romPath);
        std::string relative = item.romPath;
        if (relative.starts_with("./"))
            relative.erase(0, 2);
        const std::string key = item.folderName + "/" + relative;
        auto found = m_gamesByKey.find(key);
        if (found != m_gamesByKey.end())
        {
            found->second.push_back(item.gameId);
            continue;
        }
        const std::expected<FileEntry, GenericData::Error> stat = m_source->Stat(sharePath);
        if (!stat || stat->kind != FileKind::File)
        {
            m_problems.push_back(ImportProblem{m_sourceName, item.folderName, std::format("the ROM file '{}' is not in the source", sharePath)});
            continue;
        }
        RomHashRequest request;
        request.key = key;
        request.sharePath = sharePath;
        request.size = stat->size;
        request.modifiedTime = stat->modifiedTime;
        m_requests.push_back(std::move(request));
        m_gamesByKey[key].push_back(item.gameId);
    }
}

} // namespace RetroManager
