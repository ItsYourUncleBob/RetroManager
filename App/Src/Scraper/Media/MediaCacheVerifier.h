#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "Error.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"
#include "UniqueId.h"

namespace RetroManager
{

// What one system's records came to.
struct VerifySystemCounts
{
    std::size_t checked = 0;
    std::size_t removed = 0;
};

// The result of Verify Media Cache.
struct VerifyResult
{
    // By system id ("snes"; "" for records of a platform the table does not know, "_other").
    std::map<std::string, VerifySystemCounts> systems;
    std::size_t checked = 0;
    std::size_t removed = 0;
    // Records kept though their file is not looked at or cannot be judged: peeked-only (no file by design), absolute (in place) records whose file is
    // missing, and records of a platform not in the system table whose relative file is missing.
    std::size_t keptPeeked = 0;
    std::size_t keptInPlaceMissing = 0;
    std::size_t keptUnknownPlatform = 0;
    // The run was cancelled: NOTHING was removed and nothing saved.
    bool cancelled = false;
    // The ids of the removed records (what the dialog lists).
    std::vector<std::uint64_t> removedIds;
    double seconds = 0.0;
};

// A node of the project whose file is gone.
struct MissingNode
{
    GenericData::UniqueId nodeId;
    GenericData::UniqueId ownerId;
    std::string systemId;
    std::string gameName;
    std::string storageLocation;
    bool isSystemMedia = false;
};

// Verify Media Cache (stage 7): removes the RECORDS of `MediaCache.dat` whose file is gone. It never deletes a file and never touches the project.
//
// Rules: the cache lock is held for the whole run and the file is loaded fresh from disk; records are looked at in id order. A record is removed
// when its file is missing, except: peeked-only records stay (they are a "known to exist" entry with no file by design); a record with an ABSOLUTE
// storage location (a local image used in place) is kept even when its file is missing, because that file is the person's own and may be on a drive
// that is not connected now (it is counted in keptInPlaceMissing and listed by FindNodesWithMissingFiles when a node uses it); a record of a
// platform the system table does not know stays too (its folder cannot be told). Cancelling stops promptly and saves NOTHING (the removals are made
// only after the walk has finished), so the file is always either as it was or fully verified. The file is saved atomically.
//
// Threading: Verify BLOCKS: call it from a worker thread (or a test). FindNodesWithMissingFiles reads the document: MAIN THREAD.
class MediaCacheVerifier
{
public:
    MediaCacheVerifier() = delete;

    [[nodiscard]] static std::expected<VerifyResult, GenericData::Error> Verify(const std::filesystem::path& cacheRoot, const RetroSystemTable& table,
                                                                               const std::atomic<bool>& cancel);

    // The project's scraped media nodes whose file does not exist (after a verify, the nodes that now point at nothing). The project is not changed.
    [[nodiscard]] static std::vector<MissingNode> FindNodesWithMissingFiles(const GenericData::GDDocument& document);
};

} // namespace RetroManager
