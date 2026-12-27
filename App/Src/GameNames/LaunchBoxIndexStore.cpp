#include "GameNames/LaunchBoxIndexStore.h"

#include "GameNames/LaunchBoxIndexBuilder.h"

namespace RetroManager
{

LaunchBoxIndexStore::Stamp LaunchBoxIndexStore::StampOf(const std::filesystem::path& folder)
{
    Stamp stamp;
    stamp.folder = folder;
    std::error_code ec;
    stamp.metadataSize = std::filesystem::file_size(folder / LaunchBoxIndexBuilder::MetadataFile, ec);
    stamp.metadataTime = std::filesystem::last_write_time(folder / LaunchBoxIndexBuilder::MetadataFile, ec);
    stamp.filesSize = std::filesystem::file_size(folder / LaunchBoxIndexBuilder::FilesFile, ec);
    stamp.filesTime = std::filesystem::last_write_time(folder / LaunchBoxIndexBuilder::FilesFile, ec);
    return stamp;
}

std::expected<std::shared_ptr<const LaunchBoxNameIndex>, GenericData::Error> LaunchBoxIndexStore::Get(const std::filesystem::path& folder,
                                                                                                 const std::atomic<bool>* cancel, bool* built)
{
    if (built != nullptr)
        *built = false;
    const std::lock_guard<std::mutex> lock(s_mutex);
    const Stamp stamp = StampOf(folder);
    if (s_index != nullptr && s_stamp == stamp)
        return s_index;
    std::expected<std::shared_ptr<const LaunchBoxNameIndex>, GenericData::Error> index = LaunchBoxIndexBuilder::Build(folder, cancel);
    if (!index)
        return index;
    s_index = *index;
    s_stamp = stamp;
    if (built != nullptr)
        *built = true;
    return index;
}

void LaunchBoxIndexStore::Offer(const std::filesystem::path& folder, std::shared_ptr<const LaunchBoxNameIndex> index)
{
    const std::lock_guard<std::mutex> lock(s_mutex);
    s_index = std::move(index);
    s_stamp = StampOf(folder);
}

void LaunchBoxIndexStore::Clear()
{
    const std::lock_guard<std::mutex> lock(s_mutex);
    s_index.reset();
    s_stamp = Stamp();
}

} // namespace RetroManager
