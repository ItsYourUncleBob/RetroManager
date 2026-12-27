#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "GDHttpClient.h"
#include "Scraper/LaunchBox/LaunchBoxProgress.h"

namespace RetroManager
{

// Downloads the LaunchBox dump (Metadata.zip, about 100 MB) and unpacks Metadata.xml, Mame.xml and Files.xml (about 560 MB) into the
// LaunchBox folder. Only when asked: nothing refreshes by itself. Runs on a worker.
//
// The old set stays whole until the new one is complete: the zip goes to a side file, every entry is streamed to "<name>.part" (never a
// whole file in memory), and only when all of them are written and their CRC-32 checked are they renamed over the old files. An HTTP error,
// a corrupt zip, a full disk or a cancel leaves the old files as they were and removes what was written.
class LaunchBoxDownloader
{
public:
    LaunchBoxDownloader() = delete;

    struct Result
    {
        std::uint64_t zipBytes = 0;
        // The names of the files now in the folder.
        std::vector<std::string> unpacked;
    };

    // Downloads `url` (the dump) and unpacks it into `folder` (created when missing). progress and cancel may be null.
    [[nodiscard]] static std::expected<Result, GenericData::Error> Download(GenericData::GDHttpClient& client, const std::filesystem::path& folder,
                                                                            LaunchBoxProgress* progress, const std::atomic<bool>* cancel,
                                                                            std::string_view url = {});

    // Unpacks a dump that is already on disk (what Download does after the transfer).
    [[nodiscard]] static std::expected<std::vector<std::string>, GenericData::Error> Unpack(const std::filesystem::path& zip,
                                                                                            const std::filesystem::path& folder,
                                                                                            LaunchBoxProgress* progress, const std::atomic<bool>* cancel);

    static GenericData::Error CancelledError();
    // True for the error of a cancelled transfer or unpacking (the message may have context in front of it).
    static bool IsCancelled(const GenericData::Error& error);
};

} // namespace RetroManager
