#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>

#include "Error.h"
#include "GameNames/LaunchBoxNameIndex.h"
#include "GameNames/LaunchBoxRecordSink.h"

namespace RetroManager
{

// Builds a LaunchBoxNameIndex from the LaunchBox data folder: Metadata.xml (required) and Files.xml (optional, the arcade ROM names), read
// as streams (LaunchBoxRecordReader), so that the 500 MB file is never in memory. Runs on a worker.
class LaunchBoxIndexBuilder final : public LaunchBoxRecordSink
{
public:
    static constexpr const char* MetadataFile = "Metadata.xml";
    static constexpr const char* FilesFile = "Files.xml";

    // True when the folder has a Metadata.xml.
    [[nodiscard]] static bool HasData(const std::filesystem::path& folder);
    // Reads the files; an Error when Metadata.xml cannot be read or the build is cancelled (`cancel` may be null).
    [[nodiscard]] static std::expected<std::shared_ptr<const LaunchBoxNameIndex>, GenericData::Error> Build(const std::filesystem::path& folder,
                                                                                                         const std::atomic<bool>* cancel);

    bool WantsField(std::string_view recordType, std::string_view field) const override;
    void OnRecord(const LaunchBoxRecord& record) override;

private:
    LaunchBoxIndexBuilder() = default;

    struct PendingAlias
    {
        std::int32_t id = 0;
        std::string name;
    };

    LaunchBoxNameIndex m_index;
    std::vector<PendingAlias> m_aliases;
};

} // namespace RetroManager
