#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace RetroManager
{

// One marquee file of the folder.
struct PixelcadeFile
{
    // "snes-Mystic Quest.png".
    std::string fileName;
    // What follows the first '-' of the name, without the extension: "Mystic Quest".
    std::string rom;
    // PixelcadeNames::Normalize(rom).
    std::string normalized;
    std::filesystem::path path;
};

// The marquee files of one Pixelcade system id (the part before the first '-', lower case), sorted by file name, with the lookups the matcher uses.
struct PixelcadeSystemFiles
{
    std::vector<PixelcadeFile> files;
    // rom -> files (exact text).
    std::unordered_map<std::string, std::vector<std::uint32_t>> byRom;
    // The words of the normalised names -> files.
    std::unordered_map<std::string, std::vector<std::uint32_t>> byWord;
};

// What `PixelcadeMarqueesPath` holds (plan 5.7): a folder of `<pixelcadeId>-<rom>.jpg|.jpeg|.png`, read ONCE per run, not recursively. The folder is
// the person's own; nothing is written to it. Immutable after Scan, so any number of threads may read it.
class PixelcadeIndex
{
public:
    enum class State
    {
        // No folder is configured.
        NotSet,
        // A folder is configured but it is not there (or cannot be read): the reason is in Problem().
        FolderMissing,
        Ready
    };

    PixelcadeIndex() = default;

    // `folder` empty: NotSet. Otherwise the folder is scanned (extensions in any case; names without a '-' or with nothing before or after it are
    // ignored). The system id of a file is what precedes its first '-', except for the ids in `hyphenatedIds` (a system's id may itself contain a hyphen:
    // "sega_sg-1000"): a file that starts with one of them and a '-' belongs to it (the longest wins), whatever follows.
    [[nodiscard]] static PixelcadeIndex Scan(const std::filesystem::path& folder, const std::vector<std::string>& hyphenatedIds = {});
    // The ids with a hyphen among the given ones (what Scan needs), each once, lower case.
    [[nodiscard]] static std::vector<std::string> HyphenatedIds(const std::vector<std::string>& ids);
    // The configured text (PixelcadeMarqueesPath, UTF-8) as a path: relative paths are under the project folder; empty text gives an empty path.
    [[nodiscard]] static std::filesystem::path ResolveFolder(const std::string& configured, const std::filesystem::path& projectFolder);

    [[nodiscard]] State GetState() const { return m_state; }
    [[nodiscard]] bool Ready() const { return m_state == State::Ready; }
    [[nodiscard]] const std::filesystem::path& Folder() const { return m_folder; }
    [[nodiscard]] const std::string& Problem() const { return m_problem; }
    // "the Pixelcade marquees folder is not set", "the Pixelcade marquees folder 'X' does not exist", or empty when Ready.
    [[nodiscard]] std::string StateText() const;
    // The files of a system id (any case); null when there are none.
    [[nodiscard]] const PixelcadeSystemFiles* Find(std::string_view pixelcadeId) const;
    [[nodiscard]] std::size_t FileCount() const { return m_fileCount; }
    [[nodiscard]] std::size_t SystemCount() const { return m_systems.size(); }

private:
    State m_state = State::NotSet;
    std::filesystem::path m_folder;
    std::string m_problem;
    std::size_t m_fileCount = 0;
    std::unordered_map<std::string, PixelcadeSystemFiles> m_systems;
};

} // namespace RetroManager
