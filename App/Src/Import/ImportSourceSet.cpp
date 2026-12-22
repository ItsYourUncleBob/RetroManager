#include "Import/ImportSourceSet.h"

#include <format>
#include <functional>
#include <system_error>

#include "Sources/DiskImage.h"
#include "Sources/ShareFolder.h"

namespace RetroManager
{

ImportSourceSet::ImportSourceSet(std::vector<ImportSourceInfo> sources) : m_infos(std::move(sources))
{
    m_slots.reserve(m_infos.size());
    for (std::size_t i = 0; i < m_infos.size(); ++i)
        m_slots.push_back(std::make_unique<Slot>());
}

ImportSourceSet::~ImportSourceSet() = default;

std::shared_ptr<const FileSource> ImportSourceSet::Open(const ImportSourceInfo& info, std::string& problem)
{
    problem.clear();
    if (info.location.empty())
    {
        problem = info.isImage ? "no disk image file is set" : "no folder is set";
        return nullptr;
    }
    std::error_code ec;
    if (info.isImage)
    {
        if (!std::filesystem::is_regular_file(info.location, ec))
        {
            problem = std::format("the disk image file '{}' does not exist", info.location.generic_string());
            return nullptr;
        }
        std::expected<std::unique_ptr<DiskImage>, GenericData::Error> image = DiskImage::Open(info.location);
        if (!image)
        {
            problem = std::format("the disk image '{}' cannot be read: {}", info.location.generic_string(), image.error().ToString());
            return nullptr;
        }
        return std::shared_ptr<const FileSource>(std::move(*image));
    }
    if (!std::filesystem::is_directory(info.location, ec))
    {
        problem = std::format("the folder '{}' does not exist", info.location.generic_string());
        return nullptr;
    }
    std::expected<std::unique_ptr<ShareFolder>, GenericData::Error> folder = ShareFolder::Open(info.location);
    if (!folder)
    {
        problem = std::format("the folder '{}' cannot be read: {}", info.location.generic_string(), folder.error().ToString());
        return nullptr;
    }
    return std::shared_ptr<const FileSource>(std::move(*folder));
}

ImportSourceSet::Slot& ImportSourceSet::Opened(std::size_t index) const
{
    Slot& slot = *m_slots.at(index);
    std::call_once(slot.once, &ImportSourceSet::OpenSlot, this, std::ref(slot), index);
    return slot;
}

void ImportSourceSet::OpenSlot(Slot& slot, std::size_t index) const
{
    slot.source = Open(m_infos[index], slot.problem);
    slot.opened = true;
}

std::shared_ptr<const FileSource> ImportSourceSet::Get(std::size_t index) const
{
    return Opened(index).source;
}

std::string ImportSourceSet::Problem(std::size_t index) const
{
    return Opened(index).problem;
}

void ImportSourceSet::OpenAll() const
{
    for (std::size_t i = 0; i < m_infos.size(); ++i)
    {
        if (m_infos[i].useInImport)
            Opened(i);
    }
}

std::vector<ImportProblem> ImportSourceSet::Problems() const
{
    std::vector<ImportProblem> problems;
    for (std::size_t i = 0; i < m_infos.size(); ++i)
    {
        const Slot& slot = *m_slots[i];
        if (slot.opened && !slot.problem.empty())
            problems.push_back(ImportProblem{m_infos[i].name, {}, slot.problem});
    }
    return problems;
}

} // namespace RetroManager
