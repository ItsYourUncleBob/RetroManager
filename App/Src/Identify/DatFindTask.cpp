#include "Identify/DatFindTask.h"

#include "Identify/IdentifySnapshotBuilder.h"

namespace RetroManager
{

void DatFindTask::Run()
{
    auto wanted = std::make_shared<IdentifyWanted>(IdentifySnapshotBuilder::WantedOf(*m_snapshot));
    const bool nothingToLookFor = wanted->IsEmpty();
    m_wanted = std::move(wanted);
    if (nothingToLookFor || IsCancelled())
        return;
    const std::filesystem::path folder = std::filesystem::path(std::u8string(m_snapshot->projectFolder.begin(), m_snapshot->projectFolder.end()));
    m_list = DatFileFinder::Find(m_snapshot->datPaths, m_snapshot->libretroPath, folder, m_cancel.get());
}

} // namespace RetroManager
