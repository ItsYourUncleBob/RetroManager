#pragma once

#include <expected>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>

#include "Error.h"
#include "Export/ExportManifestFile.h"

namespace RetroManager
{

// The record of what RetroManager wrote to a destination: `<root>/.retromanager/Manifest.json`. It lives at the destination so that a
// destination copied elsewhere, or exported from another machine, still knows its own content. Only files in it are ever removed or
// replaced by an export (Docs/Design/Export.md).
//
// The file is JSON: {"$format":"RetroManager.ExportManifest","$formatVersion":1,"application":"RetroManager","files":[{...}],"pending":[...]}.
// A file is {"path","size","time","role", optionally "system" and "game" (what it belongs to; absent in manifests written before they were
// recorded, which load as they are), and either "generated":true or "source","sourceId","share","sourceSize","sourceTime" (a file that is
// not in a source, a published picture, also has "originKind" ("cache", "file" or "mix") and "originPath" (relative to the scrape cache folder,
// absolute for a file used where it is, or the tag of a mix picture) and empty source fields; a record without them is a source file; for a
// "mix" the sourceSize and sourceTime are those of the file written).
// "pending" lists the files of an export that was started and not finished (see MarkPending).
//
// A manifest that does not exist is an empty one; one that exists and cannot be read, is of a newer version or holds a path that is not
// a clean relative path inside the root is an Error, which stops the export (the manifest is never guessed).
class ExportManifest
{
public:
    static constexpr int FormatVersion = 1;

    // The manifest of the destination at `root`; an empty one when there is none.
    [[nodiscard]] static std::expected<ExportManifest, GenericData::Error> Load(const std::filesystem::path& root);
    // The same from text (tests). `fileForErrors` is only put into Errors.
    [[nodiscard]] static std::expected<ExportManifest, GenericData::Error> FromText(std::string_view text, const std::filesystem::path& fileForErrors = {});
    // "<root>/.retromanager/Manifest.json".
    [[nodiscard]] static std::filesystem::path FileFor(const std::filesystem::path& root);

    // Writes the manifest atomically ("<name>.tmp", then rename); the folder is created. A failed save leaves the old file.
    [[nodiscard]] std::expected<void, GenericData::Error> Save(const std::filesystem::path& root) const;
    [[nodiscard]] std::string ToText() const;

    [[nodiscard]] const ExportManifestFile* Find(std::string_view path) const;
    // Adds or replaces the record of the file (the path must be clean).
    void Set(ExportManifestFile file);
    // Removes the record; true when there was one.
    bool Erase(std::string_view path);
    // Every record, ordered by path.
    [[nodiscard]] const std::map<std::string, ExportManifestFile, std::less<>>& Files() const { return m_files; }
    [[nodiscard]] std::size_t Count() const { return m_files.size(); }
    [[nodiscard]] bool Empty() const { return m_files.empty(); }
    // Takes every record of `other` (its records win), and its pending paths.
    void Merge(const ExportManifest& other);

    // The files an export is about to write, saved before the first copy: a file that is at the destination, not recorded, listed here
    // and the size and time its source has, was written by the interrupted export and is taken as ours (never otherwise).
    void MarkPending(std::set<std::string, std::less<>> paths) { m_pending = std::move(paths); }
    void ClearPending() { m_pending.clear(); }
    [[nodiscard]] bool IsPending(std::string_view path) const { return m_pending.contains(path); }
    [[nodiscard]] const std::set<std::string, std::less<>>& Pending() const { return m_pending; }

private:
    std::map<std::string, ExportManifestFile, std::less<>> m_files;
    std::set<std::string, std::less<>> m_pending;
};

} // namespace RetroManager
