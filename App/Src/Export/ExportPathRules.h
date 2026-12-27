#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace RetroManager
{

// The rules for paths below a destination's root. Every path the export acts on is relative to the root, uses '/' and has been through
// CleanRelative: nothing that leaves the root, names a drive or is absolute gets through.
class ExportPathRules
{
public:
    ExportPathRules() = delete;

    // The folder under the root that holds the manifest; never a wanted file, never removed.
    static constexpr std::string_view ManagedFolder = ".retromanager";

    // "./a/b.sfc" gives "a/b.sfc". Empty parts and "." parts are dropped. Nothing comes back for text that is empty, absolute ("/x",
    // "\x", "C:x"), has a ".." part, a NUL or control character, a part with ':' , '*', '?', '"', '<', '>' or '|', or whose first part
    // is the managed folder. A backslash is a separator only with `backslashIsSeparator` (text from a game list), else it is refused.
    [[nodiscard]] static std::optional<std::string> CleanRelative(std::string_view text, bool backslashIsSeparator = false);

    // "roms/snes" + "a/b" gives "roms/snes/a/b" (neither part is checked).
    [[nodiscard]] static std::string Join(std::string_view directory, std::string_view name);
    // "roms/snes/a.sfc" gives "roms/snes"; "" when there is no folder part.
    [[nodiscard]] static std::string Parent(std::string_view path);
    // The text after the last '/'.
    [[nodiscard]] static std::string FileName(std::string_view path);
    // The path relative to `directory` ("roms/snes/a/b" under "roms/snes" gives "a/b"); nothing when it is not below it.
    [[nodiscard]] static std::optional<std::string> RelativeTo(std::string_view path, std::string_view directory);
    // The system a clean path below "roms/<system>/" is in; empty for any other path.
    [[nodiscard]] static std::string SystemOf(std::string_view path);
    // ASCII lower case: the key under which two names count as clashing on a case-insensitive destination.
    [[nodiscard]] static std::string CaseKey(std::string_view path);
    // The path on disk for a clean relative path.
    [[nodiscard]] static std::filesystem::path ToNative(const std::filesystem::path& root, std::string_view relative);
};

} // namespace RetroManager
