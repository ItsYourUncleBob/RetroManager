#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"

#include "GameNames/LaunchBoxIndexStore.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexBuilder.h"

namespace RetroManager
{

std::expected<LaunchBoxImageIndexStore::Got, GenericData::Error> LaunchBoxImageIndexStore::Get(const std::filesystem::path& folder,
                                                                                               const std::filesystem::path& indexFile,
                                                                                               LaunchBoxProgress* progress, const std::atomic<bool>* cancel)
{
    using GenericData::Error;
    const std::lock_guard<std::mutex> lock(s_mutex);
    const LaunchBoxFiles::Stamp stamp = LaunchBoxFiles::StampOf(folder);
    if (stamp.metadataSize == 0)
        return std::unexpected(Error("there is no LaunchBox data (Metadata.xml) to build the index from"));
    if (s_index != nullptr && s_folder == folder && s_indexFile == indexFile && s_index->Stamp() == stamp)
        return Got{s_index, Source::Kept, {}};

    std::error_code ec;
    if (std::filesystem::is_regular_file(indexFile, ec))
    {
        if (progress != nullptr)
            progress->Set(LaunchBoxPhase::LoadingIndex);
        std::expected<std::shared_ptr<const LaunchBoxImageIndex>, Error> loaded = LaunchBoxImageIndex::Load(indexFile, &stamp);
        if (loaded)
        {
            s_index = *loaded;
            s_folder = folder;
            s_indexFile = indexFile;
            return Got{*loaded, Source::Loaded, {}};
        }
        // Another version, other data or a damaged file: built again below (and overwritten).
    }

    std::expected<LaunchBoxImageIndexBuilder::Built, Error> built = LaunchBoxImageIndexBuilder::Build(folder, cancel, progress);
    if (!built)
        return std::unexpected(built.error());
    Got got{built->images, Source::Built, {}};
    if (progress != nullptr)
        progress->Set(LaunchBoxPhase::SavingIndex);
    const std::expected<void, Error> saved = built->images->Save(indexFile);
    if (!saved)
        got.saveProblem = saved.error().ToString();
    else
        // The session keeps the image part only; the text is read from the file when somebody asks.
        built->images->ReleaseText(indexFile);
    s_index = built->images;
    s_folder = folder;
    s_indexFile = indexFile;
    LaunchBoxIndexStore::Offer(folder, built->names);
    if (progress != nullptr)
        progress->Set(LaunchBoxPhase::Done);
    return got;
}

void LaunchBoxImageIndexStore::Clear()
{
    const std::lock_guard<std::mutex> lock(s_mutex);
    s_index.reset();
    s_folder.clear();
    s_indexFile.clear();
}

} // namespace RetroManager
