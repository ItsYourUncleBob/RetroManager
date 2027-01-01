#pragma once

#include <atomic>
#include <string>
#include <unordered_set>
#include <vector>

#include "Import/ImportReadData.h"
#include "Import/ImportSnapshot.h"
#include "Import/ImportSourceSet.h"

namespace RetroManager
{

// The reading phase of an import: the I/O on the sources (gamelists, folder scans, existence checks of media, searching for files). Every
// function reads the snapshot and the sources only, never the model, so it runs on a worker; the calls are independent and may run at
// the same time for different systems and sources. A cancelled read returns what it had.
class ImportReader
{
public:
    ImportReader() = delete;

    // True when the command reads this source for games or media at all.
    [[nodiscard]] static bool IsRead(const ImportSnapshot& snapshot, const ImportSourceInfo& source);
    // True when the source supplies the entries of the game list of a system (and so may be scanned when there is no list).
    [[nodiscard]] static bool SuppliesEntries(const ImportSnapshot& snapshot, const ImportSourceInfo& source);

    // Reads one system of one source: its gamelist.xml, or the scan of its ROM folder when the source supplies games and has no list. For a
    // source that supplies media and has no search pattern the media of every entry (or only of `wantedRomPaths` when not null) are
    // resolved.
    [[nodiscard]] static ImportListRead ReadList(const ImportSnapshot& snapshot, const ImportSourceSet& sources, std::size_t systemIndex, std::size_t sourceIndex,
                                                 const std::unordered_set<std::string>* wantedRomPaths, const std::atomic<bool>* cancel);

    // For a source with a search pattern: finds the media of each ROM path (the second phase, when the paths of every source are known).
    static void ResolvePattern(const ImportSnapshot& snapshot, const ImportSourceSet& sources, std::size_t systemIndex, std::size_t sourceIndex,
                               const std::vector<std::string>& romPaths, ImportListRead& into, const std::atomic<bool>* cancel);

    // The ROM paths the pattern sources of a system have to look for: the project's games (or only the wanted ones) and the entries read.
    [[nodiscard]] static std::vector<std::string> PatternRomPaths(const ImportSnapshot& snapshot, const ImportReadData& data, std::size_t systemIndex);

    // Looks for the ROM of each query beside its old path under another extension, in the sources that supply games, in priority order.
    [[nodiscard]] static std::vector<ImportRelinkAnswer> FindRelinks(const ImportSnapshot& snapshot, const ImportSourceSet& sources, std::size_t systemIndex,
                                                                     const std::vector<ImportRelinkQuery>& queries, const std::atomic<bool>* cancel);

    // Reads the MAME list and FBNeo's into data.arcade, once per import, when the command creates games, the snapshot names them, and a source
    // that supplies games has a system they speak for (FBNeo's: fbneo and neogeo). A list that cannot be used is one problem in data.problems.
    // Runs on a worker, after the lists are read.
    static void ReadArcadeLists(const ImportSnapshot& snapshot, ImportReadData& data, const std::atomic<bool>* cancel);

    // Which arcade systems an import is asked about.
    enum class ArcadeSystems
    {
        // Every system with usesMameDeps.
        Any,
        // Those FBNeo's list speaks for.
        Fbneo,
        // The others (mame).
        MameOnly
    };
    // True when the command creates games and a source that supplies them has such a system.
    [[nodiscard]] static bool ImportsArcadeSets(const ImportSnapshot& snapshot, const ImportReadData& data, ArcadeSystems which = ArcadeSystems::Any);

    // Reads the whole snapshot one list after the other on the calling thread (the synchronous core and tests).
    [[nodiscard]] static ImportReadData ReadAll(const ImportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel);

private:
    // Records a problem of one system of one source.
    static void AddProblem(ImportListRead& read, const ImportSourceInfo& info, const ImportSystemSnapshot& system, std::string message);
    // One arcade list (`label` names it in the problem); null when it cannot be read.
    static std::shared_ptr<const MameDependencies> ReadArcadeList(const std::filesystem::path& file, std::string_view label, ImportReadData& data,
                                                                  const std::atomic<bool>* cancel);
};

} // namespace RetroManager
