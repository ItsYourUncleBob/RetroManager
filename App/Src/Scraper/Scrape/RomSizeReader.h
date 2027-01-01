#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace RetroManager
{

// The size of a game's ROM as ScreenScraper wants it with the checksums (romtaille). It follows the checksum convention (RomHasher): for a zip with
// one file in it the size of that file, taken from the zip's directory without unpacking; else the size of the file. No instances.
class RomSizeReader
{
public:
    RomSizeReader() = delete;

    // The signature of Read, so that a test can put a counting function in its place (ScrapeEngineOptions::readRomSize).
    using Function = std::uint64_t (*)(const std::filesystem::path& sourceFolder, const std::string& systemFolder, const std::string& romPath);

    // `sourceFolder` is the folder of a folder source (either layout of ShareFolder), `systemFolder` the system's folder in it and `romPath` the
    // game's path below that. 0 when unknown: an empty argument, or a file that is missing or cannot be read. Reads the disk: not for the main thread.
    [[nodiscard]] static std::uint64_t Read(const std::filesystem::path& sourceFolder, const std::string& systemFolder, const std::string& romPath);
};

} // namespace RetroManager
