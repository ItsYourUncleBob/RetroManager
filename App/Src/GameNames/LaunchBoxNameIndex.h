#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace RetroManager
{

// What LaunchBox knows about game names, for matching a list entry to a game by LaunchBox id (ported from the old tool's
// LaunchBoxNameIndex). Built from the LaunchBox Metadata.xml and Files.xml by LaunchBoxIndexBuilder; read-only afterwards, so it may be
// shared between threads.
//
// A game is found by the key "platform | normalised name" (TitleText::NormalizeName): its own name wins over its alternate names. Keys of
// less than four characters, with only noise words, or shared by more than three games are dropped as too ambiguous. The platform names
// are those of Systems.json (RetroSystemInfo::launchBoxNames).
class LaunchBoxNameIndex
{
public:
    // A game of LaunchBox: its name and platform.
    struct Game
    {
        std::string name;
        std::uint32_t platform = 0;
    };

    // --- building (LaunchBoxIndexBuilder) ---
    void AddGame(std::int32_t id, std::string name, const std::string& platform);
    void AddAlternateName(std::int32_t id, std::string name);
    // An arcade ROM file name (no extension) and the game name of the Arcade platform it belongs to.
    void AddArcadeFile(std::string romName, std::string gameName);
    // Drops the keys that are too ambiguous and builds the alias lists; call once after the last Add.
    void Finish();

    // --- queries ---
    // The ids of the games the title names on the platforms (all of them, in the order of the platforms), by the arcade ROM name first when
    // one is given. A title with alternates ("A / B") is tried alternate by alternate: the first alternate that finds any decides. Empty when
    // nothing is found.
    [[nodiscard]] std::vector<std::int32_t> ResolveIds(const std::vector<std::string>& platforms, std::string_view title, std::string_view arcadeRomName = {}) const;
    // Every normalised name LaunchBox holds for these ids, for games of the platforms.
    [[nodiscard]] std::vector<std::string> AliasNames(const std::vector<std::string>& platforms, const std::vector<std::int32_t>& ids) const;

    std::size_t GameCount() const { return m_games.size(); }
    std::size_t NameKeyCount() const { return m_nameToIds.size(); }
    std::size_t ArcadeFileCount() const { return m_romToGameName.size(); }
    // The name of a game, or an empty text.
    [[nodiscard]] std::string GameName(std::int32_t id) const;
    [[nodiscard]] std::string PlatformName(std::int32_t id) const;

private:
    std::uint32_t PlatformIndex(const std::string& platform);
    // The index of a platform, or -1 when LaunchBox has no game of it.
    std::int64_t FindPlatform(const std::string& platform) const;
    static std::string Key(std::uint32_t platform, std::string_view normalisedName);
    void Claim(const std::string& key, int priority, std::int32_t id);

    std::vector<std::string> m_platforms;
    std::unordered_map<std::string, std::uint32_t> m_platformIndex;
    std::unordered_map<std::int32_t, Game> m_games;
    std::unordered_map<std::string, std::vector<std::int32_t>> m_nameToIds;
    std::unordered_map<std::string, int> m_priority;
    std::unordered_map<std::int32_t, std::vector<std::string>> m_idToAliases;
    std::unordered_map<std::string, std::string> m_romToGameName;
};

} // namespace RetroManager
